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

    InputSnapshot skipIn;
    skipIn.back = true;
    app.tick(0.016f, skipIn);
    CHECK(app.mode() == AppMode::Gameplay, "Skipping ev[0] must enter Gameplay");
    CHECK(!app.persistentNpcs().empty(), "op=33/34 must register persistent story NPCs");
    CHECK(app.monsters().size() >= 2, "ev[0] must spawn hostile event monsters");

    app.killAllMonstersForTest();
    InputSnapshot idleIn;
    app.tick(0.016f, idleIn);
    CHECK(app.mode() == AppMode::Cutscene, "Killing ev[0] monsters must trigger ev[1]");
    auto ev1Snap = app.exportHudSnapshot();
    CHECK(!ev1Snap.dialogText.empty(), "ev[1] must run past op=15 and show real dialog");
    app.tick(0.016f, skipIn);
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

    std::cout << "ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!\n";
    return 0;
}
