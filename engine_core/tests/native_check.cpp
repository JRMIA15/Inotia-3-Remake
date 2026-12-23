#include "game_app.hpp"

#include <filesystem>
#include <iostream>
#include <vector>

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "FAIL: " << (msg) << " (" #cond ")\n";                                    \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace {

size_t countOpaquePixels(const inotia3::native::RgbaImage& img) {
    size_t n = 0;
    for (size_t i = 3; i < img.rgba.size(); i += 4) {
        if (img.rgba[i] > 0) ++n;
    }
    return n;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: inotia3_native_check <game_res_dir>\n";
        return 2;
    }
    std::string resDir = argv[1];
    std::string saveDir = "/tmp/inotia3_native_check_saves";
    std::error_code ec;
    std::filesystem::remove_all(saveDir, ec);

    using namespace inotia3::native;
    GameApp app;
    CHECK(app.init(resDir, saveDir, {512, 384, true}, nullptr), "GameApp::init failed");

    // [1/5] Strict Asset & Sprite Decode Check (zero NDEBUG strip!)
    const auto& cs = app.database().mapColorSet(app.worldMap().colorSetId());
    RgbaImage tmpImg;
    int decodedTiles = 0, decodedChars = 0;
    for (uint32_t i = 0; i < 128 && i < app.sprites().tiles().counts[0]; ++i) {
        if (app.sprites().decodeTile(i, cs.tilePalettes[0], tmpImg) && tmpImg.valid() && countOpaquePixels(tmpImg) > 0) {
            ++decodedTiles;
        }
    }
    for (uint32_t i = 0; i < 128 && i < app.sprites().characters().counts[0]; ++i) {
        if (app.sprites().characters().decodeBitmapRgba(i, nullptr, tmpImg) && tmpImg.valid() && countOpaquePixels(tmpImg) > 0) {
            ++decodedChars;
        }
    }
    CHECK(app.sprites().tiles().totalCount > 0, "No tiles loaded");
    CHECK(app.sprites().characters().totalCount > 0, "No characters loaded");
    CHECK(app.sprites().worldMap().valid(), "World map PNG invalid");
    CHECK(decodedTiles >= 32, "Too few decoded tiles");
    CHECK(decodedChars >= 32, "Too few decoded character bitmaps");

    RgbaImage compHero, compNpc, compMon;
    std::vector<uint32_t> classHashes;
    for (int c = 0; c < 6; ++c) {
        auto ci = app.database().classStarterInfo(c);
        CostumeSelection cost;
        cost.slotVariant = ci.defaultCostume;
        CHECK(app.sprites().characters().decodeAnimationFrame(0, 0, compHero, nullptr, 56, 64, 28, 54, &cost),
              "Class sec[1] animation frame decode failed");
        size_t px = countOpaquePixels(compHero);
        CHECK(px > 100, "Class sprite opaquePixels too small");
        uint32_t h = 2166136261u;
        for (uint8_t b : compHero.rgba) { h ^= b; h *= 16777619u; }
        classHashes.push_back(h);
    }
    CHECK(app.database().classStarterInfo(0).starterActId == 14 &&
          app.database().classStarterInfo(5).starterActId == 94,
          "Class starterActId must match CHARCLASSBASE");
    CHECK(app.sprites().npcs().decodeAnimationFrame(0, 0, compNpc) && countOpaquePixels(compNpc) > 100,
          "NPC animation frame empty");
    int okMonPacks = 0;
    for (int p = 0; p < 5; ++p) {
        std::vector<uint16_t> pal;
        app.sprites().monsterPack(p).decodePackPalette(0, pal);
        if (app.sprites().monsterPack(p).decodeAnimationFrame(0, 0, compMon, pal.empty() ? nullptr : &pal) &&
            countOpaquePixels(compMon) > 30) {
            ++okMonPacks;
        }
    }
    CHECK(okMonPacks == 5, "One or more monster packs failed to decode non-empty animation frame");

    const RgbaImage* psheet = nullptr;
    PngiRecord prect{};
    CHECK(app.sprites().getPortraitSlice(0, psheet, prect) && psheet && psheet->valid() && prect.w > 0 && prect.h > 0,
          "Portrait slice 0 failed to resolve");

    std::cout << "[1/5] Assets OK: tables=88 tiles=" << app.sprites().tiles().totalCount
              << " decodedTiles=" << decodedTiles << " decodedChars=" << decodedChars
              << " monPacks=" << okMonPacks << "/5 heroPx=" << countOpaquePixels(compHero)
              << " npcPx=" << countOpaquePixels(compNpc) << " portrait=" << prect.w << "x" << prect.h << "\n";

    // [2/5] World Map Check (m10 Ruined Village & collision)
    CHECK(app.worldMap().mapId() == 10, "Initial map must be m10");
    CHECK(app.worldMap().data().width == 24 && app.worldMap().data().height == 58, "m10 dimensions mismatch");
    CHECK(app.worldMap().debugInvalidFeatureCount() == 0, "Invalid out-of-bounds feature decode attempted");
    if (!app.worldMap().data().mapFeatures[0].empty()) {
        const auto& pf = app.worldMap().data().mapFeatures[0][0];
        const float fx = static_cast<float>(pf.x * 16 + 8);
        const float fy = static_cast<float>(pf.y * 16 + 8);
        CHECK(app.worldMap().collision().isBlockedByMapFeature({fx - 18.0f, fy}, {fx - 12.0f, fy}),
              "Layer-0 MapFeature must block moving inward (<16px)");
        const bool canEscape =
            !app.worldMap().collision().isBlockedByMapFeature({fx - 12.0f, fy}, {fx - 18.0f, fy}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx + 12.0f, fy}, {fx + 18.0f, fy}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx, fy - 12.0f}, {fx, fy - 18.0f}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx, fy + 12.0f}, {fx, fy + 18.0f});
        CHECK(canEscape, "Layer-0 MapFeature must allow moving outward (no entrapment)");
    }
    std::cout << "[2/5] World OK: map=" << app.worldMap().mapName()
              << " size=" << static_cast<int>(app.worldMap().data().width) << "x"
              << static_cast<int>(app.worldMap().data().height)
              << " portals=" << app.worldMap().data().portals.size() << "\n";

    // [3/5] Story & EventVm Check (ev[0] -> persistent NPCs -> event monsters -> ev[1] past op=15)
    app.startNewGame(1);
    CHECK(app.mode() == AppMode::Cutscene, "Prolog ev[0] must start in Cutscene mode");
    auto narrSnap = app.exportHudSnapshot();
    CHECK(narrSnap.dialogSpeaker.empty(), "Prolog ev[0] op=45 must start with center narration");
    CHECK(!narrSnap.dialogText.empty(), "Prolog narration text must not be empty");
    for (int i = 0; i < 5; ++i) app.advanceCutsceneDialog();
    auto introSnap = app.exportHudSnapshot();
    CHECK(introSnap.dialogSpeaker == "Lasiel", "Prolog actorId=283 must be Lasiel");
    CHECK(!introSnap.dialogText.empty(), "Prolog dialog text must not be empty");

    app.skipCutscene();
    CHECK(app.mode() == AppMode::Gameplay, "Skipping ev[0] must enter Gameplay");
    CHECK(!app.persistentNpcs().empty(), "op=33/34 must register persistent story NPCs");
    CHECK(app.monsters().size() >= 2, "ev[0] must spawn hostile event monsters");

    app.killAllMonstersForTest();
    InputSnapshot idleIn;
    app.tick(0.016f, idleIn);
    CHECK(app.mode() == AppMode::Cutscene, "Killing ev[0] monsters must trigger ev[1]");
    auto ev1Snap = app.exportHudSnapshot();
    CHECK(!ev1Snap.dialogText.empty(), "ev[1] must run past op=15 and show real dialog");
    app.skipCutscene();
    CHECK(app.mode() == AppMode::Gameplay, "Skipping ev[1] must return to Gameplay");
    std::cout << "[3/5] Story OK: ev[0] speaker=" << introSnap.dialogSpeaker
              << " persistentNpcs=" << app.persistentNpcs().size()
              << " ev[1] dialog=\"" << ev1Snap.dialogText.substr(0, 36) << "...\"\n";

    // [4/5] Combat & I3NS v2 Cross-Save Check
    int mpBefore = app.exportHudSnapshot().party[0].mp;
    CHECK(app.castShortcutSlot(0), "castShortcutSlot(0) (Raging Charge) failed");
    int mpAfter = app.exportHudSnapshot().party[0].mp;
    CHECK(mpAfter < mpBefore, "Skill cast must deduct real MP cost");
    size_t completedEvBefore = app.eventVm().completedEvents.size();
    size_t persistNpcBefore = app.persistentNpcs().size();
    CHECK(app.saveSlot(0), "saveSlot(0) failed");
    CHECK(app.loadSlot(0), "loadSlot(0) failed");
    CHECK(app.eventVm().completedEvents.size() == completedEvBefore, "completedEvents not preserved by I3NS v2");
    CHECK(app.persistentNpcs().size() == persistNpcBefore, "persistentNpcs not preserved by I3NS v2");
    std::cout << "[4/5] Combat & I3NS v2 OK: mp " << mpBefore << "->" << mpAfter
              << " completedEvents=" << app.eventVm().completedEvents.size()
              << " persistentNpcs=" << app.persistentNpcs().size() << "\n";

    // [5/5] Quests Check (completeType=0 talk turn-in & QUESTREWARDBASE)
    QuestManager qm;
    CHECK(qm.acceptQuest(1), "acceptQuest(1) failed");
    CHECK(qm.isActive(1), "Quest 1 should be active");
    qm.completeQuestFlag(1);
    CHECK(qm.canTurnIn(1), "Quest 1 should be ready to turn in");
    inotia3::QuestRewardInfo rw;
    CHECK(qm.turnInQuest(1, app.database(), rw), "turnInQuest(1) failed");
    CHECK(qm.isCompleted(1) && !qm.isActive(1), "Quest 1 should move to completed set");
    std::cout << "[5/5] Quests OK: rewardGold=" << rw.gold << " rewardExp=" << rw.exp
              << " nextQuest=" << rw.nextQuestId << "\n";

    // WipeOut anti-softlock check: 0 scrolls must not revive; Game Over transitions cleanly to Title
    app.handleWipeOutAction(true);
    CHECK(app.mode() != AppMode::Title, "Revive attempt without scroll must stay out of Title");
    app.handleWipeOutAction(false);
    CHECK(app.mode() == AppMode::Title, "Game Over must transition cleanly to Title");

    // Phase RE-2 assertions: GroundLootSystem pool cap (16), tombstone persistence, weather cap (32)
    GroundLootSystem glTest;
    for (int i = 0; i < 17; ++i) {
        CHECK(glTest.spawnDrop(5, 1, {static_cast<float>(i * 4), 10.0f}, false), "spawnDrop failed");
    }
    CHECK(glTest.activeDropCount() == GroundLootSystem::kMaxMapDrops, "MAPITEMSYSTEM pool must cap at 16 (evict oldest)");
    CHECK(glTest.addDeadMercenary(10, 1, {64.0f, 64.0f}), "addDeadMercenary failed");
    glTest.clearMapDrops();
    CHECK(glTest.activeDropCount() == 0, "clearMapDrops must clear transient drops");
    Vec2 tbPos{};
    CHECK(glTest.findDeadMercenary(10, 1, tbPos), "Tombstone must survive clearMapDrops");
    CHECK(app.worldMap().weatherCount() <= 32, "WEATHERSYSTEM pool must cap at 32");

    // Phase RE-3 assertions: Shop, Mixture, Mercenary Wait Room, and SAVE_SaveItem/SAVE_LoadItem
    uint32_t re3Rng = 0x12345678u;
    const inotia3::GameTable* tDeal = app.database().table(inotia3::TableId::DEALINFOBASE);
    CHECK(tDeal && tDeal->rowCount > 0 && tDeal->rowSize >= 8, "DEALINFOBASE missing");
    const uint16_t shopNpcId = static_cast<uint16_t>(tDeal->data[0] | (tDeal->data[1] << 8));
    ShopSession shopTest;
    CHECK(shopTest.open(shopNpcId, false, app.database()), "ShopSession::open failed");
    CHECK(shopTest.catalogCount() > 0 && shopTest.catalogCount() <= ShopSession::kMaxSaleSlots,
          "Shop catalog count out of range");
    const uint16_t firstShopItem = shopTest.catalogSlot(0).itemId;
    const int baseP = app.database().itemBasePrice(firstShopItem);
    CHECK(app.database().itemSellPrice(firstShopItem) == (baseP * 4) / 17,
          "ITEM_GetSellPrice must match (base * 4) / 17");
    Inventory shopInv;
    shopInv.gold = 0;
    const int buyPrice0 = shopTest.catalogSlot(0).buyPrice;
    if (buyPrice0 > 0) {
        CHECK(!shopTest.buySelected(shopInv, app.database(), re3Rng), "Buy must fail with 0 gold");
        CHECK(shopInv.gold == 0 && shopInv.bag.empty(), "Failed buy must not mutate state");
        shopInv.gold = buyPrice0 + 50;
        CHECK(shopTest.buySelected(shopInv, app.database(), re3Rng), "Funded buy must succeed");
        CHECK(shopInv.gold == 50 && shopInv.itemCount(firstShopItem) == 1, "Funded buy must update gold & bag");
    }

    MixtureSession mixTest;
    CHECK(mixTest.open(app.database()) && mixTest.recipeCount() > 0, "MixtureSession::open failed");
    Inventory mixInv;
    CHECK(!mixTest.craft(0, mixInv, app.database(), re3Rng), "Craft without ingredients must fail");
    const auto rec0 = app.database().mixtureRecipe(mixTest.recipeIdAt(0));
    for (int s = 0; s < 5; ++s) {
        if (rec0.ingredients[s].itemId > 0 && rec0.ingredients[s].count > 0) {
            mixInv.addItem(static_cast<uint16_t>(rec0.ingredients[s].itemId), rec0.ingredients[s].count);
        }
    }
    CHECK(mixTest.canCraft(0, mixInv, app.database()), "canCraft must succeed with exact ingredients");
    CHECK(mixTest.craft(0, mixInv, app.database(), re3Rng), "craft must succeed with exact ingredients");
    CHECK(mixInv.itemCount(rec0.resultItemId) >= 1, "Crafted result item missing from bag");

    MercenaryManager mercTest;
    ItemStack soul{};
    soul.itemId = 1;
    soul.count = 1;
    soul.metaBits = 2; // Rogue
    for (size_t i = 0; i < MercenaryManager::kMaxReserveSlots; ++i) {
        CHECK(mercTest.recruitFromSoul(soul, 5, app.database(), re3Rng) >= 0, "Mercenary recruit failed");
    }
    CHECK(mercTest.isWaitRoomFull(), "Wait room must report full at 15/15");
    CHECK(mercTest.recruitFromSoul(soul, 5, app.database(), re3Rng) == -1, "16th mercenary recruit must fail");
    std::array<Entity, 3> pArr{};
    std::array<bool, 3> pPres{true, false, false};
    pArr[0].pos = {100.0f, 100.0f};
    Inventory mInv;
    CHECK(mercTest.swapWithParty(0, 1, pArr, pPres, mInv, app.database()), "swapWithParty failed");
    CHECK(pPres[1] && mercTest.occupiedCount() == MercenaryManager::kMaxReserveSlots - 1,
          "swapWithParty must populate slot 1 and free 1 reserve slot");

    // SAVE_SaveItem / SAVE_LoadItem 1:1 round-trip
    std::vector<uint8_t> emptyItemBuf;
    NativeSave::serializeLegacyItem(emptyItemBuf, ItemStack{});
    CHECK(emptyItemBuf.size() == 1 && emptyItemBuf[0] == 0, "Empty legacy item must be 1 byte (0x00)");
    ItemStack richItem{};
    richItem.uid = 0x1122334455667788ULL;
    richItem.itemId = 80;
    richItem.count = 1;
    richItem.grade = 2;
    richItem.enchantLevel = 7;
    richItem.optionCount = 2;
    richItem.options[0] = {1, 5, 12};
    richItem.options[1] = {0, 9, 250};
    std::vector<uint8_t> richBuf;
    NativeSave::serializeLegacyItem(richBuf, richItem);
    CHECK(richBuf.size() == 1u + 14u + 2u * 3u, "SAVE_SaveItem size must be 1 + 14 + 3*optCount");
    ItemStack loadedItem{};
    size_t rOff = 0;
    CHECK(NativeSave::deserializeLegacyItem(richBuf.data(), richBuf.size(), rOff, loadedItem),
          "SAVE_LoadItem failed");
    CHECK(loadedItem.uid == richItem.uid && loadedItem.itemId == richItem.itemId &&
          loadedItem.count == richItem.count && loadedItem.grade == richItem.grade &&
          loadedItem.enchantLevel == richItem.enchantLevel && loadedItem.optionCount == 2 &&
          loadedItem.options[0].grade == 1 && loadedItem.options[0].optType == 5 &&
          loadedItem.options[0].optValue == 12 &&
          loadedItem.options[1].grade == 0 && loadedItem.options[1].optType == 9 &&
          loadedItem.options[1].optValue == 250,
          "SAVE_LoadItem round-trip mismatch");

    // Phase RE-4 assertions: BossAi (23 named bosses), DarkDevil tether, SilverDragon sweeps, CHAR_GetAttr(0x25)
    CHECK(BossAi::classify(10) == BossArchetype::Satan, "Satan ID 10 mismatch");
    CHECK(BossAi::classify(297) == BossArchetype::DarkDevil, "DarkDevil ID 297 mismatch");
    CHECK(BossAi::classify(186) == BossArchetype::SilverDragon, "SilverDragon ID 186 mismatch");
    CHECK(BossAi::classify(316) == BossArchetype::AdelaSnake, "AdelaSnake ID 316 mismatch");
    CHECK(BossAi::classify(160) == BossArchetype::Brugal, "Brugal ID 160 mismatch");
    CHECK(BossAi::classify(0) == BossArchetype::None, "Non-boss ID 0 must return None");

    Entity ddBoss{}, heroTarget{};
    ddBoss.alive = true;
    ddBoss.refId = 297;
    ddBoss.stats.maxHp = 1000;
    ddBoss.hp = 300; // Phase 2 (<40% HP)
    heroTarget.id = 42;
    heroTarget.alive = true;
    heroTarget.pos = {100.0f, 100.0f};
    uint32_t ddCastAct = 0;
    BossContext bctx;
    bctx.db = &app.database();
    bctx.target = &heroTarget;
    bctx.distToTargetPx = 48.0f;
    bctx.onCastSkill = [&](Entity&, Entity&, uint16_t actId, float, bool, float, bool) {
        ddCastAct = actId;
    };
    CHECK(BossAi::tick(ddBoss, 0.016f, bctx), "DarkDevil tick must execute action");
    CHECK(ddBoss.bossState == 2 && ddBoss.bossTetherTargetId == 42 && ddCastAct != 0,
          "DarkDevil phase 2 must set tether and cast skill");
    CHECK(ddBoss.bossAiCooldown >= 0.0f, "Boss AI cooldown must stay clamped >= 0");

    Entity sdBoss{};
    sdBoss.alive = true;
    sdBoss.refId = 186;
    sdBoss.stats.maxHp = 1000;
    sdBoss.hp = 900;
    sdBoss.pos = {100.0f, 100.0f};
    heroTarget.pos = {60.0f, 100.0f}; // left of SilverDragon -> 0x78
    uint16_t sdAct = 0;
    bctx.distToTargetPx = 40.0f;
    bctx.onCastSkill = [&](Entity&, Entity&, uint16_t actId, float, bool, float, bool) {
        sdAct = actId;
    };
    CHECK(BossAi::tick(sdBoss, 0.016f, bctx) && sdAct == 0x78, "SilverDragon left sweep must use actId 0x78");

    Entity spdEnt{};
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 1.0f, "Base speed pct must be 1.0");
    spdEnt.buffs.push_back({1, 1, "Slow", true, 5.0f, 5.0f});
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 0.5f, "Slow debuff must halve move speed (CHAR_GetAttr 0x25)");
    spdEnt.buffs.clear();
    spdEnt.buffs.push_back({2, 1, "Haste", false, 5.0f, 5.0f});
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 1.25f, "Haste buff must boost move speed (+0.25x)");

    std::cout << "ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!\n";
    return 0;
}
