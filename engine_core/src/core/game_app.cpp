#include "game_app.hpp"
#include <fstream>
#include "phone_skill_text.hpp"
#include "carnia_glyphs.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace inotia3::native {

static constexpr int bagColumns = 8;

namespace {

Rect shopBuyButton(float ox, float oy, float scale) {
    return {ox + 230 * scale, oy + 265 * scale, 110 * scale, 24 * scale};
}

void configureMonsterAwareness(Entity& m, const MonsterDataInfo& ms, bool scriptedCombat) {
    m.monFlags = ms.monFlags;
    m.baseSightHalfTiles = ms.sightTiles * 2;
    m.aggroRangePx = static_cast<float>(ms.sightTiles) * 16.0f;
    m.aggroed = scriptedCombat;
}

constexpr uint16_t kPrayerOfLight = 78;

bool requiresEnemy(const ActSkillData& sk) {
    // T25 distinguishes target selection from T26 effect scope. Solar Ray
    // and Cold Wave have a self origin but damage nearby enemies.
    return sk.targetType==2 || sk.targetType==3 || sk.targetType==6 ||
           (sk.targetType==1 && sk.isAoe);
}

float skillReach(const ActSkillData& sk) {
    switch (sk.actId) {
        case 14: return 140.f;
        case 20: case 52: return 64.f;
        case 48: case 68: return 160.f;
        case 62: case 99: return 180.f;
        default: return sk.rangePx;
    }
}

bool knowsPrayer(const Entity& member) {
    return member.classId==4 && member.skillLevel(kPrayerOfLight)>0;
}

PartyAiMode nextPartyAi(const Entity& member,int direction) {
    int next=(int(member.aiMode)+direction+4)%4;
    if (next==int(PartyAiMode::HealFocus) && !knowsPrayer(member))
        next=(next+direction+4)%4;
    return PartyAiMode(next);
}

bool isUnprovokedPassive(const Entity& m) {
    return !m.aggroed && (m.monFlags & 0x01u) != 0u;
}

// Keep the four corners at native size. Stretch only the straight sections
// of the blank UI2 frame so narrow buttons and tall panels share one border.
void drawMenuFrame(IRender2D& r, TextureHandle sheet, Rect dst, Color tint) {
    if (!sheet) {
        r.drawBorder(dst, 1.0f, tint);
        return;
    }
    const float edge = std::min({7.0f, dst.h * 0.5f, dst.w * 0.5f});
    const float sx[] = {149, 156, 451, 458};
    const float sy[] = {332, 339, 362, 369};
    const float dx[] = {dst.x, dst.x + edge, dst.x + dst.w - edge, dst.x + dst.w};
    const float dy[] = {dst.y, dst.y + edge, dst.y + dst.h - edge, dst.y + dst.h};
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            if (x == 1 && y == 1) continue;
            r.drawTexture(sheet, {sx[x], sy[y], sx[x+1] - sx[x], sy[y+1] - sy[y]},
                          {dx[x], dy[y], dx[x+1] - dx[x], dy[y+1] - dy[y]}, false, tint);
        }
    }
}

// Presentation tuning for bow, crossbow and caster basics (basicAttackActId).
constexpr float rangedVisualScale(uint16_t actId, bool isSkill) {
    return !isSkill && actId >= 6 && actId <= 9 ? 0.5f : 1.0f;
}

} // namespace

std::string GameApp::slotPath(int slot0to3) const {
    return saveDir_ + "/native_slot" + std::to_string(std::clamp(slot0to3, 0, 3) + 1) + ".sav";
}

bool GameApp::slotExists(int slot0to3) const {
    std::error_code ec;
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    return std::filesystem::exists(slotPath(slot0to3), ec) || std::filesystem::exists(legacy, ec);
}

const SaveSlotSummary& GameApp::saveSlotSummary(int slot0to3) const {
    return saveSlotSummaries_[static_cast<size_t>(std::clamp(slot0to3, 0, 3))];
}

// Continue, the system menu and actual loading must see the same member.
// Repair the in-memory copy only. An ordinary player save persists the fix.
bool GameApp::readSlotState(int slot, NativeSaveState& st) const {
    const auto legacy = saveDir_ + "/save" + std::to_string(slot) + ".dat";
    if (!NativeSave::load(slotPath(slot), st) && !NativeSave::loadOriginalSaveDat(legacy, st)) return false;

    // Earlier joins accidentally restored an empty slot over the new actor.
    // Never infer an identity for a named, trained, equipped or ambiguous ally.
    auto& ally = st.party[1];
    const auto& base = ally.baseStats;
    auto& gear = st.inventory.equipped[1];
    if (!st.partyPresent[1] || st.partyPresent[2] || st.prologue.present ||
        ally.refId || !ally.name.empty() || ally.classId || ally.portraitIdx ||
        ally.level != 1 || ally.exp || ally.statPoints || ally.skillPoints || !ally.skillLevels.empty() ||
        base.str != 10 || base.dex != 10 || base.vit != 10 || base.intel != 10 || base.men != 10 || base.luk != 10 ||
        std::any_of(gear.begin(), gear.end(), [](uint16_t id) { return id != 0; })) return true;

    constexpr uint16_t ameli = 39;
    EventVm history;
    history.completedEvents.insert(st.completedEvents.begin(), st.completedEvents.end());
    if (history.soleJoinedActor(db_) != ameli || st.party[0].refId == ameli ||
        std::any_of(st.reserveMercenaries.begin(), st.reserveMercenaries.end(),
                    [](const auto& slot) { return slot.occupied && slot.entity.refId == ameli; }) ||
        std::any_of(st.absentStoryMembers.begin(), st.absentStoryMembers.end(),
                    [](const auto& record) { return record.character.refId == ameli; })) return true;

    const auto bar = ally.storedShortcuts;
    const bool alive = ally.hp > 0;
    auto& items = st.inventory.equippedItems[1];
    if (initStoryMember(1, ameli, ally, gear, items)) {
        ally.storedShortcuts = bar;
        rebuildCharAttrs(ally, &gear, &items, db_);
        ally.hp = alive ? ally.stats.maxHp : 0;
        ally.mp = alive ? ally.stats.maxMp : 0;
    }
    return true;
}

void GameApp::refreshSaveSlotSummaries() {
    ++saveRevision_;
    for (int i = 0; i < 4; ++i) {
        NativeSaveState state;
        SaveSlotSummary s;
        if (readSlotState(i, state)) s = NativeSave::summarize(state);
        // Resolve file presence and format the picker on save revision, never per frame.
        auto& label = tomeLabels_[i];
        label.present = slotExists(i);
        label.first = (i == kAutoSaveSlot) ? "AUTO " : ("S" + std::to_string(i + 1) + " ");
        label.second.clear();
        label.level.clear();
        if (s.exists) {
            const auto role = db_.className(s.heroClassId);
            label.level = "Lv." + std::to_string(s.heroLevel);
            label.first += (s.heroName.empty() ? role : s.heroName).substr(0, 10) + " " + label.level + " " + role;
            label.second = db_.mapName(static_cast<uint16_t>(s.mapId)).substr(0, 20) +
                           "  " + std::to_string(s.gold) + " G";
        } else {
            label.first += label.present ? "[SAVED]" : "- Empty";
        }
        saveSlotSummaries_[static_cast<size_t>(i)] = std::move(s);
    }
}

void GameApp::drawItemIconScaled(IRender2D& r, uint16_t itemId, const Rect& dst, Color tint) const {
    if (itemId == 0) return;
    int iconId = db_.itemIconId(itemId);
    int sheetIdx = 0;
    float sx = 0.0f, sy = 0.0f, sw = 33.0f, sh = 33.0f;
    if (!SpritePack::itemIconRect(iconId, sheetIdx, sx, sy, sw, sh)) return;
    const RgbaImage& img = (sheetIdx == 0) ? sprites_.itemIcons1() : sprites_.itemIcons2();
    TextureHandle tex = getSheetTex(r, img);
    if (!tex) return;
    r.drawTexture(tex, {sx, sy, sw, sh}, dst, false, tint);
}

void GameApp::drawSkillIconScaled(IRender2D& r, int atlasIdx, const Rect& dst, Color tint) const {
    float sx = 0.0f, sy = 0.0f, sw = 38.0f, sh = 38.0f;
    if (!SpritePack::skillIconRect(atlasIdx, sx, sy, sw, sh)) return;
    TextureHandle tex = getSheetTex(r, sprites_.skillIcons());
    if (!tex) return;
    r.drawTexture(tex, {sx, sy, sw, sh}, dst, false, tint);
}

Color GameApp::itemGradeColor(uint8_t grade) {
    switch (grade) {
        case 1: return {128, 198, 255, 255}; // Magic
        case 2: return {255, 212, 92, 255};  // Rare
        case 3: return {214, 152, 255, 255}; // Epic
        case 4: return {255, 132, 108, 255}; // Unique
        default: return {245, 236, 216, 255};
    }
}

const NpcDataInfo& GameApp::cachedNpcInfo(uint16_t npcId) const {
    auto it = npcInfoCache_.find(npcId);
    if (it != npcInfoCache_.end()) return it->second;
    return npcInfoCache_.emplace(npcId, db_.npcInfo(npcId)).first->second;
}

const NpcAbilityData& GameApp::cachedNpcAbility(uint16_t npcId) const {
    auto it = npcAbilityCache_.find(npcId);
    if (it != npcAbilityCache_.end()) return it->second;
    return npcAbilityCache_.emplace(npcId, db_.npcAbilityData(npcId)).first->second;
}

std::string GameApp::formatItemDisplayName(const ItemStack& st, const GameDatabase& db) {
    std::string out = db.itemName(st.itemId);
    if (st.enchantLevel > 0) out += " +" + std::to_string(st.enchantLevel);
    return out;
}

bool GameApp::isPartyWiped() const {
    bool anyPresent = false;
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        anyPresent = true;
        if (party_[i].alive && party_[i].hp > 0) return false;
    }
    return anyPresent;
}

void GameApp::handleWipeOutAction(bool useReviveItem) {
    // 1:1 DrawWipeOutPopupResurrection @ 0x066480 / DrawWipeOutPopupGameOver @ 0x0663b0
    if (useReviveItem) {
        if (!inventory_.removeItem(kResurrectionScrollItemId, 1)) {
            eventTipToast_ = "No Resurrection Scroll!";
            eventTipTimer_ = 1.8f;
            return;
        }
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            party_[i].alive = true;
            party_[i].state = CharState::Idle;
            party_[i].stateTimer = 0.0f;
            party_[i].hitstunTimer = 0.0f;
            party_[i].invulnTimer = 2.0f;
            party_[i].hp = party_[i].stats.maxHp;
            party_[i].mp = party_[i].stats.maxMp;
        }
        recomputePartyStats();
        resetOutOfCombatTimer();
        mode_ = AppMode::Gameplay;
        eventTipToast_ = "Party resurrected!";
        eventTipTimer_ = 2.0f;
        return;
    }
    titleSavePickerOpen_ = false;
    titleCursor_ = 0;
    mode_ = AppMode::Title;
    if (audio_) { audio_->stopAmbient(); audio_->playBgm("Title.ogg", true); }
}

bool GameApp::anySaveExists() const {
    for (int i = 0; i < 4; ++i) {
        if (slotExists(i)) return true;
    }
    return false;
}

void GameApp::clearCombatPools() {
    for (auto& ef : effectPool_) ef.active = false;
    for (auto& pf : floatPool_) pf.active = false;
    for (auto& pr : projectilePool_) pr.active = false;
    pendingStrike_ = {};
    manualPassiveId_=0;
    lockedTargetMonsterId_ = 0;
}

void GameApp::spawnProjectile(Vec2 start, uint32_t targetId, int attackerIdx,
                              uint16_t actId, int skillLv, bool isSkill, int16_t effectId,
                              Vec2 fallbackDir) {
    float dx = fallbackDir.x;
    float dy = fallbackDir.y;
    if (targetId != 0) {
        Vec2 targetPos = start;
        bool found = false;
        for (const auto& m : monsters_) {
            if (m.id == targetId && m.alive) { targetPos = m.pos; found = true; break; }
        }
        if (!found) return;
        dx = targetPos.x - start.x;
        dy = targetPos.y - start.y;
    }
    float d = std::sqrt(dx * dx + dy * dy);
    if (d < 0.001f) { dx = 0.0f; dy = 1.0f; d = 1.0f; }
    size_t bestIdx = 0;
    float maxAge = -1.0f;
    for (size_t i = 0; i < kMaxProjectiles; ++i) {
        if (!projectilePool_[i].active) { bestIdx = i; break; }
        if (projectilePool_[i].age > maxAge) { maxAge = projectilePool_[i].age; bestIdx = i; }
    }
    // 1:1 ACTTRANSMITBASE (T27) + ACTTRANSMIT_ADDBASE (T30)
    const ActTransmitData tx = db_.actTransmitInfo(actId);
    const ActSkillData sk = db_.actSkillMeta(actId, skillLv);
    const float speed = tx.valid ? tx.speedPxPerSec : 240.0f;
    const float offY = (tx.valid && tx.spawnOffsetY != 0) ? std::clamp<float>(tx.spawnOffsetY, -28.0f, 8.0f) : -10.0f;
    const float offX = tx.valid ? (static_cast<float>(tx.spawnOffsetX) * 0.25f) : 0.0f;
    bool aoeImpact = false;
    if (isSkill) {
        std::array<ActUnitEntry, 8> units{};
        const int uc = db_.actUnitsFor(actId, units);
        for (int i = 0; i < uc; ++i) {
            if (units[static_cast<size_t>(i)].scope == 3u) { aoeImpact = true; break; }
        }
    }
    ActiveProjectile& pr = projectilePool_[bestIdx];
    pr.active = true;
    pr.pos = {start.x + offX, start.y + offY};
    pr.vel = {(dx / d) * speed, (dy / d) * speed};
    pr.speed = speed;
    pr.transmitMode = tx.valid ? tx.mode : 1u;
    pr.transmitFlags = tx.valid ? tx.flags : 0u;
    pr.transmitVisualId = tx.valid ? tx.visualId : 0u;
    pr.targetMonsterId = targetId;
    pr.attackerPartyIdx = std::clamp(attackerIdx, 0, 2);
    pr.actId = actId;
    pr.skillLv = std::max(1, skillLv);
    pr.isSkill = isSkill;
    pr.effectId = effectId;
    pr.impactEffectId = (tx.valid && tx.impactEffectId >= 0) ? tx.impactEffectId : sk.hitEffectId;
    pr.aoeOnImpact = aoeImpact;
    pr.aoeRadiusPx = 64.0f;
    pr.triggersShake = sk.triggersShake;
    pr.flipH = (dx < 0.0f);
    pr.groundOffsetY = offY;
    pr.age = 0.0f;
    pr.maxAge = 1.2f;
}

void GameApp::cancelPartyAttacks(int slot) {
    if (pendingStrike_.attackerPartyIdx==slot) pendingStrike_.active=false;
    for (auto& shot:projectilePool_)
        if (shot.attackerPartyIdx==slot) shot.active=false;
    for (auto& fx:effectPool_)
        if (fx.ownerSlot==slot) fx.active=false;
}

void GameApp::updateProjectiles(float dt) {
    for (auto& pr : projectilePool_) {
        if (!pr.active) continue;
        pr.age += dt;
        if (pr.age >= pr.maxAge) { pr.active = false; continue; }
        Entity* tgt = nullptr;
        const int slot = pr.attackerPartyIdx;
        if (slot < 0 || slot >= 3 || !partyPresent_[slot] || !party_[slot].alive || party_[slot].hp <= 0) {
            pr.active = false;
            continue;
        }
        Entity& projAtk = party_[slot];
        if (pr.targetMonsterId != 0) {
            for (auto& m : monsters_) {
                if (m.id == pr.targetMonsterId && m.alive) { tgt = &m; break; }
            }
        } else {
            // Untargeted forward projectile: hit first alive hostile monster within 20px
            for (auto& m : monsters_) {
                if (!m.alive || !projAtk.isHostileTo(m)) continue;
                float dx = m.pos.x - pr.pos.x;
                float dy = (m.pos.y - 10.0f) - pr.pos.y;
                if (dx * dx + dy * dy <= 20.0f * 20.0f) {
                    tgt = &m;
                    pr.targetMonsterId = m.id;
                    break;
                }
            }
        }
        if (tgt) {
            float dx = tgt->pos.x - pr.pos.x;
            float dy = (tgt->pos.y - 10.0f) - pr.pos.y;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d <= 20.0f) {
                const Vec2 footPos = {pr.pos.x, pr.pos.y - pr.groundOffsetY};
                if (!map_.collision().hasLineOfSight(footPos, tgt->pos)) {
                    if (pr.impactEffectId >= 0) spawnEffectById(pr.pos, pr.impactEffectId, pr.flipH, -1, 0, 0.6f);
                    pr.active = false;
                    continue;
                }
                Entity& atk = projAtk;
                ActSkillData sk = db_.actSkillMeta(pr.actId, pr.skillLv);
                Vec2 hitPos = tgt->pos;
                if (pr.isSkill && pr.aoeOnImpact) {
                    std::array<uint32_t, 8> hitIds{};
                    int hitCnt = 0;
                    const float r2 = pr.aoeRadiusPx * pr.aoeRadiusPx;
                    for (const auto& m : monsters_) {
                        if (!m.alive || !atk.isHostileTo(m) || hitCnt >= 8) continue;
                        float mdx = m.pos.x - hitPos.x;
                        float mdy = m.pos.y - hitPos.y;
                        if (mdx * mdx + mdy * mdy <= r2 && (!phoneUi_ || map_.collision().hasLineOfSight(hitPos,m.pos))) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
                    }
                    for (int hi = 0; hi < hitCnt; ++hi) {
                        for (auto& m : monsters_) {
                            if (m.id == hitIds[static_cast<size_t>(hi)] && m.alive) {
                                executeActUnitsOnTarget(atk, m, pr.actId, pr.skillLv, true, true);
                                break;
                            }
                        }
                    }
                } else {
                    // Routes both skills and basic ranged attacks (Bow=6, XBow=7, Priest=8, Wizard=9)
                    executeActUnitsOnTarget(atk, *tgt, pr.actId, pr.skillLv, true, true);
                }
                const int16_t impact = pr.impactEffectId >= 0 ? pr.impactEffectId : pr.effectId;
                spawnEffectById(hitPos, impact, pr.flipH, -1, 0, rangedVisualScale(pr.actId, pr.isSkill));
                if (pr.isSkill && sk.hitEffectId >= 0 && sk.hitEffectId != pr.impactEffectId) {
                    spawnEffectById(hitPos, sk.hitEffectId, pr.flipH);
                }
                if (pr.triggersShake) map_.triggerShake(0.18f, 2.5f);
                pr.active = false;
                continue;
            }
            const float speed = (pr.speed > 1.0f) ? pr.speed : 240.0f;
            pr.vel = {(dx / d) * speed, (dy / d) * speed};
            pr.flipH = (dx < 0.0f);
        }
        const Vec2 prevFoot = {pr.pos.x, pr.pos.y - pr.groundOffsetY};
        pr.pos.x += pr.vel.x * dt;
        pr.pos.y += pr.vel.y * dt;
        // Stop projectiles on solid walls while allowing shots over cliffs/mountains/elevated ground
        const Vec2 nextFoot = {pr.pos.x, pr.pos.y - pr.groundOffsetY};
        const int ptx = static_cast<int>(std::floor(nextFoot.x / CollisionGrid::kTilePx));
        const int pty = static_cast<int>(std::floor(nextFoot.y / CollisionGrid::kTilePx));
        if (map_.collision().isProjectileBlocked(ptx, pty) ||
            !map_.collision().hasLineOfSight(prevFoot, nextFoot)) {
            if (pr.impactEffectId >= 0) spawnEffectById(pr.pos, pr.impactEffectId, pr.flipH, -1, 0, 0.6f);
            pr.active = false;
            continue;
        }
    }
}

void GameApp::spawnEffectById(Vec2 pos, int16_t effectId, bool flipH,
                              int ownerSlot, uint32_t ownerMonsterId, float visualScale) {
    if (effectId < 0) return;
    EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(effectId));
    if (ei.valid) spawnEffect(pos, ei, flipH, ownerSlot, ownerMonsterId, visualScale);
}

void GameApp::spawnEffect(Vec2 pos, const EffectInfoData& ei, bool flipH,
                          int ownerSlot, uint32_t ownerMonsterId, float visualScale) {
    uint8_t pk = static_cast<uint8_t>(std::max<int8_t>(0, ei.packId));
    uint32_t fc = sprites_.effectFrameCount(ei.animChunkIdx, pk);
    if (fc == 0) fc = 1;
    size_t bestIdx = 0;
    float maxAge = -1.0f;
    for (size_t i = 0; i < kMaxActiveEffects; ++i) {
        if (!effectPool_[i].active) { bestIdx = i; break; }
        if (effectPool_[i].age > maxAge) { maxAge = effectPool_[i].age; bestIdx = i; }
    }
    ActiveEffect& ef = effectPool_[bestIdx];
    ef.active = true;
    ef.pos = pos;
    ef.visualScale = visualScale;
    ef.animChunkIdx = ei.animChunkIdx;
    ef.packId = pk;
    ef.layer = (ei.layer == 0) ? 0u : static_cast<uint8_t>(ei.layer);
    // CHAR_AddActEffect 0x7c9f8: only actor effects follow their owner.
    ef.ownerSlot = ef.layer == 1 ? ownerSlot : -1;
    ef.ownerMonsterId = ef.layer == 1 ? ownerMonsterId : 0;
    ef.frameCount = fc;
    ef.flipH = flipH;
    ef.age = 0.0f;
    ef.duration = std::max(0.14f, static_cast<float>(fc) / 14.0f);
}

void GameApp::spawnFloatNum(Vec2 pos, int value, bool crit, bool heal, float ttl, bool evade,
                            CombatOutcome outcome, bool isPartyHit) {
    size_t bestIdx = 0;
    float minTtl = 1e9f;
    for (size_t i = 0; i < kMaxFloatNums; ++i) {
        if (!floatPool_[i].active) { bestIdx = i; break; }
        if (floatPool_[i].fn.ttl < minTtl) { minTtl = floatPool_[i].fn.ttl; bestIdx = i; }
    }
    floatPool_[bestIdx].active = true;
    floatPool_[bestIdx].fn = {pos, value, crit, heal, ttl, evade, outcome, isPartyHit, std::max(0.01f, ttl)};
}

Color GameApp::computeEntityColorFilter(const Entity& e) const {
    // 1:1 CHAR_Draw @0x7bc58 + .rodata filter table @0x11fc0c
    Color c{255, 255, 255, 255};
    const int p3 = static_cast<int>(animTime_ * 8.0f) % 3;
    const int p4 = static_cast<int>(animTime_ * 8.0f) % 4;
    if (e.hasState(1) || e.hasState(14)) {
        static constexpr Color kToxic[3] = {{168, 255, 120, 255}, {138, 255, 38, 255}, {148, 242, 146, 255}};
        c = kToxic[p3];
    } else if (e.hasState(8)) {
        static constexpr Color kBlood[3] = {{240, 112, 106, 255}, {255, 20, 0, 255}, {255, 136, 130, 255}};
        c = kBlood[p3];
    } else if (e.hasState(15) || e.hasState(19) || e.stunTimer > 0.0f) {
        static constexpr Color kDestr[3] = {{112, 136, 255, 255}, {70, 115, 255, 255}, {148, 96, 255, 255}};
        c = kDestr[p3];
    } else if (e.bossTetherTargetId != 0) {
        static constexpr uint8_t kDark[4] = {195, 165, 135, 165};
        const uint8_t d = kDark[p4];
        c = {d, static_cast<uint8_t>(d - 15), static_cast<uint8_t>(std::min(255, d + 20)), 255};
    } else if (e.hitstunTimer > 0.07f) {
        c = {255, 210, 190, 255};
    }
    if (e.isStealthed() || e.hasState(10)) c.a = 128;
    return c;
}

void GameApp::drawEntityOngoingAuras(IRender2D& r, const Entity& e, const WorldView& wv, bool groundPass) const {
    if (!e.alive || (phoneUi_ && mode_==AppMode::Cutscene) ||
        (e.buffs.empty() && !e.activeStateMask())) return;
    std::array<bool,128> drawn{};
    auto drawAuraFx = [&](int8_t fxId) {
        if (fxId < 0 || (phoneUi_ && drawn[fxId])) return;
        drawn[fxId]=true;
        const EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(fxId));
        if (!ei.valid || ((ei.layer == 0) != groundPass)) return;
        const uint8_t pk = static_cast<uint8_t>(std::max<int8_t>(0, ei.packId));
        const uint32_t fc = std::max(1u, sprites_.effectFrameCount(ei.animChunkIdx, pk));
        const uint32_t step = static_cast<uint32_t>(animTime_ * 12.0f) % fc;
        const CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + pk), ei.animChunkIdx, step, nullptr, -1, false, true);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            const float cx = (e.pos.x - wv.camX) * wv.scale;
            const float cy = (e.pos.y - wv.camY) * wv.scale;
            const bool add = cs.additive;
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {wv.snapX(cx - cs.ax * wv.scale), wv.snapY(cy - cs.ay * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, static_cast<uint8_t>(phoneUi_ ? 85 : 215)}, add);
        }
    };
    for (const auto& b : e.buffs) {
        if (b.remainingSec <= 0.0f) continue;
        const BuffMetaInfo bm = db_.buffMeta(b.buffId);
        drawAuraFx(bm.bodyEffectId);
        drawAuraFx(bm.topEffectId);
    }
    for (size_t s = 0; s < Entity::kMaxCharStates; ++s) {
        if (e.stateTimers[s] <= 0.0f) continue;
        const BuffMetaInfo sm = db_.charStateMeta(static_cast<uint8_t>(s));
        drawAuraFx(sm.bodyEffectId);
    }
}

GameApp::CachedSprite GameApp::getCombatDigitSprite(IRender2D& r, int digit0to9, int style0to2) const {
    if (digit0to9 < 0 || digit0to9 > 9) return {};
    const int st = std::clamp(style0to2, 0, 2);
    CachedSprite& slot = imgFontDigitCache_[static_cast<size_t>(st * 10 + digit0to9)];
    if (slot.tex != 0 || slot.lastUsedFrame != 0) return slot;
    slot.lastUsedFrame = 1;
    RgbaImage img;
    if (sprites_.decodeCombatDigit(digit0to9, st, img) && img.valid()) {
        slot.tex = r.createTexture(img.width, img.height, img.rgba.data(), false);
        slot.w = img.width;
        slot.h = img.height;
        slot.ax = img.anchorX;
        slot.ay = img.anchorY;
        slot.additive = false;
    }
    return slot;
}

void GameApp::setViewport(ViewportConfig vp) {
    const auto before = map_.computeWorldView(vp_);
    const bool resized = vp_.logicalW != vp.logicalW || vp_.logicalH != vp.logicalH;
    const bool changedControls = phoneUi_ && vp_.showControllerHints != vp.showControllerHints;
    vp_ = vp;
    if (resized && bookDrag_.raw>=0) moveBook(0,0,3);
    if (changedControls && mode_ == AppMode::PauseMenu) {
        upgrade_={};
        bookDrag_={};
        phoneHome_ = phoneItem_ = false;
        use_={};
        stagedStats_={};
        pauseSkillAction_ = -1;
    }
    if (resized && !classPreviews_[0].name.empty()) prepareClassLabels();
    if (map_.mapId() >= 0) restoreViewCenter(before);
}

void GameApp::setPhonePixelScale(int factor) {
    if (!phoneUi_ || (factor!=4 && factor!=5) || factor==map_.pixelScale()) return;
    const auto before=map_.computeWorldView(vp_);
    map_.setPixelScale(factor);
    if (map_.mapId()>=0) restoreViewCenter(before);
}

void GameApp::setWorldViewHeight(float h) {
    const auto before = map_.computeWorldView(vp_);
    map_.setViewHeight(h);
    if (map_.mapId() >= 0) restoreViewCenter(before);
}

void GameApp::restoreViewCenter(const WorldView& before) {
    // Keep the current shot during a pan, a choice, or an off-screen line.
    const Vec2 center{before.camX + before.viewW * 0.5f, before.camY + before.viewH * 0.5f};
    map_.snapCamera(mode_ == AppMode::Cutscene ? center : party_[activePartyIdx_].pos, vp_);
}

void GameApp::resetOutOfCombatTimer() {
    outOfCombatTimer_ = 0.0f;
    outOfCombatRegenAccum_ = 0.0f;
}

void GameApp::playSfxById(int16_t sfxId) const {
    if (!audio_ || !sfxVolume_ || sfxId < 0) return;
    const std::string fn = db_.sfxFilename(sfxId);
    if (!fn.empty()) audio_->playSfx(fn);
}

void GameApp::playCombatHitSound(const Entity& attacker, int attackerPartyIdx, uint16_t actId, CombatOutcome outcome) const {
    // 1:1 CHAR_PlayHitSound @0x7dda0
    if (!audio_ || !sfxVolume_) return;
    int16_t sfxId = -1;
    if (outcome == CombatOutcome::WeaponBlock) {
        sfxId = 56; // Common_Buckler_Defense
    } else if (outcome == CombatOutcome::ShieldBlock) {
        sfxId = 57; // Common_Iron_Defense
    } else if (attacker.kind == EntityKind::Monster || attacker.kind == EntityKind::Boss) {
        if (outcome == CombatOutcome::Miss || outcome == CombatOutcome::Evade || outcome == CombatOutcome::PerfectEvade) {
            sfxId = 55;
        } else {
            const MonsterDataInfo msi = db_.monsterStats(attacker.refId);
            sfxId = (msi.sfxHit > 0) ? static_cast<int16_t>(msi.sfxHit) : 58;
        }
    } else {
        const bool missed = (outcome == CombatOutcome::Miss || outcome == CombatOutcome::Evade || outcome == CombatOutcome::PerfectEvade);
        const int eqSlot = (actId == 11) ? 7 : 6;
        const uint16_t weap = (attackerPartyIdx >= 0 && attackerPartyIdx < 3)
            ? inventory_.equipped[static_cast<size_t>(attackerPartyIdx)][static_cast<size_t>(eqSlot)]
            : 0;
        if (missed) {
            sfxId = db_.weaponHitSfxId(weap, attacker.classId, false, true);
        } else {
            sfxId = db_.actHitSfxId(actId);
            if (sfxId < 0) {
                sfxId = db_.weaponHitSfxId(weap, attacker.classId, outcome == CombatOutcome::Critical, false);
            }
        }
    }
    if (sfxId >= 0) {
        const std::string fn = db_.sfxFilename(sfxId);
        if (!fn.empty()) audio_->playSfx(fn);
    }
}

void GameApp::enterLasielPrologue() {
    activatePartyBar(0);
    prologueBlockActive_ = true;
    resetOutOfCombatTimer();
    if (!hasSavedMainHero_) {
        party_[0].faction = 0;
        savedMainHero_ = party_[0];
        savedHeroEquip_ = inventory_.equipped[0];
        savedHeroEquipItems_ = inventory_.equippedItems[0];
        savedHeroShortcuts_ = inventory_.shortcuts;
        savedHeroPage_ = shortcutPage_;
        shortcutPage_ = 0;
        hasSavedMainHero_ = true;
    }
    NpcAbilityData ab = db_.npcAbilityData(283);
    party_[0].refId = 283;
    party_[0].kind = EntityKind::Hero;
    party_[0].id = 1;
    party_[0].faction = 0;
    party_[0].alive = true;
    party_[0].name = "Lasiel";
    party_[0].classId = ab.classId;
    party_[0].level = ab.level;
    party_[0].portraitIdx = db_.portraitIconForChar(2, 283, ab.classId);
    if (ab.hasStats) party_[0].baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men, ab.luk};
    party_[0].state = CharState::Idle;
    party_[0].activeSkillActId = 0;
    party_[0].stateTimer = 0.0f;
    party_[0].buffs.clear();
    // Apply Lasiel's authentic prologue equipment & skills from NPCABILITYBASE[283]
    inventory_.equipped[0] = ab.equipSlots;
    inventory_.equippedItems[0] = {};
    for (size_t s = 0; s < Inventory::kEquipSlots; ++s) {
        if (ab.equipSlots[s] > 0) inventory_.equippedItems[0][s].itemId = ab.equipSlots[s];
    }
    party_[0].skillLevels.clear();
    for (const auto& sk : ab.skills) {
        party_[0].skillLevels[sk.first] = sk.second;
    }
    inventory_.shortcuts = {};
    int scIdx = 0;
    for (const auto& sk : ab.skills) {
        ActSkillData meta = db_.actSkillMeta(sk.first, sk.second);
        if (meta.cooldownSec > 0.0f && scIdx < 4 && sk.first != 23 && sk.first != 25) {
            inventory_.bindShortcut(scIdx++, 1, sk.first);
        }
    }
    inventory_.bindShortcut(5, 2, 5); // Healing Potion (S)
    recomputePartyStats();
    party_[0].hp = party_[0].stats.maxHp;
    party_[0].mp = party_[0].stats.maxMp;
}

void GameApp::exitLasielPrologue() {
    activatePartyBar(0);
    prologueBlockActive_ = false;
    resetOutOfCombatTimer();
    const Vec2 curPos = party_[0].pos;
    const int curFacing = party_[0].facing;
    if (hasSavedMainHero_) {
        party_[0] = savedMainHero_;
        inventory_.equipped[0] = savedHeroEquip_;
        inventory_.equippedItems[0] = savedHeroEquipItems_;
        inventory_.shortcuts = savedHeroShortcuts_;
        shortcutPage_ = savedHeroPage_;
        party_[0].refId = 0;
        hasSavedMainHero_ = false;
    }
    party_[0].pos = party_[0].prevPos = party_[0].cutsceneTarget = curPos;
    party_[0].hasCutsceneMove = party_[0].isMoving = false;
    party_[0].facing = curFacing;
    party_[0].kind = EntityKind::Hero;
    party_[0].id = 1;
    party_[0].faction = 0;
    party_[0].alive = true;
    party_[0].state = CharState::Idle;
    party_[0].activeSkillActId = 0;
    party_[0].stateTimer = 0.0f;
    party_[0].hitstunTimer = 0.0f;
    party_[0].buffs.clear();
    activePartyIdx_ = 0;
    menuCharIdx_ = 0;
    eventCombatActive_ = false;
    recomputePartyStats();
    party_[0].hp = party_[0].stats.maxHp;
    party_[0].mp = party_[0].stats.maxMp;
}

void GameApp::enterEventPartyBlock() {
    // 1:1 MERCENARYSYSTEM_SetEventBlockOn @0x94ce0: stash party slots 1..2 only; never touch party_[0].
    activatePartyBar(0);
    prologueBlockActive_ = true;
    resetOutOfCombatTimer();
    if (!hasSavedEventBlockParty_) {
        for (int i = 1; i < 3; ++i) {
            savedBlockParty_[static_cast<size_t>(i - 1)] = party_[i];
            savedBlockPresent_[static_cast<size_t>(i - 1)] = partyPresent_[i];
            savedBlockEquip_[static_cast<size_t>(i - 1)] = inventory_.equipped[i];
            savedBlockEquipItems_[static_cast<size_t>(i - 1)] = inventory_.equippedItems[i];
            party_[i] = Entity{};
            partyPresent_[i] = false;
            inventory_.equipped[i] = {};
            inventory_.equippedItems[i] = {};
        }
        hasSavedEventBlockParty_ = true;
        menuCharIdx_ = 0;
    }
}

void GameApp::exitEventPartyBlock() {
    // 1:1 MERCENARYSYSTEM_SetEventBlockOff @0x94d2c: clear temp event allies and restore saved slots 1..2.
    activatePartyBar(0);
    prologueBlockActive_ = false;
    resetOutOfCombatTimer();
    eventCombatActive_ = false;
    for (int i = 1; i < 3; ++i) {
        party_[i] = Entity{};
        partyPresent_[i] = false;
        inventory_.equipped[i] = {};
        inventory_.equippedItems[i] = {};
    }
    if (hasSavedEventBlockParty_) {
        for (int i = 1; i < 3; ++i) {
            party_[i] = savedBlockParty_[static_cast<size_t>(i - 1)];
            partyPresent_[i] = savedBlockPresent_[static_cast<size_t>(i - 1)];
            inventory_.equipped[i] = savedBlockEquip_[static_cast<size_t>(i - 1)];
            inventory_.equippedItems[i] = savedBlockEquipItems_[static_cast<size_t>(i - 1)];
            if (partyPresent_[i]) {
                party_[i].pos = party_[0].pos;
                party_[i].prevPos = party_[0].pos;
                party_[i].faction = 0;
            }
        }
        hasSavedEventBlockParty_ = false;
        recomputePartyStats();
        dedupePartyNpcs();
    }
}

void GameApp::swapMainPlayer(uint8_t actorType, uint16_t actorId) {
    // 1:1 EVTSYSTEM_Process op=49 @0x87f8a: swap party_[0] to Lasiel/Ameli/Candace/Haldeit or back to Lucio (0,0).
    if (actorType == 0 && actorId == 0) {
        if (!hasSavedMainHero_) return;
        const uint16_t outgoingRef = party_[0].refId;
        if (outgoingRef != 0 && outgoingRef != 283) {
            auto existing = std::find_if(absentStoryMembers_.begin(), absentStoryMembers_.end(),
                [outgoingRef](const StoryMemberSnapshot& s) { return s.character.refId == outgoingRef; });
            StoryMemberSnapshot snap{party_[0], inventory_.equipped[0], inventory_.equippedItems[0]};
            if (existing == absentStoryMembers_.end()) absentStoryMembers_.push_back(std::move(snap));
            else *existing = std::move(snap);
        }
        const Vec2 targetPos = party_[0].pos;
        const int targetFacing = party_[0].facing;
        activatePartyBar(0);
        party_[0] = savedMainHero_;
        inventory_.equipped[0] = savedHeroEquip_;
        inventory_.equippedItems[0] = savedHeroEquipItems_;
        inventory_.shortcuts = savedHeroShortcuts_;
        shortcutPage_ = savedHeroPage_;
        party_[0].refId = 0;
        party_[0].pos = party_[0].prevPos = party_[0].cutsceneTarget = targetPos;
        party_[0].hasCutsceneMove = party_[0].isMoving = false;
        party_[0].facing = targetFacing;
        party_[0].kind = EntityKind::Hero;
        party_[0].id = 1;
        party_[0].faction = 0;
        party_[0].state = CharState::Idle;
        party_[0].activeSkillActId = 0;
        party_[0].stateTimer = 0.0f;
        party_[0].hitstunTimer = 0.0f;
        party_[0].buffs.clear();
        hasSavedMainHero_ = false;
        activePartyIdx_ = 0;
        menuCharIdx_ = 0;
        recomputePartyStats();
        dedupePartyNpcs();
        if (!cameraOverrideActive_) map_.snapCamera(party_[0].pos, vp_);
        return;
    }
    if (actorType != 2 || actorId == 0) return;
    if (actorId == 283 && !hasSavedMainHero_) {
        enterLasielPrologue();
        return;
    }
    if (party_[0].refId == actorId) return;
    Vec2 targetPos = party_[0].pos;
    int targetFacing = party_[0].facing;
    bool foundActorPos = false;
    for (const auto& n : npcs_) {
        if (n.refId == actorId) {
            targetPos = n.pos;
            targetFacing = n.facing;
            foundActorPos = true;
            break;
        }
    }
    if (!foundActorPos) {
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) {
                targetPos = party_[i].pos;
                targetFacing = party_[i].facing;
                break;
            }
        }
    }
    activatePartyBar(0);
    if (!hasSavedMainHero_) {
        savedMainHero_ = party_[0];
        savedHeroEquip_ = inventory_.equipped[0];
        savedHeroEquipItems_ = inventory_.equippedItems[0];
        savedHeroShortcuts_ = inventory_.shortcuts;
        savedHeroPage_ = shortcutPage_;
        shortcutPage_ = 0;
        hasSavedMainHero_ = true;
    } else if (party_[0].refId != 0 && party_[0].refId != 283) {
        const uint16_t outgoingRef = party_[0].refId;
        auto existing = std::find_if(absentStoryMembers_.begin(), absentStoryMembers_.end(),
            [outgoingRef](const StoryMemberSnapshot& s) { return s.character.refId == outgoingRef; });
        StoryMemberSnapshot snap{party_[0], inventory_.equipped[0], inventory_.equippedItems[0]};
        if (existing == absentStoryMembers_.end()) absentStoryMembers_.push_back(std::move(snap));
        else *existing = std::move(snap);
    }

    bool fresh = false;
    bool loaded = false;
    for (int i = 1; i < 3; ++i) {
        if (!partyPresent_[i] || party_[i].refId != actorId) continue;
        party_[0] = party_[i];
        inventory_.equipped[0] = inventory_.equipped[i];
        inventory_.equippedItems[0] = inventory_.equippedItems[i];
        party_[i] = Entity{};
        partyPresent_[i] = false;
        inventory_.equipped[i] = {};
        inventory_.equippedItems[i] = {};
        loaded = true;
        break;
    }
    if (!loaded) {
        auto saved = std::find_if(absentStoryMembers_.begin(), absentStoryMembers_.end(),
            [actorId](const StoryMemberSnapshot& s) { return s.character.refId == actorId; });
        if (saved != absentStoryMembers_.end()) {
            party_[0] = saved->character;
            inventory_.equipped[0] = saved->equipment;
            inventory_.equippedItems[0] = saved->equipmentItems;
            absentStoryMembers_.erase(saved);
            loaded = true;
        }
    }
    if (!loaded) {
        for (auto& slot : mercenaries_.reserveSlotsMutable()) {
            if (!slot.occupied || slot.entity.refId != actorId) continue;
            party_[0] = slot.entity;
            inventory_.equipped[0] = slot.equipped;
            inventory_.equippedItems[0] = {};
            for (size_t s = 0; s < Inventory::kEquipSlots; ++s) {
                if (slot.equipped[s] > 0) inventory_.equippedItems[0][s].itemId = slot.equipped[s];
            }
            slot = {};
            loaded = true;
            break;
        }
    }
    if (!loaded) {
        fresh = true;
        NpcAbilityData ab = db_.npcAbilityData(actorId);
        party_[0] = Entity{};
        party_[0].refId = actorId;
        party_[0].name = db_.npcName(actorId);
        if (party_[0].name.empty()) party_[0].name = (actorId == 283) ? "Lasiel" : "Hero";
        party_[0].classId = (ab.classId >= 0 && ab.classId < 6) ? ab.classId : 0;
        party_[0].level = std::max(1, ab.level);
        party_[0].portraitIdx = db_.portraitIconForChar(2, actorId, party_[0].classId);
        if (ab.hasStats) party_[0].baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men, ab.luk};
        inventory_.equipped[0] = ab.equipSlots;
        inventory_.equippedItems[0] = {};
        for (size_t s = 0; s < Inventory::kEquipSlots; ++s) {
            if (ab.equipSlots[s] > 0) inventory_.equippedItems[0][s].itemId = ab.equipSlots[s];
        }
        party_[0].skillLevels.clear();
        for (const auto& sk : ab.skills) party_[0].skillLevels[sk.first] = sk.second;
        party_[0].skillPoints = std::max(0, party_[0].level - 1);
        inventory_.shortcuts = {};
        int scIdx = 0;
        for (const auto& sk : ab.skills) {
            ActSkillData meta = db_.actSkillMeta(sk.first, sk.second);
            if (meta.cooldownSec > 0.0f && scIdx < 4 && sk.first != 23 && sk.first != 25) {
                inventory_.bindShortcut(scIdx++, 1, sk.first);
            }
        }
        inventory_.bindShortcut(5, 2, 5);
    }
    party_[0].pos = party_[0].prevPos = party_[0].cutsceneTarget = targetPos;
    party_[0].hasCutsceneMove = party_[0].isMoving = false;
    party_[0].facing = targetFacing;
    party_[0].kind = EntityKind::Hero;
    party_[0].id = 1;
    party_[0].faction = 0;
    party_[0].alive = true;
    party_[0].state = CharState::Idle;
    party_[0].activeSkillActId = 0;
    party_[0].stateTimer = 0.0f;
    party_[0].buffs.clear();
    activePartyIdx_ = 0;
    menuCharIdx_ = 0;
    recomputePartyStats();
    if (fresh || party_[0].hp <= 0) {
        party_[0].hp = party_[0].stats.maxHp;
        party_[0].mp = party_[0].stats.maxMp;
    }
    dedupePartyNpcs();
    if (!cameraOverrideActive_) map_.snapCamera(party_[0].pos, vp_);
}

bool GameApp::init(const std::string& resDir, const std::string& saveDir,
                   ViewportConfig vp, IAudioSink* audio) {
    resDir_ = resDir;
    guideMaps_.clear();
    guide_={};
    trackedQuest_=-1;
    saveDir_ = saveDir;
    if (phoneUi_) {
        std::ifstream options(saveDir_+"/phone-options.txt");
        // The old file contains only mute and climate. Keep that prefix for downgrades.
        bool mute = false, climate = true;
        int bgm, sfx, opacity;
        hudOpacity_=80;
        bgmVolume_ = sfxVolume_ = 100;
        if (options >> mute >> climate) {
            climate_ = climate;
            if (options >> bgm >> sfx) {
                bgmVolume_ = std::clamp(bgm, 0, 100);
                sfxVolume_ = std::clamp(sfx, 0, 100);
                if (options >> opacity) hudOpacity_=std::clamp(opacity,0,100);
            } else if (mute) bgmVolume_ = sfxVolume_ = 0;
        }
        soundDirty_ = soundRequested_ = false;
    }
    vp_ = vp;
    audio_ = audio;
    if (audio_ && phoneUi_) audio_->setVolume(bgmVolume_, sfxVolume_);

    if (!db_.load(resDir_)) return false;
    monsterInfoCache_.clear();
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
    sprites_.loadAll(resDir_);
    fonts_.loadLanguage(resDir_, languageId_);
    map_.loadMap(resDir_, 10, db_, nullptr);
    classSelectMap_.loadMap(resDir_, 134, db_, nullptr);
    for (int i = 0; i < 6; ++i) classPreviews_[i] = db_.classStarterInfo(i);
    prepareClassLabels();

    mode_ = AppMode::Title;
    startNewGame(1); // Pre-populate starter hero so demo/title looks alive
    events_.reset();
    portalCooldownSec_ = 0.0f;
    mode_ = AppMode::Title;
    refreshSaveSlotSummaries();
    if (audio_) { audio_->stopAmbient(); audio_->playBgm("Title.ogg", true); }
    return true;
}

void GameApp::selectClass(int id) {
    const int next = ((id % 6) + 6) % 6;
    if (next != selectedClassId_) classDescElapsed_ = 0.0f;
    selectedClassId_ = next;
}

bool GameApp::beginQuest(uint16_t id, bool scripted) {
    if (quests_.startWithSupplies(id, inventory_, db_)) return true;
    // A one-shot story event cannot offer the parcel again. Keep the quest
    // active so the next interaction or load can retry after a slot frees up.
    if (scripted && db_.questMeta(id).completeType == 2 && quests_.acceptQuest(id)) {
        eventTipToast_ = "Free a quest slot, then talk again";
        noticeElapsed_ = 0.0f;
        eventTipTimer_ = 3.5f;
        return true;
    }
    if (!quests_.isCompleted(id)) {
        eventTipToast_ = "Make room for quest supplies";
        eventTipTimer_ = 2.0f;
    }
    return false;
}

bool GameApp::investigateItem(int index) {
    if (!shop_.repairBagIndex(index, inventory_, db_)) return false;
    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
    return true;
}

bool GameApp::initStoryMember(int slot, uint16_t actorId, Entity& ally,
                         std::array<uint16_t, Inventory::kEquipSlots>& equipment,
                         std::array<ItemStack, Inventory::kEquipSlots>& items) const {
    if (slot < 1 || slot >= 3) return false;
    const NpcAbilityData ab = db_.npcAbilityData(actorId);
    if (!ab.hasStats || ab.classId < 0 || ab.classId >= 6) return false;

    // CHARSYSTEM_ApplyNPCInfo (0x83a28) builds the character from T50 before
    // PARTY_IncludeEvent assigns a slot. Starting actions are free grants.
    ally = Entity{};
    ally.id = static_cast<uint32_t>(10 + slot);
    ally.kind = EntityKind::Ally;
    ally.faction = 0;
    ally.refId = actorId;
    ally.classId = ab.classId;
    ally.level = ab.level;
    ally.name = db_.npcName(actorId);
    ally.portraitIdx = db_.portraitIconForChar(2, actorId, ab.classId);
    ally.baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men, ab.luk};
    // CHAR_Initialize starts at 1. CHAR_SetLevel awards the level delta in SP.
    ally.skillPoints = ab.level - 1;
    for (const auto& sk : ab.skills) ally.skillLevels[sk.first] = sk.second;
    equipment = ab.equipSlots;
    items = {};
    for (size_t i = 0; i < ab.equipSlots.size(); ++i) {
        if (!ab.equipSlots[i]) continue;
        auto& item = items[i];
        item.itemId = ab.equipSlots[i];
        item.count = 1;
    }
    return true;
}

EventCallbacks GameApp::makeEventCallbacks() {
    EventCallbacks cb;
    cb.onLoadMap = [this](int mapId) {
        cameraOverrideActive_ = false;
        panRemaining_ = 0.0f;
        placingParty_ = false;
        walkingActorType_ = 255;
        dialogActorType_ = 255;
        cutsceneWaitTimer_ = 0.0f;
        for (int i = 0; i < 3; ++i) {
            party_[i].hasCutsceneMove = false;
            party_[i].isMoving = false;
        }
        if (map_.loadMap(resDir_, mapId, db_, audio_)) {
            placingParty_ = true;
            if (mapId >= 0 && mapId < 256) worldMapVisited_[static_cast<size_t>(mapId)] = 1;
            portalCooldownSec_ = 1.5f;
            pendingSpriteClear_ = true;
            groundLoot_.clearMapDrops();
            npcs_.clear();
            monsters_.clear();
            clearCombatPools();
            dismissSummon();
            eventCombatActive_ = false;
            populateMapEntities(mapId);
            map_.snapCamera(party_[activePartyIdx_].pos, vp_);
        }
    };
    cb.onPlayBgm = [this](uint8_t bgmId) {
        if (audio_ && bgmId != 255) {
            std::string bgm = db_.bgmFilename(bgmId);
            if (!bgm.empty()) audio_->playBgm(bgm, true);
        }
    };
    cb.onStopBgm = [this]() {
        if (audio_) audio_->stopBgm();
    };
    cb.onPlaySfx = [this](uint16_t sfxId) {
        if (audio_ && sfxVolume_ > 0) {
            std::string sfx = db_.sfxFilename(static_cast<int16_t>(sfxId));
            if (!sfx.empty()) audio_->playSfx(sfx);
        }
    };
    cb.onMoveHero = [this](int tileX, int tileY) {
        if (tileX >= map_.data().width || tileY >= map_.data().height) return;
        Entity& hero = party_[activePartyIdx_];
        hero.pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        hero.prevPos = hero.pos;
        hero.hasCutsceneMove = hero.isMoving = false;
        map_.snapCamera(hero.pos, vp_);
    };
    cb.onPanCamera = [this](int xOrType, int y, bool actor, uint16_t id) {
        Vec2 target{};
        if (actor) {
            if (!findSpeakerWorldPos(static_cast<uint8_t>(xOrType), id, target)) return false;
        } else {
            if (xOrType >= map_.data().width || y >= map_.data().height) return false;
            target = {xOrType * 16.0f + 8.0f, y * 16.0f + 8.0f};
        }
        const auto view = map_.computeWorldView(vp_);
        panOrigin_ = {view.camX + view.viewW * 0.5f, view.camY + view.viewH * 0.5f};
        cameraOverrideActive_ = true;
        cameraOverridePos_ = target;
        dialogActorType_ = 255;
        const float distance = std::hypot(target.x - panOrigin_.x, target.y - panOrigin_.y);
        if (distance < 1.0f) return false;
        panRemaining_ = panDuration_ = std::clamp(distance / 200.0f, 0.18f, 1.2f);
        return true;
    };
    cb.onSetCameraTile = [this](int tileX, int tileY) {
        if (tileX >= map_.data().width || tileY >= map_.data().height) return;
        cameraOverrideActive_ = true;
        cameraOverridePos_ = {tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f};
        map_.snapCamera(cameraOverridePos_, vp_);
    };
    cb.onFocusActor = [this](uint8_t actorType, uint16_t actorId) {
        if (actorType == 0) cameraOverrideActive_ = false;
        else cameraOverrideActive_ = findSpeakerWorldPos(actorType, actorId, cameraOverridePos_);
    };
    cb.onCameraShake = [this](int) {
        map_.triggerShake(0.35f, 3.0f);
    };
    cb.onSpawnActor = [this](uint8_t actorType, uint16_t actorId, int tileX, int tileY, bool hostile, bool forceNew) {
        Vec2 pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        if (actorType == 0) {
            if (tileX >= map_.data().width || tileY >= map_.data().height) return;
            Entity& hero = party_[activePartyIdx_];
            hero.pos = hero.prevPos = hero.cutsceneTarget = pos;
            hero.hasCutsceneMove = hero.isMoving = false;
            if (placingParty_) {
                for (int i = 0; i < 3; ++i) {
                    if (!partyPresent_[i] || i == activePartyIdx_) continue;
                    auto& ally = party_[i];
                    ally.pos = ally.prevPos = ally.cutsceneTarget = pos;
                    ally.hasCutsceneMove = ally.isMoving = false;
                }
                placingParty_ = false;
            }
            if (!cameraOverrideActive_) map_.snapCamera(hero.pos, vp_);
            return;
        }
        if (actorType == 2 && actorId == 283 && prologueBlockActive_) {
            Entity& hero = party_[0];
            hero.pos = hero.prevPos = hero.cutsceneTarget = pos;
            hero.hasCutsceneMove = hero.isMoving = false;
            return;
        }
        if (hostile || actorType == 1) {
            if (!forceNew) {
                for (auto& existing : monsters_) {
                    if (existing.refId == actorId) {
                        existing.pos = pos;
                        existing.prevPos = pos;
                        existing.alive = true;
                        existing.eventCombatant = true;
                        existing.aggroed = hostile || !isUnprovokedPassive(existing);
                        eventCombatActive_ = true;
                        return;
                    }
                }
            }
            MonsterDataInfo ms = db_.monsterStats(actorId);
            Entity e;
            e.id = nextEntityId_++;
            e.isBoss = (ms.grade >= 2 || ms.displayType == 5 || BossAi::isNamedBoss(actorId));
            e.kind = e.isBoss ? EntityKind::Boss : EntityKind::Monster;
            e.faction = (actorId >= 238u && actorId <= 241u) ? 0u : 1u;
            e.moveSpeedPx = std::max(16.0f, static_cast<float>(ms.moveSpeed) * 11.0f);
            e.atkDelaySec = std::max(0.65f, static_cast<float>(ms.attackDelay) / 12.0f);
            configureMonsterAwareness(e, ms, hostile || (ms.monFlags & 1u) == 0);
            e.refId = actorId;
            e.name = ms.name;
            e.level = ms.level;
            e.exp = static_cast<uint32_t>(ms.exp);
            e.stats.maxHp = ms.maxHp;
            e.hp = e.stats.maxHp;
            e.stats.physDmg = ms.physDmg;
            e.stats.physDef = ms.physDef;
            e.pos = pos;
            e.prevPos = pos;
            e.spawnPos = pos;
            e.eventCombatant = true;
            rebuildCharAttrs(e, nullptr, nullptr, db_);
            monsters_.push_back(std::move(e));
            eventCombatActive_ = true;
        } else {
            // Phase 13A #14: If actorId is an active party member (e.g. Ameli), move her directly instead of spawning a duplicate NPC
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) {
                    party_[i].pos = pos;
                    party_[i].prevPos = pos;
                    party_[i].hasCutsceneMove = false;
                    return;
                }
            }
            if (!forceNew) {
                for (auto& existing : npcs_) {
                    if (existing.refId == actorId) {
                        existing.pos = pos;
                        existing.prevPos = pos;
                        return;
                    }
                }
            }
            Entity e;
            e.id = nextEntityId_++;
            e.kind = EntityKind::Npc;
            e.faction = 2u;
            e.refId = actorId;
            e.name = db_.npcName(actorId);
            if (e.name.empty()) e.name = "Villager";
            e.pos = pos;
            e.prevPos = pos;
            npcs_.push_back(std::move(e));
        }
    };
    cb.hasActiveActorMove = [this]() {
        for (int i = 0; i < 3; ++i)
            if (partyPresent_[i] && party_[i].hasCutsceneMove) return true;
        for (const auto& n : npcs_) if (n.hasCutsceneMove) return true;
        for (const auto& m : monsters_) if (m.alive && m.hasCutsceneMove) return true;
        return false;
    };
    cb.onMoveActor = [this](uint8_t actorType, uint16_t actorId, int tileX, int tileY) {
        if (tileX >= map_.data().width || tileY >= map_.data().height) return;
        Vec2 dest = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        walkingActorType_ = actorType;
        walkingActorId_ = actorId;
        auto beginWalkToward = [](Entity& e, const Vec2& d) {
            float dx = d.x - e.pos.x;
            float dy = d.y - e.pos.y;
            if (std::abs(dx) > 0.1f || std::abs(dy) > 0.1f) {
                if (std::abs(dx) > std::abs(dy)) e.facing = (dx < 0.0f) ? 1 : 3;
                else e.facing = (dy < 0.0f) ? 2 : 0;
            }
            if (dx * dx + dy * dy <= 2.25f) {
                e.prevPos = d;
                e.pos = d;
                e.hasCutsceneMove = false;
                e.isMoving = false;
                return;
            }
            e.hasCutsceneMove = true;
            e.cutsceneTarget = d;
            e.isMoving = true;
            e.animTimer = 0.0f;
        };
        if (actorType == 0 || (actorType == 2 && actorId == 283 && prologueBlockActive_)) {
            beginWalkToward(party_[activePartyIdx_], dest);
            return;
        }
        if (actorType == 1) {
            for (auto& m : monsters_) if (m.alive && m.refId == actorId) {
                m.sceneParticipant=true;
                beginWalkToward(m,dest);
                return;
            }
        } else if (actorType == 2) {
            for (auto& n : npcs_) if (n.refId == actorId) { beginWalkToward(n, dest); return; }
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) { beginWalkToward(party_[i], dest); return; }
            }
        }
        if (actorType == 1) {
            MonsterDataInfo ms = db_.monsterStats(actorId);
            Entity e;
            e.id = nextEntityId_++;
            e.isBoss = (ms.grade >= 2 || ms.displayType == 5 || BossAi::isNamedBoss(actorId));
            e.kind = e.isBoss ? EntityKind::Boss : EntityKind::Monster;
            e.faction = (actorId >= 238u && actorId <= 241u) ? 0u : 1u;
            e.moveSpeedPx = std::max(16.0f, static_cast<float>(ms.moveSpeed) * 11.0f);
            e.atkDelaySec = std::max(0.65f, static_cast<float>(ms.attackDelay) / 12.0f);
            configureMonsterAwareness(e, ms, (ms.monFlags & 1u) == 0);
            e.refId = actorId;
            e.name = ms.name;
            e.level = ms.level;
            e.exp = static_cast<uint32_t>(ms.exp);
            e.stats.maxHp = ms.maxHp;
            e.hp = e.stats.maxHp;
            e.stats.physDmg = ms.physDmg;
            e.stats.physDef = ms.physDef;
            e.pos = dest;
            e.prevPos = dest;
            e.spawnPos = dest;
            e.eventCombatant = true;
            rebuildCharAttrs(e, nullptr, nullptr, db_);
            monsters_.push_back(std::move(e));
            eventCombatActive_ = true;
        } else {
            Entity e;
            e.id = nextEntityId_++;
            e.kind = EntityKind::Npc;
            e.faction = 2u;
            e.refId = actorId;
            e.name = db_.npcName(actorId);
            if (e.name.empty()) e.name = "Villager";
            e.pos = dest;
            e.prevPos = dest;
            npcs_.push_back(std::move(e));
        }
    };
    cb.onFaceActor = [this](uint8_t actorType, uint16_t actorId, int dir) {
        int d = std::clamp(dir, 0, 3);
        if (actorType == 0 || (actorType == 2 && actorId == 283 && prologueBlockActive_)) {
            party_[activePartyIdx_].facing = d;
            return;
        }
        if (actorType == 1) for (auto& m : monsters_) if (m.refId == actorId) { m.facing = d; return; }
        if (actorType == 2) {
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) { party_[i].facing = d; return; }
            }
            for (auto& n : npcs_) if (n.refId == actorId) { n.facing = d; return; }
        }
    };
    cb.onActorAction = [this](uint8_t actorType, uint16_t actorId, uint8_t actionKind) {
        auto applyPose = [](Entity& e, uint8_t ak) {
            e.actorActionOverride = ak;
            e.animTimer = 0.0f;
            // Phase 13A #2: Dead (4) and Knee (5) poses persist until explicitly cleared by op=23 act=0 or movement
            if (ak == 4u || ak == 5u) {
                e.persistentActionPose = static_cast<int8_t>(ak);
                e.actorActionTimer = 0.0f;
            } else {
                if (ak == 0u) e.persistentActionPose = -1;
                e.actorActionTimer = 0.85f;
            }
        };
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) {
            Entity& hero = party_[0];
            applyPose(hero, actionKind);
            if (actionKind != 4u && actionKind != 5u) {
                AnimTypeInfo ai{};
                uint8_t act = actionKind;
                resolvePartyAnimParams(0, actionKind, ai, act);
                const int dir = hero.facing == 3 ? 1 : (hero.facing & 3);
                const RawSpritePack* ap = sprites_.packById(ai.packId);
                hero.actorActionTimer = (ai.valid && ap && act == actionKind)
                    ? ap->animationFrameCount(static_cast<uint16_t>(ai.animBaseChunk + dir), true) / 14.0f
                    : 0.85f;
            }
            return;
        }
        if (actorType == 1) {
            for (auto& m : monsters_) if (m.alive && m.refId == actorId) {
                m.sceneParticipant=true;
                applyPose(m,actionKind);
                return;
            }
            return;
        }
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) { applyPose(party_[i], actionKind); return; }
        }
        for (auto& n : npcs_) if (n.refId == actorId) { applyPose(n, actionKind); return; }
    };
    cb.onMapEffect = [this](int effectType) {
        mapEffectMode_ = effectType;
    };
    cb.onHideMapActor = [this](uint8_t actorType, uint16_t actorId, int mapId) {
        uint64_t hk = (static_cast<uint64_t>(mapId & 0xffff) << 32) |
                      (static_cast<uint64_t>(actorType) << 16) |
                      static_cast<uint64_t>(actorId);
        hiddenMapActors_.insert(hk);
        if (mapId != map_.mapId()) return;
        if (actorType == 1) {
            monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                           [actorId](const Entity& m) { return m.refId == actorId; }), monsters_.end());
        } else {
            npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(),
                                       [actorId](const Entity& n) { return n.refId == actorId; }), npcs_.end());
        }
    };
    cb.onShowMapActor = [this, spawn = cb.onSpawnActor](uint8_t actorType, uint16_t actorId, int mapId) {
        const uint64_t key = (static_cast<uint64_t>(mapId & 0xffff) << 32) |
                             (static_cast<uint64_t>(actorType) << 16) | actorId;
        if (!hiddenMapActors_.erase(key) || mapId != map_.mapId()) return;
        for (const auto& rec : persistentNpcs_) {
            if (rec.mapId != mapId || rec.actorType != actorType || rec.actorId != actorId) continue;
            spawn(actorType, actorId, rec.tileX, rec.tileY, actorType == 1, false);
            return;
        }
        if (actorType == 1) {
            for (const auto& sp : map_.data().mapMonsterSpawns) {
                if (sp.monsterId != actorId) continue;
                spawn(actorType, actorId, sp.x, sp.y, true, false);
                return;
            }
        } else if (actorType == 2) {
            for (const auto& sp : map_.data().mapNpcs) {
                if (sp.npcId != actorId) continue;
                spawn(actorType, actorId, sp.x, sp.y, false, false);
            }
        }
    };
    cb.onDespawnActor = [this](uint8_t actorType, uint16_t actorId) {
        if (actorType == 1) {
            monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                           [actorId](const Entity& m) { return m.refId == actorId; }), monsters_.end());
        } else {
            npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(),
                                       [actorId](const Entity& n) { return n.refId == actorId; }), npcs_.end());
        }
    };
    cb.onRegisterMapNpc = [this](uint8_t actorType, uint16_t actorId, int mapId, int tileX, int tileY, int8_t actionPose) {
        auto rec = std::find_if(persistentNpcs_.begin(), persistentNpcs_.end(),
            [actorType, actorId](const PersistentNpcRecord& r) {
                return r.actorType == actorType && r.actorId == actorId;
            });
        const bool leaving = rec != persistentNpcs_.end() && rec->mapId == map_.mapId() && mapId != map_.mapId();
        const PersistentNpcRecord updated{actorType, actorId, static_cast<int16_t>(mapId),
            static_cast<uint8_t>(std::clamp(tileX, 0, 255)), static_cast<uint8_t>(std::clamp(tileY, 0, 255)), actionPose};
        if (rec == persistentNpcs_.end()) persistentNpcs_.push_back(updated);
        else *rec = updated;
        if (actorType == 1) {
            auto matches = [actorId](const Entity& m) { return m.refId == actorId; };
            if (leaving) monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(), matches), monsters_.end());
            if (mapId != map_.mapId()) return;
            auto mon = std::find_if(monsters_.begin(), monsters_.end(), matches);
            if (mon == monsters_.end()) {
                spawnPersistentMonster(actorId, updated.tileX, updated.tileY, 0x10000000u + actorId, actionPose);
            } else {
                mon->prevPos = mon->pos = {updated.tileX * 16.0f + 8.0f, updated.tileY * 16.0f + 8.0f};
                if (actionPose == 4 || actionPose == 5) {
                    mon->persistentActionPose = actionPose;
                    mon->actorActionOverride = static_cast<uint8_t>(actionPose);
                }
            }
            return;
        }
        if (actorType != 2) return;

        // A story event can relocate a registered barrier or quest NPC without reloading the map.
        auto matches = [actorId](const Entity& n) { return n.refId == actorId; };
        if (leaving) npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(), matches), npcs_.end());
        if (mapId != map_.mapId()) return;
        auto npc = std::find_if(npcs_.begin(), npcs_.end(), matches);
        if (npc == npcs_.end()) {
            npcs_.emplace_back();
            npc = npcs_.end() - 1;
            npc->id = 1000u + actorId;
            npc->kind = EntityKind::Npc;
            npc->faction = 2u;
            npc->refId = actorId;
            npc->name = db_.npcName(actorId);
        }
        npc->prevPos = npc->pos = {updated.tileX * 16.0f + 8.0f, updated.tileY * 16.0f + 8.0f};
        if (actionPose == 4 || actionPose == 5) {
            npc->persistentActionPose = actionPose;
            npc->actorActionOverride = static_cast<uint8_t>(actionPose);
        }
    };
    cb.onUnregisterMapNpc = [this](uint8_t actorType, uint16_t actorId) {
        persistentNpcs_.erase(std::remove_if(persistentNpcs_.begin(), persistentNpcs_.end(),
                                             [actorType, actorId](const PersistentNpcRecord& r) {
                                                 return r.actorType == actorType && r.actorId == actorId;
                                             }), persistentNpcs_.end());
        if (actorType == 1) {
            monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                           [actorId](const Entity& m) { return m.refId == actorId; }), monsters_.end());
        } else if (actorType == 2) {
            npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(),
                                       [actorId](const Entity& n) { return n.refId == actorId; }), npcs_.end());
        }
    };
    cb.onFade = [this](bool fadeOut) {
        fadeTarget_ = fadeOut ? 0.85f : 0.0f;
    };
    cb.onScreenFlash = [this](uint32_t rgb) {
        flashColor_ = {
            static_cast<uint8_t>((rgb >> 16) & 0xffu),
            static_cast<uint8_t>((rgb >> 8) & 0xffu),
            static_cast<uint8_t>(rgb & 0xffu),
            255u
        };
        flashAlpha_ = 0.85f;
    };
    cb.onSpawnMapItem = [this](uint16_t itemId, int tileX, int tileY) {
        if (itemId == 0 || GameDatabase::isBackpackItem(itemId)) return;
        const Vec2 pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        groundLoot_.spawnDrop(itemId, 1, pos, true);
    };
    cb.onSetActorFaction = [this](uint8_t actorType, uint16_t actorId, uint8_t faction) {
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) {
            party_[0].faction = faction;
            return;
        }
        if (actorType == 1) {
            for (auto& m : monsters_) {
                if (m.refId != actorId) continue;
                if (m.eventCombatant) m.sceneParticipant=true;
                m.faction = faction;
                if (faction != 1u) {
                    m.aggroed = false;
                    m.clearHate();
                    m.eventCombatant = false;
                }
            }
            return;
        }
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) { party_[i].faction = faction; return; }
        }
        for (auto& n : npcs_) if (n.refId == actorId) n.faction = faction;
    };
    cb.onSetActorNameHidden = [this](uint8_t actorType, uint16_t actorId, bool hide) {
        const uint32_t key = (static_cast<uint32_t>(actorType) << 16) | actorId;
        if (hide) hiddenActorNames_.insert(key);
        else hiddenActorNames_.erase(key);
    };
    cb.isActorNameHidden = [this](uint8_t actorType, uint16_t actorId) {
        const uint32_t key = (static_cast<uint32_t>(actorType) << 16) | actorId;
        return hiddenActorNames_.count(key) > 0;
    };
    cb.onRemoveEffect = [this](uint8_t actorType, uint16_t actorId) {
        int ownerSlot = -1;
        uint32_t ownerMonId = 0;
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) {
            ownerSlot = 0;
        } else if (actorType == 1) {
            for (const auto& m : monsters_) if (m.refId == actorId) { ownerMonId = m.id; break; }
        } else {
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) { ownerSlot = i; break; }
            }
        }
        for (auto& ef : effectPool_) {
            if (!ef.active) continue;
            if ((ownerSlot >= 0 && ef.ownerSlot == ownerSlot) || (ownerMonId != 0 && ef.ownerMonsterId == ownerMonId)) {
                ef.active = false;
            }
        }
    };
    cb.onSpawnRandomBoss = [this](int tileX, int tileY) {
        // UNVERIFIED: clear-tier global at 0x84eb4 (0 = normal, 2 = cleared).
        const auto cands = db_.randomBossCandidates(gameCleared_ ? 2 : 0);
        if (cands.empty()) return;
        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
        const uint16_t monId = cands[rngSeed_ % cands.size()];
        spawnPersistentMonster(monId, tileX, tileY, nextEntityId_++, -1);
        if (!monsters_.empty()) {
            monsters_.back().eventCombatant = true;
            monsters_.back().aggroed = true;
            eventCombatActive_ = true;
        }
    };
    cb.onGameClear = [this]() {
        // UNVERIFIED: POPUPMSG_CreateYesNO clear-data dialog @0x88d52.
        gameCleared_ = true;
        if (phoneUi_) queueCheckpoint();
        else autoSave(true);
        eventTipToast_ = "Story Cleared!";
        eventTipTimer_ = 4.0f;
    };
    cb.getMainPlayerRefId = [this]() { return party_[0].refId; };
    cb.onActivateMonster = [this](uint16_t monId) {
        for (auto& m : monsters_) {
            if (m.refId == monId) {
                m.eventCombatant = true;
                m.alive = true;
                m.aggroed = true;
            }
        }
        eventCombatActive_ = true;
    };
    cb.onQuestOp = [this](uint16_t questId, bool complete) {
        if (complete) quests_.setQuestState(questId, 2);
        else if (!beginQuest(questId, true)) return;
        if (!complete) {
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
        }
    };
    cb.onSetQuestState = [this](uint16_t questId, uint8_t newState) {
        if (newState == 3 && quests_.isActive(questId)) {
            // 1:1 QUESTSYSTEM_ChangeQuestState @0x9bc1e: grant rewards on event turn-in.
            quests_.setQuestState(questId, 2);
            QuestRewardInfo rw;
            if (quests_.turnInQuest(questId, db_, rw, party_[0].classId)) {
                applyQuestTurnInRewards(questId, db_.questMeta(questId), rw);
            }
        } else if (newState != 1) {
            quests_.setQuestState(questId, newState);
        } else if (!beginQuest(questId, true)) {
            return;
        }
        completedQuestHash_ = 0;
        cachedNpcBadgeStateHash_ = 0;
        if (newState == 1) {
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
        }
    };
    cb.onQuestEvent = [this](uint16_t paramA, uint32_t) {
        quests_.onTalkNpc(paramA, db_);
    };
    cb.onGiveItem = [this](uint16_t itemId, int count) {
        if (itemId == 0) return;
        if (GameDatabase::isBackpackItem(itemId)) return;
        const int qty = std::max(1, count);
        if (!inventory_.addItem(itemId, qty, &db_)) {
            // Script gifts can be one-shot. They must survive the next map unload.
            pendingQuestItems_.insert(pendingQuestItems_.end(), qty, itemId);
            eventTipToast_ = "Bag full - gift held until space opens";
            noticeElapsed_ = 0.0f;
            eventTipTimer_ = 2.0f;
            return;
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
    };
    cb.onRemoveItemOrGold = [this](uint16_t itemId, int amount) {
        if (itemId == 0) {
            inventory_.gold = std::max(0, inventory_.gold - std::max(0, amount));
        } else {
            inventory_.removeItem(itemId, std::max(1, amount));
            quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        }
    };
    cb.onPartyInclude = [this](uint8_t, uint16_t actorId) {
        // 1:1 PARTY_IncludeEvent @0x98f88 + CHAR_IsSpecialNPC @0x7b62c
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) {
                dedupePartyNpcs();
                return;
            }
        }
        int freeSlot = -1;
        for (int i = 1; i < 3; ++i) {
            if (!partyPresent_[i]) { freeSlot = i; break; }
        }
        auto& rslots = mercenaries_.reserveSlotsMutable();
        int resIdx = -1;
        for (int r = 0; r < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++r) {
            if (rslots[static_cast<size_t>(r)].occupied && rslots[static_cast<size_t>(r)].entity.refId == actorId) {
                resIdx = r;
                break;
            }
        }
        if (resIdx >= 0) {
            if (freeSlot >= 1) {
                auto& rs = rslots[static_cast<size_t>(resIdx)];
                party_[freeSlot] = rs.entity;
                party_[freeSlot].kind = EntityKind::Ally;
                party_[freeSlot].id = static_cast<uint32_t>(10 + freeSlot);
                party_[freeSlot].faction = 0;
                party_[freeSlot].prevPos = party_[freeSlot].pos = party_[activePartyIdx_].pos;
                inventory_.equipped[freeSlot] = rs.equipped;
                inventory_.equippedItems[freeSlot] = rs.equippedItems;
                for (size_t s = 0; s < Inventory::kEquipSlots; ++s) {
                    if (rs.equipped[s] > 0) inventory_.equippedItems[freeSlot][s].itemId = rs.equipped[s];
                }
                rs = {};
                partyPresent_[freeSlot] = true;
                recomputePartyStats();
                dedupePartyNpcs();
            } else if (db_.isSpecialNpc(actorId)) {
                int evictSlot = -1;
                for (int i = 1; i < 3; ++i) {
                    if (!db_.isSpecialNpc(party_[i].refId)) { evictSlot = i; break; }
                }
                if (evictSlot >= 1) {
                    if (activePartyIdx_ == evictSlot) activatePartyBar(0);
                    mercenaries_.swapWithParty(resIdx, evictSlot, party_, partyPresent_, inventory_, db_);
                    party_[evictSlot].faction = 0;
                    recomputePartyStats();
                    dedupePartyNpcs();
                }
            }
            return;
        }

        auto buildMember = [&](int targetSlot, Entity& outAlly,
                               std::array<uint16_t, Inventory::kEquipSlots>& outEq,
                               std::array<ItemStack, Inventory::kEquipSlots>& outEqItems,
                               bool& outReturning) {
            auto saved = std::find_if(absentStoryMembers_.begin(), absentStoryMembers_.end(),
                [actorId](const StoryMemberSnapshot& s) { return s.character.refId == actorId; });
            outReturning = saved != absentStoryMembers_.end();
            if (outReturning) {
                outAlly = saved->character;
                outEq = saved->equipment;
                outEqItems = saved->equipmentItems;
                absentStoryMembers_.erase(saved);
            } else {
                const int initSlot = std::clamp(targetSlot, 1, 2);
                // Build directly into the destination. It may be the live party slot itself.
                if (!initStoryMember(initSlot,actorId,outAlly,outEq,outEqItems)) {
                    outAlly = Entity{};
                    outAlly.refId = actorId;
                    outAlly.classId = initSlot;
                    outAlly.name = db_.npcName(actorId);
                    if (outAlly.name.empty()) outAlly.name = "Companion";
                    outAlly.portraitIdx = db_.portraitIconForChar(2, actorId, outAlly.classId);
                    outAlly.level = party_[0].level;
                    outEq = {};
                    outEqItems = {};
                }
            }
            outAlly.kind = EntityKind::Ally;
            outAlly.faction = 0;
            outAlly.id = static_cast<uint32_t>(10 + std::clamp(targetSlot, 1, 2));
            outAlly.prevPos = outAlly.pos = party_[activePartyIdx_].pos;
            outAlly.hasCutsceneMove = outAlly.isMoving = false;
            outAlly.alive = !outReturning || outAlly.hp > 0;
            outAlly.state = outAlly.alive ? CharState::Idle : CharState::Dead;
        };

        if (freeSlot >= 1) {
            bool returning = false;
            buildMember(freeSlot, party_[freeSlot], inventory_.equipped[freeSlot], inventory_.equippedItems[freeSlot], returning);
            partyPresent_[freeSlot] = true;
            recomputePartyStats();
            if (!returning) {
                party_[freeSlot].hp = party_[freeSlot].stats.maxHp;
                party_[freeSlot].mp = party_[freeSlot].stats.maxMp;
            }
            dedupePartyNpcs();
            return;
        }
        if (db_.isSpecialNpc(actorId)) {
            int evictSlot = 2;
            for (int i = 1; i < 3; ++i) {
                if (!db_.isSpecialNpc(party_[i].refId)) { evictSlot = i; break; }
            }
            if (activePartyIdx_ == evictSlot) activatePartyBar(0);
            bool stashed = false;
            for (auto& rs : rslots) {
                if (rs.occupied) continue;
                rs.occupied = true;
                rs.blessed = false;
                rs.entity = party_[evictSlot];
                rs.equipped = inventory_.equipped[evictSlot];
                rs.equippedItems = inventory_.equippedItems[evictSlot];
                stashed = true;
                break;
            }
            if (!stashed) {
                absentStoryMembers_.push_back({party_[evictSlot], inventory_.equipped[evictSlot], inventory_.equippedItems[evictSlot]});
            }
            bool returning = false;
            buildMember(evictSlot, party_[evictSlot], inventory_.equipped[evictSlot], inventory_.equippedItems[evictSlot], returning);
            partyPresent_[evictSlot] = true;
            recomputePartyStats();
            if (!returning) {
                party_[evictSlot].hp = party_[evictSlot].stats.maxHp;
                party_[evictSlot].mp = party_[evictSlot].stats.maxMp;
            }
            dedupePartyNpcs();
            return;
        }
        // Party 3/3 and incoming actor is non-special: stash into Wait Room (or absentStoryMembers_ if full).
        Entity ally{};
        std::array<uint16_t, Inventory::kEquipSlots> eq{};
        std::array<ItemStack, Inventory::kEquipSlots> eqIt{};
        bool returning = false;
        buildMember(2, ally, eq, eqIt, returning);
        for (auto& rs : rslots) {
            if (rs.occupied) continue;
            rs.occupied = true;
            rs.blessed = false;
            rs.entity = ally;
            rs.equipped = eq;
            rs.equippedItems = eqIt;
            eventTipToast_ = ally.name + " joined Reserve";
            eventTipTimer_ = 2.0f;
            return;
        }
        absentStoryMembers_.push_back({ally, eq, eqIt});
    };
    cb.onPartyExclude = [this](uint8_t, uint16_t actorId) {
        // 1:1 PARTY_ExcludeEvent @0x98f10: exclude from active party AND Wait Room.
        for (int i = 1; i < 3; ++i) {
            if (!partyPresent_[i] || party_[i].refId != actorId) continue;
            if (activePartyIdx_ == i) activatePartyBar(0);
            absentStoryMembers_.push_back({party_[i], inventory_.equipped[i], inventory_.equippedItems[i]});
            partyPresent_[i] = false;
            party_[i] = Entity{};
            inventory_.equipped[i] = {};
            inventory_.equippedItems[i] = {};
            if (menuCharIdx_ == i) menuCharIdx_ = activePartyIdx_;
            return;
        }
        for (auto& rs : mercenaries_.reserveSlotsMutable()) {
            if (!rs.occupied || rs.entity.refId != actorId) continue;
            std::array<ItemStack, Inventory::kEquipSlots> eqIt = rs.equippedItems;
            for (size_t s = 0; s < Inventory::kEquipSlots; ++s) {
                if (rs.equipped[s] > 0 && eqIt[s].itemId != rs.equipped[s]) {
                    eqIt[s] = {};
                    eqIt[s].itemId = rs.equipped[s];
                    eqIt[s].count = 1;
                }
            }
            absentStoryMembers_.push_back({rs.entity, rs.equipped, eqIt});
            rs = {};
            return;
        }
    };
    cb.onPrologueBlock = [this](bool enable) {
        if (enable) enterEventPartyBlock();
        else exitEventPartyBlock();
    };
    cb.onSwapMainPlayer = [this](uint8_t actorType, uint16_t actorId) {
        swapMainPlayer(actorType, actorId);
    };
    cb.onActorHate = [this](uint8_t actorType, uint16_t actorId, int tileX, int tileY) {
        // 1:1 EVTSYSTEM_Process op=25 @0x88760: target monster at (tileX, tileY).
        const float tx = tileX * 16.0f + 8.0f;
        const float ty = tileY * 16.0f + 8.0f;
        Entity* best = nullptr;
        float bestD2 = 24.0f * 24.0f;
        for (auto& m : monsters_) {
            if (!m.alive || m.hp <= 0) continue;
            const float dx = m.pos.x - tx;
            const float dy = m.pos.y - ty;
            const float d2 = dx * dx + dy * dy;
            if (d2 <= bestD2) { bestD2 = d2; best = &m; }
        }
        if (!best && actorType == 1) {
            for (auto& m : monsters_) {
                if (m.alive && m.hp > 0 && m.refId == actorId) { best = &m; break; }
            }
        }
        if (best) {
            best->eventCombatant = true;
            best->aggroed = true;
            addHateToMonster(*best, party_[0], 100);
            eventCombatActive_ = true;
            resetOutOfCombatTimer();
        }
    };
    cb.onActorHeal = [this](uint8_t actorType, uint16_t actorId, int deltaHp) {
        // 1:1 EVTSYSTEM_Process op=56 @0x889e6: CHAR_AddLife(target, deltaHp).
        if (actorType == 1) {
            for (auto& m : monsters_) {
                if (!m.alive || m.refId != actorId) continue;
                const int prevHp = m.hp;
                m.hp = std::clamp(m.hp + deltaHp, 0, m.stats.maxHp);
                if (deltaHp < 0) {
                    spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, -deltaHp, false, false, 0.85f, false);
                    if (checkMonsterLowHpTrigger(m, prevHp)) return;
                }
                if (m.hp == 0) handleMonsterKilled(party_[0], m);
                return;
            }
            return;
        }
        Entity* tgt = nullptr;
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) {
            tgt = &party_[0];
        } else {
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) { tgt = &party_[i]; break; }
            }
        }
        if (!tgt || !tgt->alive || tgt->hp <= 0) return;
        if (deltaHp < 0) {
            applyDamageToPartyMember(*tgt, *tgt, -deltaHp, CombatOutcome::Normal);
        } else {
            tgt->hp = std::clamp(tgt->hp + deltaHp, 1, tgt->stats.maxHp);
        }
    };
    cb.onActorEquip = [this](uint8_t actorType, uint16_t actorId, uint16_t itemId, bool equip) {
        // 1:1 EVTSYSTEM_Process op=57/58 @0x889fe/@0x88aa0 with 668 -> 940/939 class substitution.
        int slot = -1;
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) {
            slot = 0;
        } else {
            for (int i = 1; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].refId == actorId) { slot = i; break; }
            }
        }
        if (slot < 0) return;
        uint16_t effId = itemId;
        if (itemId == 668u) {
            if (party_[slot].classId == 3) effId = 940u;
            else if (party_[slot].classId == 4 || party_[slot].classId == 5) effId = 939u;
        }
        const int eqSlot = db_.itemEquipSlot(effId);
        if (eqSlot < 0 || eqSlot >= Inventory::kEquipSlots) return;
        if (equip) {
            const uint16_t oldId = inventory_.equipped[slot][eqSlot];
            if (oldId != 0 && !inventory_.unequipSlot(slot, eqSlot)) {
                if (inventory_.storage.size()>=Inventory::kMaxStorageSlots) {
                    eventTipToast_="Bag and storage full. Kept worn gear.";
                    eventTipTimer_=3;
                    return;
                }
                auto worn=inventory_.equippedItems[slot][eqSlot];
                worn.itemId=oldId;
                worn.count=1;
                inventory_.storage.push_back(worn);
                eventTipToast_="Previous gear moved to storage";
                eventTipTimer_=3;
                inventory_.equipped[slot][eqSlot] = 0;
                inventory_.equippedItems[slot][eqSlot] = {};
            }
            inventory_.equipped[slot][eqSlot] = effId;
            ItemStack st{};
            st.itemId = effId;
            st.count = 1;
            inventory_.equippedItems[slot][eqSlot] = st;
        } else if (inventory_.equipped[slot][eqSlot] == effId || inventory_.equipped[slot][eqSlot] == itemId) {
            inventory_.equipped[slot][eqSlot] = 0;
            inventory_.equippedItems[slot][eqSlot] = {};
        }
        recomputePartyStats();
    };
    cb.onPartyBuff = [this](uint16_t buffId, uint8_t level) {
        uint8_t slv = std::max<uint8_t>(1u, level);
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i] || !party_[i].alive) continue;
            applyBuffToEntity(party_[i], buffId, slv);
        }
        recomputePartyStats();
    };
    cb.onActorSetLevel = [this](uint8_t actorType, uint16_t actorId, int level) {
        // 1:1 EVTSYSTEM_Process op=67 @0x88b80: skip hero; set target level to max(1, heroLv - 2).
        if (actorType == 0 || (actorType == 2 && actorId != 0 && party_[0].refId == actorId)) return;
        const int targetLv = std::clamp((level > 0) ? level : std::max(1, party_[0].level - 2),
                                        1, db_.maxCharacterLevel());
        for (int i = 1; i < 3; ++i) {
            if (!partyPresent_[i] || party_[i].refId != actorId) continue;
            party_[i].level = targetLv;
            party_[i].exp = 0;
            recomputePartyStats();
            party_[i].hp = party_[i].stats.maxHp;
            party_[i].mp = party_[i].stats.maxMp;
            return;
        }
        for (auto& snap : absentStoryMembers_) {
            if (snap.character.refId != actorId) continue;
            snap.character.level = targetLv;
            snap.character.exp = 0;
            return;
        }
        for (auto& rs : mercenaries_.reserveSlotsMutable()) {
            if (!rs.occupied || rs.entity.refId != actorId) continue;
            rs.entity.level = targetLv;
            rs.entity.exp = 0;
            return;
        }
    };
    cb.onShowTip = [this](const std::string& tipText) {
        eventTipToast_ = tipText;
        eventTipTimer_ = std::max(3.5f, static_cast<float>(tipText.size()) / 18.0f);
    };
    cb.onAddEffect = [this](uint8_t actorType, uint16_t actorId, uint16_t effectId) {
        Vec2 pos = party_[activePartyIdx_].pos;
        if (actorType == 0 || (actorType == 2 && actorId == 283 && prologueBlockActive_)) {
            pos = party_[0].pos;
        } else if (actorType == 1) {
            for (const auto& m : monsters_) if (m.refId == actorId) { pos = m.pos; break; }
        } else {
            bool found = false;
            for (const auto& n : npcs_) if (n.refId == actorId) { pos = n.pos; found = true; break; }
            if (!found) {
                for (int i = 1; i < 3; ++i) {
                    if (partyPresent_[i] && party_[i].refId == actorId) { pos = party_[i].pos; break; }
                }
            }
        }
        spawnEffectById(pos, static_cast<int16_t>(effectId), false);
    };
    cb.onWaitFrames = [this](int frames) {
        cutsceneWaitTimer_ = std::clamp(static_cast<float>(frames) / 20.0f, 0.05f, 2.5f);
    };
    cb.isPrologueActive = [this]() { return prologueBlockActive_; };
    cb.isQuestActive = [this](uint16_t qid) { return quests_.isActive(qid); };
    cb.isQuestCompleted = [this](uint16_t qid) { return quests_.isCompleted(qid); };
    cb.getQuestState = [this](uint16_t qid) { return quests_.questState(qid); };
    cb.isMonsterDefeated = [this](uint16_t monId) { return defeatedEventMonsters_.count(monId) > 0; };
    cb.getItemCount = [this](uint16_t itemId) { return inventory_.itemCount(itemId); };
    cb.getHeroName = [this]() { return party_[0].name; };
    cb.dialogWidth = vp_.logicalW;
    if (languageId_ == 1) {
        cb.storyText = [this](uint16_t id) { return fonts_.text(id); };
    }
    cb.getHeroClassId = [this]() { return party_[0].classId; };
    return cb;
}

void GameApp::startNewGame(int classId) {
    bindCheckpoint(-1);
    revivalQuote_ = -1;
    eventTipToast_.clear();
    eventTipTimer_ = 0.0f;
    classId = std::clamp(classId, 0, 5);
    selectedClassId_ = classId;
    partyPresent_ = {true, false, false};
    absentStoryMembers_.clear();
    pendingQuestItems_.clear();
    activePartyIdx_ = 0;
    if (map_.mapId() != 10) {
        map_.loadMap(resDir_, 10, db_, nullptr);
    }
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();

    ClassStarterInfo ci = db_.classStarterInfo(classId);
    Entity& hero = party_[0];
    hero = Entity{};
    hero.id = 1;
    hero.kind = EntityKind::Hero;
    hero.faction = 0;
    hero.classId = classId;
    hero.portraitIdx = ci.portraitIdx;
    hero.name = "Lucio";
    hero.level = 1;
    hero.baseStats = {ci.str, ci.dex, ci.vit, ci.intel, ci.men, ci.luk};
    hero.pos = map_.collision().findNearestWalkable({256.0f, 752.0f});
    hero.prevPos = hero.pos;

    inventory_ = Inventory{};
    inventory_.bindDatabase(db_);
    shortcutPage_ = 0;
    inventory_.gold = 150;
    // 1:1 with GAME_StartNewGame @0x8a2ce: 5x Healing Potion (S) (itemId=5) on slot 5
    inventory_.addItem(5, 5);
    if (ci.starterWeaponId > 0) {
        inventory_.addItem(ci.starterWeaponId, 1);
        inventory_.equipItem(0, ci.starterWeaponId, db_);
    }
    inventory_.bindShortcut(0, 1, ci.starterActId); // Real class starter skill
    inventory_.bindShortcut(5, 2, 5);               // Healing Potion (S)
    hero.skillLevels.clear();
    if (ci.starterActId > 0) hero.skillLevels[ci.starterActId] = 1;
    hero.statPoints = 0;
    hero.skillPoints = 0;

    recomputePartyStats();
    hero.hp = hero.stats.maxHp;
    hero.mp = hero.stats.maxMp;

    quests_.active.clear();
    quests_.completed.clear();
    events_.reset();
    persistentNpcs_.clear();
    defeatedEventMonsters_.clear();
    hiddenActorNames_.clear();
    npcs_.clear();
    monsters_.clear();
    clearCombatPools();
    groundLoot_.clearAll();
    eventCombatActive_ = false;
    prologueBlockActive_ = false;
    hasSavedMainHero_ = false;
    resetOutOfCombatTimer();
    cameraOverrideActive_ = false;
    mapEffectMode_ = 0;
    hiddenMapActors_.clear();
    pauseCursor_ = 0;
    pauseBagPage_ = 0;
    pauseSkillAction_ = -1;
    pauseSkillPane_ = 0;
    pauseSubCursor_ = 0;
    pauseDetailOpen_ = false;
    portalCooldownSec_ = 1.5f;
    cutsceneWaitTimer_ = 0.0f;
    recipeBookBits_.fill(0);
    worldMapVisited_.fill(0);
    guide_={};
    trackedQuest_=-1;
    worldMapVisited_[10] = 1;
    fadeAlpha_ = 0.0f;
    fadeTarget_ = 0.0f;

    auto cb = makeEventCallbacks();
    // 1:1 with GAME_StartNewGame: directly trigger opening event 0
    if (events_.triggerEventById(0, db_, cb) && events_.active) {
        mode_ = AppMode::Cutscene;
    } else {
        populateMapEntities(map_.mapId());
        mode_ = AppMode::Gameplay;
    }
    restoreMapAudio();
    map_.snapCamera(hero.pos, vp_);
}

bool GameApp::visibleMonster(const Entity& m) const {
    if (!phoneUi_ || mode_!=AppMode::Cutscene) return true;
    if (m.sceneParticipant || m.eventCombatant || m.hasCutsceneMove ||
        m.actorActionTimer>0 || m.persistentActionPose>=0 || (m.isBoss && m.aggroed)) return true;
    if (!events_.dialogText.empty() && events_.activeSpeakerType==1 && m.refId==events_.activeSpeakerId) {
        // Match the same instance selected by findSpeakerWorldPos.
        for (const auto& speaker:monsters_)
            if (speaker.alive && speaker.refId==m.refId) return speaker.id==m.id;
    }
    return false;
}

void GameApp::drawClimate(IRender2D& r,const WorldView& v) const {
    // The clock pauses in dialogue and menus. Keep drawing its last sample
    // behind the UI unless the script supplied its own full-screen effect.
    if (!phoneUi_ || !climate_ || mapEffectMode_) return;
    // Explicit exterior list. MAPINFOBASE flag 8 also appears on temple floors.
    switch(map_.mapId()) {
        // Map 5 (Islet) is an interior reached from Carnia.
        case 0: case 1: case 2: case 3: case 4: case 10: case 12: case 15: case 16: case 18:
        case 25: case 29: case 33: case 37: case 38: case 39: case 44: case 45: case 46:
        case 47: case 48: case 50: case 51: case 59: case 65: case 67: case 68:
        case 80: case 81: case 87: case 91: case 98: case 103: case 106: case 107:
        case 108: case 109: case 113: case 120: case 121: case 132: case 133:
        case 181: case 182: break;
        default: return;
    }
    const float t=float(daySeconds_);
    const Rect field{0,0,v.viewW*v.scale,v.viewH*v.scale};
    auto ramp=[](float x){return std::clamp(x,0.f,1.f);};
    const float sun=ramp(1.f-std::abs(t-510.f)/130.f)+ramp(1.f-std::abs(t-1110.f)/90.f);
    const float night=ramp((t-505)/155)*ramp((1140-t)/150);
    if(sun>0) r.drawRect(field,{248,122,48,uint8_t(sun*51)});
    if(night>0) r.drawRect(field,{13,22,67,uint8_t(night*112)});
    if(map_.weatherCount()) return;
    const int period=int(t/150);
    const float strength=ramp(std::min(std::fmod(t,150.f),150-std::fmod(t,150.f))/10);
    if(period%4==1) {
        r.drawRect(field,{32,52,77,uint8_t(34*strength)});
        for(int i=0;i<80;++i) {
            const float x=std::floor(std::fmod(200000.f+i*97.f-t*24.f-v.camX,v.viewW));
            const float y=std::floor(std::fmod(10000.f+i*71.f+t*(124+i%5*6)-v.camY,v.viewH));
            r.drawRect({x*v.scale,y*v.scale,v.scale,(3+i%3)*v.scale},{180,213,236,uint8_t(strength*(65+i%40))});
        }
    } else if(period%4==3) {
        for(int y=0;y<v.viewH;y+=5) {
            float alpha=27+9*std::sin((y+v.camY)*.06f+t*.32f)+6*std::sin(y*.11f-t*.5f);
            r.drawRect({0,y*v.scale,field.w,5*v.scale},{206,215,217,uint8_t(alpha*strength)});
        }
    }
}

void GameApp::restoreMapAudio() {
    if (!audio_) return;
    const MapInfo& mi = db_.mapInfo(static_cast<uint16_t>(map_.mapId()));
    const std::string bgm = mi.bgmId == 255 ? std::string{} : db_.bgmFilename(mi.bgmId);
    if (!bgm.empty()) audio_->playBgm(bgm, true);
    else audio_->stopBgm();
    const std::string amb = db_.ambientSfxFilename(mi.ambientSfxId);
    if (!amb.empty()) audio_->playAmbient(amb, true);
    else audio_->stopAmbient();
}

void GameApp::recomputePartyStats() {
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        rebuildCharAttrs(party_[i], &inventory_.equipped[i], &inventory_.equippedItems[i], db_);
        if (!party_[i].alive) {
            party_[i].hp = 0;
        } else {
            party_[i].hp = std::clamp(party_[i].hp, 1, party_[i].stats.maxHp);
        }
        party_[i].mp = std::clamp(party_[i].mp, 0, party_[i].stats.maxMp);
    }
}

void GameApp::spawnPersistentMonster(uint16_t monsterId, int tileX, int tileY, uint32_t entityId, int8_t actionPose) {
    MonsterDataInfo ms = db_.monsterStats(monsterId);
    Entity m;
    m.id = entityId;
    m.refId = monsterId;
    m.isBoss = (ms.grade >= 2 || ms.displayType == 5 || BossAi::isNamedBoss(monsterId));
    m.kind = m.isBoss ? EntityKind::Boss : EntityKind::Monster;
    // 1:1 CHARLOCSYSTEM_Load @0x83704: Ogre Elites 238..241 spawn friendly (faction=0).
    m.faction = (monsterId >= 238u && monsterId <= 241u) ? 0u : 1u;
    m.name = ms.name;
    m.level = ms.level;
    m.exp = static_cast<uint32_t>(ms.exp);
    m.stats.maxHp = ms.maxHp;
    m.hp = m.stats.maxHp;
    m.stats.physDmg = ms.physDmg;
    m.stats.physDef = ms.physDef;
    configureMonsterAwareness(m, ms, false);
    m.moveSpeedPx = std::max(16.0f, static_cast<float>(ms.moveSpeed) * 11.0f);
    m.atkDelaySec = std::max(0.65f, static_cast<float>(ms.attackDelay) / 12.0f);
    const Vec2 rawPos{tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f};
    m.pos = map_.collision().isWalkable(rawPos.x, rawPos.y) ? rawPos : map_.collision().findNearestWalkable(rawPos);
    m.prevPos = m.pos;
    m.spawnPos = m.pos;
    if (actionPose == 4 || actionPose == 5) {
        m.persistentActionPose = actionPose;
        m.actorActionOverride = static_cast<uint8_t>(actionPose);
    }
    rebuildCharAttrs(m, nullptr, nullptr, db_);
    monsters_.push_back(std::move(m));
}

// Saves and portals carry a single arrival point. Keep the leader on it and
// look for clear lateral space before falling back to a tighter formation.
void GameApp::spaceArrivingParty() {
    if (!phoneUi_ || eventCombatActive_ || prologueBlockActive_) return;
    const Vec2 origin=party_[activePartyIdx_].pos;
    const auto& grid=map_.collision();
    for (int i=0;i<3;++i) {
        auto& ally=party_[i];
        if (i==activePartyIdx_ || !partyPresent_[i] || !ally.alive || ally.hp<=0) continue;
        const auto available=[&](Vec2 pos) {
            MapPortal exit{};
            if (!grid.clearWalkSegment(origin,pos) || map_.checkPortal(pos,exit) ||
                !clearOfSolidNpcs(origin,pos,&ally)) return false;
            for (int j=0;j<i;++j) {
                if (j==activePartyIdx_ || !partyPresent_[j] || !party_[j].alive) continue;
                if (std::hypot(pos.x-party_[j].pos.x,pos.y-party_[j].pos.y)<18) return false;
            }
            for (const auto& enemy:monsters_)
                if (enemy.alive && std::hypot(pos.x-enemy.pos.x,pos.y-enemy.pos.y)<16) return false;
            return true;
        };
        constexpr Vec2 offsets[]={{-24,8},{24,8},{-24,-8},{24,-8},{0,26},{0,-26},
                                  {-18,0},{18,0},{0,18},{0,-18}};
        for (const auto delta:offsets) {
            const Vec2 pos{origin.x+delta.x,origin.y+delta.y};
            if (!available(pos)) continue;
            ally.route={};
            ally.lastProgressPos=pos;
            ally.stuckTimer=0;
            ally.prevPos=ally.pos=pos;
            break;
        }
    }
}

void GameApp::populateMapEntities(int mapId) {
    // 1:1 CHARLOCSYSTEM_Load @0x83704: remove Lydia (NPC 60) once EV395 is completed.
    if (events_.completedEvents.count(395u) > 0) {
        persistentNpcs_.erase(std::remove_if(persistentNpcs_.begin(), persistentNpcs_.end(),
            [](const PersistentNpcRecord& r) { return r.actorType == 2 && r.actorId == 60; }),
            persistentNpcs_.end());
    }
    auto isHidden = [&](uint8_t actorType, uint16_t actorId) {
        uint64_t key = (static_cast<uint64_t>(mapId) << 32) | (static_cast<uint64_t>(actorType) << 16) | actorId;
        return hiddenMapActors_.count(key) > 0;
    };

    // 1. Spawn map NPCs placed directly in m*.dat (exact tile*16+8, no findNearestWalkable drift)
    for (const auto& sp : map_.data().mapNpcs) {
        if (isHidden(2, sp.npcId)) continue;
        const float px = sp.x * 16.0f + 8.0f;
        const float py = sp.y * 16.0f + 8.0f;
        bool exists = false;
        for (const auto& n : npcs_) {
            // A depleted spring keeps its original spawn ID until this map unloads.
            if ((n.refId == sp.npcId || (n.refId == 287 && n.id == 1000u + sp.npcId)) &&
                std::abs(n.pos.x - px) < 4.0f && std::abs(n.pos.y - py) < 4.0f) {
                exists = true;
                break;
            }
        }
        if (exists) continue;
        Entity n;
        n.id = static_cast<uint32_t>(1000 + sp.npcId);
        n.kind = EntityKind::Npc;
        n.faction = 2u;
        n.refId = sp.npcId;
        n.name = db_.npcName(sp.npcId);
        if (n.name.empty()) n.name = "Villager";
        n.pos = {px, py};
        n.prevPos = n.pos;
        n.facing = 0;
        npcs_.push_back(std::move(n));
    }

    // 2. Apply persistent story NPCs & monsters registered via op=33/34 (1:1 CHARLOCSYSTEM_Load @0x083704)
    for (const auto& rec : persistentNpcs_) {
        if (rec.mapId != mapId || rec.actorType != 2 || isHidden(2, rec.actorId)) continue;
        const float px = rec.tileX * 16.0f + 8.0f;
        const float py = rec.tileY * 16.0f + 8.0f;
        bool moved = false;
        const int8_t pose = (rec.actionPose > 0) ? rec.actionPose : ((rec.actorId == 93 && mapId == 15) ? int8_t{4} : int8_t{-1});
        for (auto& n : npcs_) {
            if (n.refId == rec.actorId) {
                n.pos = {px, py};
                n.prevPos = n.pos;
                n.facing = 0;
                if (pose == 4 || pose == 5) {
                    n.persistentActionPose = pose;
                    n.actorActionOverride = static_cast<uint8_t>(pose);
                }
                moved = true;
                break;
            }
        }
        if (moved) continue;
        Entity n;
        n.id = static_cast<uint32_t>(1000 + rec.actorId);
        n.kind = EntityKind::Npc;
        n.faction = 2u;
        n.refId = rec.actorId;
        n.name = db_.npcName(rec.actorId);
        if (n.name.empty()) n.name = "Villager";
        n.pos = {px, py};
        n.prevPos = n.pos;
        n.facing = 0;
        if (pose == 4 || pose == 5) {
            n.persistentActionPose = pose;
            n.actorActionOverride = static_cast<uint8_t>(pose);
        }
        npcs_.push_back(std::move(n));
    }
    dedupePartyNpcs();

    if (!eventCombatActive_ && monsters_.empty() && !events_.active) {
        const auto cb = makeEventCallbacks();
        for (const auto& quest : quests_.active) {
            events_.restoreQuestBattle(db_, mapId, quest, cb);
            if (eventCombatActive_) break;
        }
    }

    // Stable IDs keep cutscene refreshes from duplicating or reviving map actors.
    auto spawnMonster = [&](uint16_t monsterId, int x, int y, uint32_t entityId) {
        if (isHidden(1, monsterId)) return;
        spawnPersistentMonster(monsterId, x, y, entityId, -1);
    };

    for (const auto& rec : persistentNpcs_) {
        if (rec.mapId != mapId || rec.actorType != 1 || isHidden(1, rec.actorId)) continue;
        if (std::any_of(monsters_.begin(), monsters_.end(),
                        [&](const Entity& m) { return m.refId == rec.actorId; })) continue;
        spawnPersistentMonster(rec.actorId, rec.tileX, rec.tileY, 0x10000000u + rec.actorId, rec.actionPose);
    }

    const bool safe = mapId == 2 || mapId == 7 || mapId == 8 || mapId == 9 || mapId == 10;
    if (!safe && !eventCombatActive_ && monsters_.empty()) {
        uint32_t index = 0;
        for (const auto& sp : map_.data().mapMonsterSpawns) {
            spawnMonster(sp.monsterId, sp.x, sp.y, 200u + index++);
        }
    }

    // QUESTSYSTEM_MakeGen / LoadGenInfo: T68 [quest, kind, ref, map, x, y, radius].
    // Refresh on map entry, save restore and cutscene completion (including quest acceptance).
    questPickups_.clear();
    const auto* gen = db_.table(TableId::QUESTGENBASE);
    if (!gen || gen->rowSize < 10) return;
    for (uint32_t i = 0; i < gen->rowCount; ++i) {
        const auto* row = gen->data.data() + i * gen->rowSize;
        if ((row[5] | (row[6] << 8)) != mapId) continue;
        const uint16_t qid = row[0] | (row[1] << 8);
        if (quests_.questState(qid) != 1) continue;
        const uint16_t ref = row[3] | (row[4] << 8);
        const int x = row[7], y = row[8];
        if (x >= map_.data().width || y >= map_.data().height) continue;
        if (row[2] == 1) {
            const uint32_t id = 0x20000000u + i;
            if (std::none_of(monsters_.begin(), monsters_.end(),
                    [id](const Entity& m) { return m.id == id; }))
                spawnMonster(ref, x, y, id);
        } else if (row[2] == 0) {
            const auto meta = db_.questMeta(qid);
            for (const auto& obj : meta.objectives) {
                if (obj.targetId != ref || inventory_.itemCount(ref) >= obj.requiredCount) continue;
                const Vec2 pos = map_.collision().findNearestWalkable(
                    {x * 16.0f + 8.0f, y * 16.0f + 8.0f}, row[9]);
                questPickups_.push_back({qid, ref, obj.requiredCount, pos, false});
                break;
            }
        }
    }
}

void GameApp::activatePartyBar(int next) {
    if (next == activePartyIdx_) return;
    party_[activePartyIdx_].storedShortcuts = inventory_.shortcuts;
    activePartyIdx_ = next;
    inventory_.shortcuts = party_[next].storedShortcuts;
    party_[next].storedShortcuts = {};
}

bool GameApp::switchPartyMember(int idx) {
    if (idx < 0 || idx >= 3 || !partyPresent_[idx] ||
        !party_[idx].alive || party_[idx].hp <= 0) return false;
    activatePartyBar(idx);
    if (mode_ == AppMode::PauseMenu) {
        setMenuCharIdx(idx);
        recomputePartyStats();
    }
    return true;
}

void GameApp::unequipFromPause(int member, int slot) {
    if (!inventory_.unequipSlot(member, slot)) {
        unequipErrorTime_ = 2.0f;
        playSfxById(2);
        return;
    }
    unequipErrorTime_ = 0;
    recomputePartyStats();
    playSfxById(12);
}

void GameApp::applyBuffToEntity(Entity& target, uint16_t buffId, uint8_t skillLv, bool fromSpring) {
    // Buff zero is a real T75 spring reward. Callers with an absent effect must skip it.
    if (buffId == 0 && !fromSpring) return;
    BuffMetaInfo bm = db_.buffMeta(buffId);
    std::array<BuffUnitEntry, 6> bUnits{};
    uint8_t bFlags = 0;
    float dur = 12.0f;
    const int bc = db_.buffUnitsFor(buffId, bUnits, &bFlags, &dur, skillLv);
    bool refreshed = false;
    for (auto& b : target.buffs) {
        if (b.buffId == buffId) {
            b.skillLevel = std::max(b.skillLevel, skillLv);
            b.remainingSec = dur;
            b.durationSec = dur;
            refreshed = true;
            break;
        }
    }
    if (!refreshed) {
        target.buffs.push_back({buffId, skillLv, bm.name, bm.isDebuff, dur, dur});
    }
    // 1:1 CHAR_InitializeFromBuff @0x79aca: type==4 state, type==5 threat modify, type==6 dispel
    for (int k = 0; k < bc; ++k) {
        const auto& u = bUnits[static_cast<size_t>(k)];
        if (u.type == 4u) {
            const uint8_t stId = u.attrOrState;
            if (stId < Entity::kMaxCharStates) {
                target.stateTimers[stId] = std::max(target.stateTimers[stId], dur);
                if (stId == 3u) target.stunTimer = std::max(target.stunTimer, dur);
            }
        } else if (u.type == 5u) {
            const std::string& expr = db_.engineTextString(u.exprTid);
            const int32_t val = expr.empty() ? 0 : evalInotiaFormula(expr, std::max<int>(1, skillLv));
            const int slot = entityHateSlot(target);
            if (slot >= 0) {
                for (auto& m : monsters_) {
                    if (!m.alive || m.hateTable[static_cast<size_t>(slot)] <= 0) continue;
                    m.hateTable[static_cast<size_t>(slot)] = std::max<int32_t>(
                        0, utilCalculate(u.op, m.hateTable[static_cast<size_t>(slot)], val));
                }
            }
        } else if (u.type == 6u) {
            target.buffs.erase(std::remove_if(target.buffs.begin(), target.buffs.end(),
                                              [&](const ActiveBuff& b) { return b.buffId == u.attrOrState; }),
                               target.buffs.end());
        }
    }
    if (target.kind == EntityKind::Monster || target.kind == EntityKind::Boss) {
        rebuildCharAttrs(target, nullptr, nullptr, db_);
    } else {
        recomputePartyStats();
    }
}

bool GameApp::applyCharStateToEntity(Entity& caster, Entity& target, uint8_t stateId, float durationSec,
                                     int chancePermille, bool hostile) {
    // 1:1 CHAR_Act_State @0x79e88
    if (!target.alive || stateId >= Entity::kMaxCharStates) return false;
    int effChance = chancePermille;
    if (hostile) {
        effChance = (chancePermille * std::max<int>(0, 1000 - target.getAttr(20))) / 1000;
    }
    if (effChance < 1000) {
        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
        const int r = 1 + static_cast<int>(rngSeed_ % 999u);
        if (r >= effChance) return false;
    }
    const float dur = std::max(1.0f, durationSec);
    target.stateTimers[stateId] = std::max(target.stateTimers[stateId], dur);
    if (stateId == 3u) target.stunTimer = std::max(target.stunTimer, dur);
    if (stateId == 13u && (target.kind == EntityKind::Monster || target.kind == EntityKind::Boss)) {
        // 1:1 Taunt/Provoke: burst threat and force aggro
        addHateToMonster(target, caster, std::max(50, caster.level * 50));
        target.aggroed = true;
    } else if (stateId == 11u && !hostile) {
        // 1:1 Diversion: clear caster/target threat on all monsters
        const int slot = entityHateSlot(target);
        if (slot >= 0) {
            for (auto& m : monsters_) m.hateTable[static_cast<size_t>(slot)] = 0;
        }
    }
    if ((stateId == 6u || stateId == 10u) &&
        (target.kind == EntityKind::Hero || target.kind == EntityKind::Ally)) {
        recomputePartyStats();
    }
    return true;
}

void GameApp::executeActUnitsOnTarget(Entity& caster, Entity& target, uint16_t actId, int skillLv,
                                      bool casterIsParty, bool targetIsMonster) {
    if (casterIsParty && (!caster.alive || caster.hp <= 0)) return;
    // 1:1 CHAR_ProcessActUnit @0x7e58d
    std::array<ActUnitEntry, 8> units{};
    uint8_t unlockLv = 1;
    const int uc = db_.actUnitsFor(actId, units, &unlockLv);
    if (uc <= 0) {
        if (targetIsMonster && target.alive) {
            resetOutOfCombatTimer();
            ActSkillData sk = db_.actSkillMeta(actId, skillLv);
            dealDamageToMonster(caster, target, &sk, skillLv);
        }
        return;
    }
    if (targetIsMonster) resetOutOfCombatTimer();

    bool pushedTempAttr = false;
    auto restoreCasterAttrs = [&]() {
        if (!pushedTempAttr) return;
        pushedTempAttr = false;
        if (casterIsParty) recomputePartyStats();
        else rebuildCharAttrs(caster, nullptr, nullptr, db_);
    };

    const int lv = std::max(1, skillLv);
    for (int i = 0; i < uc; ++i) {
        if (casterIsParty && (!caster.alive || caster.hp <= 0)) break;
        const auto& u = units[static_cast<size_t>(i)];
        const std::string& f1 = db_.engineTextString(u.f1Tid);
        const std::string& f2 = db_.engineTextString(u.f2Tid);
        if (u.utype == 10u) {
            if (u.param < kNumCharAttrs) {
                const int32_t v = f1.empty() ? 0 : evalInotiaFormula(f1, lv, unlockLv);
                caster.attrs[u.param] = utilCalculate(u.op, caster.attrs[u.param], v);
                pushedTempAttr = true;
            }
        } else if (u.utype == 11u) {
            restoreCasterAttrs();
        } else if (u.utype == 0u || u.utype == 1u) {
            if (!target.alive) break;
            const bool isMagic = (u.utype == 1u);
            const int baseRoll = rollAttackBaseDamage(caster, isMagic, rngSeed_);
            const int32_t v1 = f1.empty() ? 1000 : evalInotiaFormula(f1, lv, unlockLv);
            const int32_t v2 = f2.empty() ? 0 : evalInotiaFormula(f2, lv, unlockLv);
            const int dmgIn = f1.empty()
                ? std::max(1, baseRoll + static_cast<int>(v2))
                : std::max(1, static_cast<int>(utilCalculate(u.op, baseRoll, v1)) + static_cast<int>(v2));
            const CombatResolveResult res = isMagic
                ? resolveMagicAttack(caster, target, dmgIn, actId, db_, rngSeed_)
                : resolvePhysicalAttack(caster, target, dmgIn, actId, db_, rngSeed_);

            if (res.outcome == CombatOutcome::Miss || res.outcome == CombatOutcome::Evade || res.outcome == CombatOutcome::PerfectEvade) {
                playCombatHitSound(caster, entityHateSlot(caster), actId, res.outcome);
                spawnFloatNum({target.pos.x, target.pos.y - 16.0f}, 0, false, false, 0.8f, true, res.outcome);
                applyCombatSideEffects(caster, target, res, targetIsMonster);
                continue;
            }
            if (res.outcome == CombatOutcome::WeaponBlock) {
                playCombatHitSound(caster, entityHateSlot(caster), actId, res.outcome);
                spawnFloatNum({target.pos.x, target.pos.y - 16.0f}, 0, false, false, 0.8f, false, CombatOutcome::WeaponBlock);
                applyCombatSideEffects(caster, target, res, targetIsMonster);
                if (targetIsMonster && res.counterDamage > 0) {
                    if (applyDamageToPartyMember(target, caster, res.counterDamage, CombatOutcome::Normal)) break;
                }
                continue;
            }

            playCombatHitSound(caster, entityHateSlot(caster), actId, res.outcome);
            target.clearSleepStates();
            int totalDmg = res.damage + res.bonusProcDamage;
            if (targetIsMonster) {
                const int prevHp = target.hp;
                target.hp = std::max(0, target.hp - totalDmg);
                target.hitstunTimer = 0.14f;
                target.aggroed = true;
                addHateToMonster(target, caster, totalDmg);
                if (res.outcome == CombatOutcome::Critical) map_.triggerShake(0.16f, 2.5f);
                spawnFloatNum({target.pos.x, target.pos.y - 16.0f}, totalDmg, res.outcome == CombatOutcome::Critical, false, 0.85f, false, res.outcome);
                applyCombatSideEffects(caster, target, res, true);
                if (res.reflectDamage > 0 && caster.alive) {
                    if (applyDamageToPartyMember(target, caster, res.reflectDamage, CombatOutcome::Normal)) break;
                }
                if (checkMonsterLowHpTrigger(target, prevHp)) break;
                if (target.hp == 0) {
                    handleMonsterKilled(caster, target);
                    break;
                }
            } else {
                applyCombatSideEffects(caster, target, res, false);
                if (applyDamageToPartyMember(caster, target, totalDmg, res.outcome)) break;
            }

            // 1:1 Weapon Specialization bonus strike (0x7e600..0x7e628)
            if (u.utype == 0u && res.damage > 0 && caster.alive && caster.hp>0 && target.alive && targetIsMonster && caster.getAttr(48) > 0) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                if ((1 + static_cast<int>(rngSeed_ % 999u)) < caster.getAttr(48)) {
                    const CombatResolveResult res2 = resolvePhysicalAttack(caster, target, dmgIn, actId, db_, rngSeed_);
                    if (res2.damage > 0) {
                        const int prevHp2 = target.hp;
                        target.hp = std::max(0, target.hp - res2.damage);
                        spawnFloatNum({target.pos.x + 6.0f, target.pos.y - 24.0f}, res2.damage, res2.outcome == CombatOutcome::Critical, false, 0.8f, false, res2.outcome);
                        if (checkMonsterLowHpTrigger(target, prevHp2)) break;
                        if (target.hp == 0) {
                            handleMonsterKilled(caster, target);
                            break;
                        }
                    }
                }
            }
        } else if (u.utype == 2u) {
            const int bLv = f1.empty() ? lv : std::max(1, static_cast<int>(evalInotiaFormula(f1, lv, unlockLv)));
            const int ch = f2.empty() ? 1000 : static_cast<int>(evalInotiaFormula(f2, lv, unlockLv));
            bool ok = (ch >= 1000);
            if (!ok) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                ok = ((1 + static_cast<int>(rngSeed_ % 999u)) < ch);
            }
            if (ok) {
                Entity& buffTgt = (u.scope == 1u) ? caster : target;
                if (buffTgt.alive) {
                    applyBuffToEntity(buffTgt, u.param, static_cast<uint8_t>(std::min(255, bLv)));
                }
            }
        } else if (u.utype == 3u) {
            const int ch = f1.empty() ? 1000 : static_cast<int>(evalInotiaFormula(f1, lv, unlockLv));
            const int dur = f2.empty() ? 2 : std::max(1, static_cast<int>(evalInotiaFormula(f2, lv, unlockLv)));
            const bool isHostile = (u.scope != 1u && u.scope != 4u && u.scope != 5u);
            Entity& stTgt = (u.scope == 1u) ? caster : target;
            if (stTgt.alive) {
                applyCharStateToEntity(caster, stTgt, u.param, static_cast<float>(dur), ch, isHostile);
                // 1:1 Group Hiding + Concentration bonus buff (0x7e68a)
                if (actId == 69 && caster.skillLevel(76) > 0) {
                    applyBuffToEntity(stTgt, 63, static_cast<uint8_t>(caster.skillLevel(76)));
                }
            }
        } else if (u.utype == 5u) {
            if (!target.alive) continue;
            int baseAttr = caster.getAttr(u.param);
            if (u.param == 2u && baseAttr < 5) baseAttr = caster.stats.magDmg;
            const int32_t v1 = f1.empty() ? 1500 : evalInotiaFormula(f1, lv, unlockLv);
            const int32_t v2 = f2.empty() ? 0 : evalInotiaFormula(f2, lv, unlockLv);
            const int rawHeal = static_cast<int>(utilCalculate(u.op, baseAttr, v1)) + static_cast<int>(v2);
            const int finalHeal = std::max(20, (rawHeal * std::max<int>(100, caster.getAttr(63))) / 1000);
            target.hp = std::min(target.stats.maxHp, target.hp + finalHeal);
            addHealHateToCombatMonsters(caster, finalHeal);
            spawnFloatNum({target.pos.x, target.pos.y - 18.0f}, finalHeal, false, true, 0.85f, false);
            if (u.hitEffectId >= 0) spawnEffectById(target.pos, u.hitEffectId, false);
            if (caster.getAttr(65) > 0) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                if ((1 + static_cast<int>(rngSeed_ % 999u)) < caster.getAttr(65)) {
                    applyBuffToEntity(target, 29, static_cast<uint8_t>(std::max(1, caster.getAttr(66))));
                }
            }
        } else if (u.utype == 12u) {
            const int ch = f1.empty() ? 0 : static_cast<int>(evalInotiaFormula(f1, lv, unlockLv));
            if (ch > 0) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                if ((1 + static_cast<int>(rngSeed_ % 999u)) < ch) {
                    auto& bar = &caster == &party_[activePartyIdx_] ? inventory_.shortcuts : caster.storedShortcuts;
                    for (auto& sc : bar) {
                        if (sc.kind == 1 && sc.id == u.param) sc.cooldownSec = 0.0f;
                    }
                }
            }
        }
    }
    restoreCasterAttrs();
}

void GameApp::tickEntityStatesAndDots(Entity& e, float dt, bool isMonster) {
    if (!e.alive) return;
    bool stateExpiredAffectingAttrs = false;
    for (size_t i = 0; i < Entity::kMaxCharStates; ++i) {
        if (e.stateTimers[i] <= 0.0f) continue;
        e.stateTimers[i] = std::max(0.0f, e.stateTimers[i] - dt);
        if (e.stateTimers[i] <= 0.0f) {
            stateExpiredAffectingAttrs = true;
        }
    }
    if (isMonster && !e.buffs.empty()) {
        const size_t before = e.buffs.size();
        for (auto& b : e.buffs) b.remainingSec -= dt;
        e.buffs.erase(std::remove_if(e.buffs.begin(), e.buffs.end(),
                                     [](const ActiveBuff& b) { return b.remainingSec <= 0.0f; }),
                      e.buffs.end());
        if (e.buffs.size() != before) rebuildCharAttrs(e, nullptr, nullptr, db_);
    }
    if (!isMonster && stateExpiredAffectingAttrs) recomputePartyStats();

    e.dotTickAccum += dt;
    if (e.dotTickAccum >= 1.0f) {
        e.dotTickAccum -= 1.0f;
        const DotTickResult dr = evalEntityDotTick(e, db_);
        if (dr.hpHeal > 0) {
            e.hp = std::min(e.stats.maxHp, e.hp + dr.hpHeal);
            spawnFloatNum({e.pos.x, e.pos.y - 18.0f}, dr.hpHeal, false, true, 0.75f, false);
        }
        if (dr.mpDelta != 0 && !isMonster) {
            e.mp = std::clamp(e.mp + dr.mpDelta, 0, e.stats.maxMp);
        }
        if (dr.hpDamage > 0) {
            if (isMonster) {
                const int prevHp = e.hp;
                e.hp = std::max(0, e.hp - dr.hpDamage);
                spawnFloatNum({e.pos.x, e.pos.y - 18.0f}, dr.hpDamage, false, false, 0.75f, false);
                if (!checkMonsterLowHpTrigger(e, prevHp) && e.hp == 0) {
                    handleMonsterKilled(party_[activePartyIdx_], e);
                }
            } else {
                applyDamageToPartyMember(e, e, dr.hpDamage, CombatOutcome::Normal);
            }
        }
    }
}

bool GameApp::applyDamageToPartyMember(Entity&, Entity& target, int dmg, CombatOutcome outcome) {
    if (!target.alive || dmg <= 0) return false;
    // 1:1 CHAR_AddDamage @0x7d290: Invincible state bit 9 blocks HP loss
    if (target.hasState(9)) return false;
    resetOutOfCombatTimer();
    const int prevHp = target.hp;
    target.hp = std::max(0, target.hp - dmg);
    // 1:1 CHAR_AddLife @0x78550: check crossing <= 30% maxHp for scripted low-HP events (triggerReason=4)
    if (!target.isSummon && target.stats.maxHp > 0 &&
        prevHp * 10 > target.stats.maxHp * 3 && target.hp * 10 <= target.stats.maxHp * 3) {
        auto cb = makeEventCallbacks();
        EventTriggerContext ctx{};
        ctx.mapId = map_.mapId();
        ctx.heroTileX = static_cast<int>(std::floor(target.pos.x / 16.0f));
        ctx.heroTileY = static_cast<int>(std::floor(target.pos.y / 16.0f));
        ctx.triggerReason = 4;
        if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
            if (target.hp == 0) target.hp = 1;
            if (events_.active) mode_ = AppMode::Cutscene;
            spawnFloatNum({target.pos.x, target.pos.y - 20.0f}, dmg,
                          outcome == CombatOutcome::Critical, false, 0.85f, false, outcome, true);
            return false;
        }
    }
    spawnFloatNum({target.pos.x, target.pos.y - 20.0f}, dmg,
                  outcome == CombatOutcome::Critical, false, 0.85f, false, outcome, true);
    if (target.hp == 0) {
        if (target.isSummon) {
            dismissSummon();
            return true;
        }
        // 1:1 CharState::Dead & WIPEOUT_GoToTheWipeOut @ 0x066ac8
        target.alive = false;
        target.state = CharState::Dead;
        target.stateTimer = target.attackAnimTimer = target.actorActionTimer = 0.0f;
        target.activeSkillActId = 0;
        target.isMoving = target.following = false;
        target.buffs.clear();
        for (int slot=0; slot<3; ++slot) {
            if (&target != &party_[slot]) continue;
            cancelPartyAttacks(slot);
            if (slot>0) groundLoot_.addDeadMercenary(map_.mapId(),static_cast<int8_t>(slot),target.pos);
            break;
        }
        if (&target == &party_[activePartyIdx_]) {
            for (int step = 1; step <= 3; ++step) {
                int next = (activePartyIdx_ + step) % 3;
                if (partyPresent_[next] && party_[next].alive && party_[next].hp > 0) {
                    activatePartyBar(next);
                    break;
                }
            }
        }
        if (isPartyWiped()) {
            clearCombatPools();
            wipeOutCursor_ = (inventory_.itemCount(kResurrectionScrollItemId) > 0) ? 1 : 0;
            mode_ = AppMode::GameOver;
            return true;
        }
    }
    return false;
}

void GameApp::applyCombatSideEffects(Entity& attacker, Entity& defender,
                                     const CombatResolveResult& res, bool defenderIsMonster) {
    if (res.hpSteal > 0 && attacker.alive) {
        attacker.hp = std::min(attacker.stats.maxHp, attacker.hp + res.hpSteal);
        spawnFloatNum({attacker.pos.x, attacker.pos.y - 18.0f}, res.hpSteal, false, true, 0.7f, false);
    }
    if (res.mpSteal > 0 && attacker.alive) {
        attacker.mp = std::min(attacker.stats.maxMp, attacker.mp + res.mpSteal);
    }
    if (res.critManaRestore > 0 && attacker.alive) {
        attacker.mp = std::min(attacker.stats.maxMp, attacker.mp + res.critManaRestore);
    }
    if (res.triggerEvasionBuff && defender.alive) {
        applyBuffToEntity(defender, 20, res.evasionBuffLv);
        if (!defenderIsMonster) recomputePartyStats();
    }
    if (res.triggerCritAtkBuff && attacker.alive) {
        applyBuffToEntity(attacker, 19, res.critAtkBuffLv);
        if (defenderIsMonster) recomputePartyStats();
    }
    if (res.triggerCritDefBuff && defender.alive) {
        applyBuffToEntity(defender, 21, res.critDefBuffLv);
        if (!defenderIsMonster) recomputePartyStats();
    }
    if (res.defenderProcBuffId > 0 && defender.alive) {
        applyBuffToEntity(defender, res.defenderProcBuffId, res.defenderProcBuffLv);
        if (!defenderIsMonster) recomputePartyStats();
    }
    if (res.triggerCooldownReset && defenderIsMonster) {
        auto& bar = &attacker == &party_[activePartyIdx_] ? inventory_.shortcuts : attacker.storedShortcuts;
        for (auto& sc : bar) sc.cooldownSec = 0.0f;
    }
    if (res.triggerStun && defender.alive) {
        defender.stunTimer = std::max(defender.stunTimer, static_cast<float>(res.stunSec));
    }
    if (res.triggerKnockback && defender.alive) {
        const float kx = defender.pos.x - attacker.pos.x;
        const float ky = defender.pos.y - attacker.pos.y;
        const float kd = std::sqrt(kx * kx + ky * ky);
        if (kd > 0.5f) defender.knockbackVel = {(kx / kd) * 65.0f, (ky / kd) * 65.0f};
    }
    if (res.procEffectId >= 0) {
        spawnEffectById(defender.pos, res.procEffectId, false);
    }
}

static void scheduleAreaRespawn(Entity& monster) {
    if (monster.eventCombatant || monster.isBoss) return;
    monster.canAutoRespawn = true;
    monster.respawnTimerSec = 20.0f;
}

bool GameApp::checkMonsterLowHpTrigger(Entity& m, int prevHp) {
    // 1:1 CHAR_AddLife @0x78550: when crossing from >30% to <=30% maxHp, check
    // QUESTSYSTEM_CheckQuestObjectChange @0x9cbec first, then EVTCONDBASE type=6 (reason 4).
    if (m.stats.maxHp <= 0 || prevHp * 10 <= m.stats.maxHp * 3 || m.hp * 10 > m.stats.maxHp * 3) {
        return false;
    }
    if (const auto* change = quests_.objectChange(m.refId, true, db_)) {
        const uint16_t npc = static_cast<uint16_t>(change[4] | (change[5] << 8));
        Entity target{};
        target.refId = npc;
        target.id = 0x40000000u | m.id;
        target.kind = EntityKind::Npc;
        target.faction = 2u;
        target.name = db_.npcName(npc);
        target.pos = target.prevPos = m.pos;
        target.alive = true;
        target.persistentActionPose = 5;
        auto existing = std::find_if(npcs_.begin(), npcs_.end(),
            [&](const Entity& e) { return e.id == target.id; });
        if (existing == npcs_.end()) npcs_.push_back(std::move(target));
        else *existing = std::move(target);
        m.alive = false;
        m.state = CharState::Dead;
        m.hp = 0;
        m.clearHate();
        m.canAutoRespawn = false;
        // T65 removes this enemy from combat. Credit matching defeat objectives
        // (e.g. Q40), leaving the separate capture interaction (Q35) pending.
        quests_.onMonsterKilled(m.refId, db_);
        const uint16_t msg1Id = static_cast<uint16_t>(change[7] | (change[8] << 8));
        if (msg1Id != 0) {
            std::string m1 = db_.textString(msg1Id);
            if (!m1.empty()) groundLoot_.pushPickupMsg(m1);
        }
        cachedNpcBadgeStateHash_ = 0;
        return true;
    }
    auto cb = makeEventCallbacks();
    EventTriggerContext ctx{};
    ctx.mapId = map_.mapId();
    ctx.heroTileX = static_cast<int>(std::floor(m.pos.x / 16.0f));
    ctx.heroTileY = static_cast<int>(std::floor(m.pos.y / 16.0f));
    ctx.triggerReason = 4;
    ctx.objectType = 1;
    ctx.objectId = m.refId;
    if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
        if (m.hp <= 0) m.hp = 1;
        if (events_.active) mode_ = AppMode::Cutscene;
        return true;
    }
    return false;
}

void GameApp::applyQuestTurnInRewards(uint16_t /*questId*/, const QuestMetaInfo& meta, const QuestRewardInfo& rw) {
    queueCheckpoint(); // Flush only after reward application and the event finish.
    if (meta.completeType == 1 || meta.completeType == 2) {
        for (const auto& obj : meta.objectives) {
            const int req = obj.requiredCount > 0 ? static_cast<int>(obj.requiredCount) : 1;
            if (inventory_.itemCount(obj.targetId) >= req) {
                inventory_.removeItem(obj.targetId, req);
            } else {
                for (int k = 0; k < req; ++k) {
                    auto it = std::find(pendingQuestItems_.begin(), pendingQuestItems_.end(), obj.targetId);
                    if (it == pendingQuestItems_.end()) break;
                    pendingQuestItems_.erase(it);
                }
            }
        }
    }
    grantExpToParty(static_cast<uint32_t>(std::max(0, rw.exp)));
    inventory_.gold += rw.gold;
    bool anyDeferred = false;
    for (const auto& it : rw.items) {
        if (GameDatabase::isBackpackItem(it.first)) continue;
        if (!inventory_.addItem(it.first, it.second, &db_)) {
            pendingQuestItems_.insert(pendingQuestItems_.end(), it.second, it.first);
            anyDeferred = true;
        }
    }
    if (anyDeferred) {
        eventTipToast_ = "Bag full - reward held until space opens";
        noticeElapsed_ = 0.0f;
        eventTipTimer_ = 2.5f;
    }
    completedQuestHash_ = 0;
    cachedNpcBadgeStateHash_ = 0;
    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
}

void GameApp::dealDamageToMonster(Entity& attacker, Entity& m, const ActSkillData* skill, int /*skillLv*/) {
    if (!attacker.alive || attacker.hp <= 0 || !m.alive) return;
    resetOutOfCombatTimer();
    const bool isMagic = (skill && skill->isMagic);
    const int baseRoll = rollAttackBaseDamage(attacker, isMagic, rngSeed_);
    const int skillBase = skill ? (utilCalculate(skill->scaleOp, baseRoll, skill->scalePermille) + skill->flatBonus) : baseRoll;
    const uint16_t actId = skill ? skill->actId : attacker.activeSkillActId;
    const CombatResolveResult res = isMagic
        ? resolveMagicAttack(attacker, m, skillBase, actId, db_, rngSeed_)
        : resolvePhysicalAttack(attacker, m, skillBase, actId, db_, rngSeed_);

    if (res.outcome == CombatOutcome::Miss || res.outcome == CombatOutcome::Evade || res.outcome == CombatOutcome::PerfectEvade) {
        playCombatHitSound(attacker, entityHateSlot(attacker), actId, res.outcome);
        spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, 0, false, false, 0.8f, true, res.outcome);
        applyCombatSideEffects(attacker, m, res, true);
        return;
    }
    if (res.outcome == CombatOutcome::WeaponBlock) {
        playCombatHitSound(attacker, entityHateSlot(attacker), actId, res.outcome);
        spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, 0, false, false, 0.8f, false, CombatOutcome::WeaponBlock);
        applyCombatSideEffects(attacker, m, res, true);
        if (res.counterDamage > 0) {
            applyDamageToPartyMember(m, attacker, res.counterDamage, CombatOutcome::Normal);
        }
        return;
    }

    int totalDmg = res.damage + res.bonusProcDamage;
    const bool crit = (res.outcome == CombatOutcome::Critical);
    playCombatHitSound(attacker, entityHateSlot(attacker), actId, res.outcome);
    const int prevHp = m.hp;
    m.hp = std::max(0, m.hp - totalDmg);
    m.hitstunTimer = 0.14f;
    m.aggroed = true;
    addHateToMonster(m, attacker, totalDmg);
    float kx = m.pos.x - attacker.pos.x;
    float ky = m.pos.y - attacker.pos.y;
    float kd = std::sqrt(kx * kx + ky * ky);
    if (kd > 0.5f) {
        m.knockbackVel = {(kx / kd) * 65.0f, (ky / kd) * 65.0f};
    }
    if (crit) map_.triggerShake(0.16f, 2.5f);
    spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, totalDmg, crit, false, 0.85f, false, res.outcome);
    applyCombatSideEffects(attacker, m, res, true);
    if (res.reflectDamage > 0 && attacker.alive) {
        if (applyDamageToPartyMember(m, attacker, res.reflectDamage, CombatOutcome::Normal)) return;
    }
    if (checkMonsterLowHpTrigger(m, prevHp)) return;
    if (m.hp == 0) {
        handleMonsterKilled(attacker, m);
    }
}

void GameApp::grantExpToParty(uint32_t expGain) {
    // 1:1 CHAR_AddExperience @0x7d1b0 + CHAR_SetLevel @0x7861c
    if (expGain == 0u) return;
    const int maxLv = db_.maxCharacterLevel();
    std::array<bool, 3> leveledMember{};
    bool anyLeveled = false;
    int latestLv = 1;
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i] || !party_[i].alive || party_[i].hp <= 0) continue;
        Entity& p = party_[i];
        if (p.level >= maxLv) {
            p.level = maxLv;
            p.exp = 0;
            continue;
        }
        p.exp += expGain;
        while (p.level < maxLv) {
            const uint32_t req = nextExpForLevel(p.level, &db_);
            if (p.exp < req) break;
            p.exp -= req;
            p.level += 1;
            p.statPoints += (i == 0) ? 3 : 2;
            p.skillPoints += 1;
            leveledMember[static_cast<size_t>(i)] = true;
            anyLeveled = true;
            latestLv = p.level;
        }
        if (p.level >= maxLv) {
            p.level = maxLv;
            p.exp = 0;
        }
    }
    if (anyLeveled) {
        recomputePartyStats();
        for (int i = 0; i < 3; ++i) {
            if (!leveledMember[static_cast<size_t>(i)] || !partyPresent_[i] || !party_[i].alive) continue;
            party_[i].hp = party_[i].stats.maxHp;
            party_[i].mp = party_[i].stats.maxMp;
        }
        playSfxById(62); // Common_LevelUp (CHAR_AddExperience @0x7d258)
        eventTipToast_ = "Level Up! Lv." + std::to_string(latestLv);
        eventTipTimer_ = 2.5f;
    }
}

void GameApp::grantMonsterExpToParty(const Entity& mon) {
    // 1:1 PARTY_AddExperience @0x991ec + PARTY_AddExp @0x99140
    const int baseExp = db_.monsterBaseExp(mon.refId);
    int aliveCount = 0;
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i] && party_[i].alive && party_[i].hp > 0) ++aliveCount;
    }
    if (aliveCount <= 0) return;
    const int sharedExp = (baseExp * (120 - 20 * aliveCount)) / 100;
    const int maxLv = db_.maxCharacterLevel();
    std::array<bool, 3> leveledMember{};
    bool anyLeveled = false;
    int latestLv = 1;
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i] || !party_[i].alive || party_[i].hp <= 0) continue;
        Entity& p = party_[i];
        if (p.level >= maxLv) { p.level = maxLv; p.exp = 0; continue; }
        const int diffFactor = 10 + mon.level - p.level;
        if (diffFactor <= 0) continue;
        int gain = (sharedExp * diffFactor) / 10;
        const int expBonusPct = p.getAttr(86);
        if (expBonusPct > 0) gain = (gain * (100 + expBonusPct)) / 100;
        if (gain <= 0) continue;
        p.exp += static_cast<uint32_t>(gain);
        while (p.level < maxLv) {
            const uint32_t req = nextExpForLevel(p.level, &db_);
            if (p.exp < req) break;
            p.exp -= req;
            p.level += 1;
            p.statPoints += (i == 0) ? 3 : 2;
            p.skillPoints += 1;
            leveledMember[static_cast<size_t>(i)] = true;
            anyLeveled = true;
            latestLv = p.level;
        }
        if (p.level >= maxLv) { p.level = maxLv; p.exp = 0; }
    }
    if (anyLeveled) {
        recomputePartyStats();
        for (int i = 0; i < 3; ++i) {
            if (!leveledMember[static_cast<size_t>(i)] || !partyPresent_[i] || !party_[i].alive) continue;
            party_[i].hp = party_[i].stats.maxHp;
            party_[i].mp = party_[i].stats.maxMp;
        }
        playSfxById(62);
        eventTipToast_ = "Level Up! Lv." + std::to_string(latestLv);
        eventTipTimer_ = 2.5f;
    }
}

Entity* GameApp::findActivePartyByRefId(uint16_t npcRefId) {
    for (int i = 1; i < 3; ++i) {
        if (partyPresent_[i] && party_[i].refId == npcRefId) return &party_[i];
    }
    return nullptr;
}

void GameApp::dedupePartyNpcs() {
    npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(), [this](const Entity& n) {
        return findActivePartyByRefId(n.refId) != nullptr ||
               (party_[0].refId != 0 && n.refId == party_[0].refId);
    }), npcs_.end());
}

// Reuse short routes. A search is needed only for blocked segments, never
// for the joystick. All edges use the same foot box as normal walking.
Vec2 GameApp::navigate(Entity& actor, Vec2 goal, float distance) {
    const Vec2 start=actor.pos;
    auto& path=actor.route;
    const auto& grid=map_.collision();
    auto sq=[](Vec2 a,Vec2 b){return (a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y);};
    auto clear=[&](Vec2 a,Vec2 b){
        return grid.clearWalkSegment(a,b) && clearOfSolidNpcs(a,b,&actor);
    };
    if (distance<=0 || sq(start,goal)<.001f) return start;
    if (!phoneUi_) {
        const float k=distance/std::sqrt(sq(start,goal));
        return grid.moveWithSlide(start,{(goal.x-start.x)*k,(goal.y-start.y)*k});
    }
    if (sq(goal,path.goal)>24*24 || (path.unreachable && sq(goal,path.goal)>8*8)) path={};
    if (path.cursor>=path.count && animTime_>=path.retry) {
        path={};
        path.goal=goal;
        path.retry=animTime_+.16f;
        if (!clear(start,goal)) {
            constexpr int side=27, center=side*side/2;
            std::array<int,side*side> parent,queue;
            parent.fill(-1);
            parent[center]=center;
            queue[0]=center;
            auto point=[&](int idx) {
                if (idx==center) return start;
                return Vec2{(std::floor(start.x/16)+idx%side-side/2)*16+8,
                            (std::floor(start.y/16)+idx/side-side/2)*16+8};
            };
            int end=-1,tail=1;
            for (int head=0;head<tail && head<400;++head) {
                const int u=queue[head];
                const auto p=point(u);
                if (u!=center && sq(p,goal)<48*48 && clear(p,goal)) { end=u; break; }
                for (int k:{-1,1,-side,side}) {
                    const int v=u+k;
                    if (v<0 || v>=side*side || std::abs(v%side-u%side)>1 ||
                        parent[v]!=-1 || !clear(p,point(v))) continue;
                    parent[v]=u;
                    queue[tail++]=v;
                }
            }
            if (end<0) {
                path.unreachable=true;
                path.retry=animTime_+.65f;
                return start;
            }
            int n=0;
            for(int v=end;v!=center;v=parent[v]) queue[n++]=v;
            while(n && path.count<int(path.steps.size())) path.steps[path.count++]=point(queue[--n]);
        }
    }
    if (path.unreachable) return start;
    const bool detour=path.cursor<path.count;
    const Vec2 p=detour?path.steps[path.cursor]:goal;
    const float len=std::sqrt(sq(start,p));
    const float k=std::min(1.f,distance/std::max(.001f,len));
    Vec2 next{start.x+(p.x-start.x)*k,start.y+(p.y-start.y)*k};
    if (!clear(start,next)) { path={}; return start; }
    if (detour && len<=distance) { ++path.cursor; path.retry=0; }
    return next;
}

bool GameApp::clearOfSolidNpcs(Vec2 a, Vec2 b, const Entity* actor) const {
    if (npcs_.empty()) return true;
    const int n=1+int(std::hypot(b.x-a.x,b.y-a.y)/8);
    Vec2 prev=a;
    for (int j=1;j<=n;++j) {
        Vec2 p{a.x+(b.x-a.x)*j/n,a.y+(b.y-a.y)*j/n};
        if (isBlockedBySolidNpc(prev,p,actor)) return false;
        prev=p;
    }
    return true;
}

bool GameApp::clearAttackLine(const Entity& actor, Vec2 goal, bool ranged) const {
    const auto& grid=map_.collision();
    if (!grid.hasLineOfSight(actor.pos,goal)) return false;
    if (!phoneUi_) return true;
    return (ranged || grid.clearWalkSegment(actor.pos,goal)) && clearOfSolidNpcs(actor.pos,goal,&actor);
}

bool GameApp::isBlockedBySolidNpc(Vec2 from, Vec2 to, const Entity* ignoreSelf) const {
    // 1:1 CHARSYSTEM_GetCharacterBlock @0x76234 (anti-entrapment: block only if overlap grows)
    auto interArea = [](float l1, float t1, float r1, float b1,
                        float l2, float t2, float r2, float b2) -> float {
        const float ox = std::max(0.0f, std::min(r1, r2) - std::max(l1, l2));
        const float oy = std::max(0.0f, std::min(b1, b2) - std::max(t1, t2));
        return ox * oy;
    };
    constexpr float kHalf = 6.0f;
    for (const auto& n : npcs_) {
        if (!n.alive || &n == ignoreSelf) continue;
        const NpcDataInfo ni = db_.npcInfo(n.refId);
        // Only solid map objects (displayType == 0: Frost Wind barriers, Dungeon/Forest Blocks, chests, altars)
        if (ni.displayType != 0) continue;
        AreaBox ab{};
        db_.lookupAnimAreaBox(ni.displayType, ni.animTypeId, ab);
        const float nl = n.pos.x - static_cast<float>(ab.left);
        const float nr = n.pos.x + static_cast<float>(ab.right);
        const float nt = n.pos.y - static_cast<float>(ab.top);
        const float nb = n.pos.y + static_cast<float>(ab.bottom);
        const float before = interArea(from.x - kHalf, from.y - kHalf, from.x + kHalf, from.y + kHalf, nl, nt, nr, nb);
        const float after  = interArea(to.x - kHalf, to.y - kHalf, to.x + kHalf, to.y + kHalf, nl, nt, nr, nb);
        if (after > before) return true;
    }
    return false;
}

std::string GameApp::formatQuestCollectProgress(uint16_t itemId) const {
    for (const auto& aq : quests_.active) {
        QuestMetaInfo qm = db_.questMeta(aq.questId);
        if (qm.completeType != 1 && qm.completeType != 2) continue;
        for (const auto& obj : qm.objectives) {
            if (obj.targetId == itemId && obj.requiredCount > 0) {
                const int cnt = std::min<int>(inventory_.itemCount(itemId), static_cast<int>(obj.requiredCount));
                return " (" + std::to_string(cnt) + "/" + std::to_string(obj.requiredCount) + ")";
            }
        }
    }
    return {};
}

void GameApp::handleMonsterKilled(Entity& attacker, Entity& m) {
    (void)attacker;
    if (!m.alive && m.state == CharState::Dead) return;
    {
        m.alive = false;
        m.state = CharState::Dead;
        m.clearHate();
        defeatedEventMonsters_.insert(m.refId);
        if (m.isBoss) queueCheckpoint();
        if (audio_ && sfxVolume_ > 0) {
            MonsterDataInfo msi = db_.monsterStats(m.refId);
            if (msi.sfxDeath > 0) {
                std::string sfx = db_.sfxFilename(static_cast<int16_t>(msi.sfxDeath));
                if (!sfx.empty()) audio_->playSfx(sfx);
            }
        }
        // Phase 13B #8: 1:1 PARTY_AddExperience / PARTY_AddExp (replaces buggy EXPRESSBASE[22])
        grantMonsterExpToParty(m);
        bool qReady = quests_.onMonsterKilled(m.refId, db_);
        if (const auto* change = quests_.objectChange(m.refId, true, db_)) {
            m.canAutoRespawn = false;
            const uint16_t npc = change[4] | (change[5] << 8);
            // Only expose the wounded target until collected or the map unloads.
            Entity target{};
            target.refId = npc;
            target.id = 0x40000000u | m.id;
            target.kind = EntityKind::Npc;
            target.faction = 2u;
            target.name = db_.npcName(npc);
            target.pos = target.prevPos = m.pos;
            target.alive = true;
            target.persistentActionPose = 5; // wounded/kneeling visual cue
            auto existing = std::find_if(npcs_.begin(), npcs_.end(),
                [&](const Entity& e) { return e.id == target.id; });
            if (existing == npcs_.end()) npcs_.push_back(std::move(target));
            else *existing = std::move(target);
            // Phase 13C #12: Show QUESTOBJECTCHANGEBASE msg1 (+7..+8) & refresh overhead badge
            const uint16_t msg1Id = static_cast<uint16_t>(change[7] | (change[8] << 8));
            if (msg1Id != 0) {
                std::string m1 = db_.textString(msg1Id);
                if (!m1.empty()) groundLoot_.pushPickupMsg(m1);
            }
            cachedNpcBadgeStateHash_ = 0;
        } else {
            // A quest transformation already shows a replacement NPC.
            scheduleAreaRespawn(m);
            m.defeatedAt = animTime_;
        }
        // Phase 13B #17: 1:1 CHARSYSTEM_DropItem via T71 DROPINFOBASE (gold drops on ground!)
        if ((m.monFlags & 0x10u) == 0u) {
            int itemChanceBonus = 0;
            for (int i = 0; i < 3; ++i) {
                if (partyPresent_[i] && party_[i].alive) itemChanceBonus += party_[i].getAttr(27);
            }
            std::vector<MonsterDropRoll> rolls;
            const MonsterDataInfo ms = db_.monsterStats(m.refId);
            db_.rollMonsterDrops(m.refId, static_cast<uint8_t>(m.level), ms.grade, itemChanceBonus, rolls);
            for (const auto& rl : rolls) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                const float ox = static_cast<float>(static_cast<int>(rngSeed_ & 15u) - 8);
                const float oy = static_cast<float>(static_cast<int>((rngSeed_ >> 4) & 7u) - 4);
                const Vec2 dropPos = map_.collision().findNearestWalkable({m.pos.x + ox, m.pos.y + oy});
                if (rl.isGold) groundLoot_.spawnGoldDrop(rl.goldAmount, dropPos);
                else groundLoot_.spawnDrop(rl.itemId, rl.count, dropPos, true);
            }
        }
        auto dropTbl = db_.monsterDropTable(m.refId);
        for (const auto& dr : dropTbl) {
            if (!dr.isQuestDrop) continue;
            bool needed = false;
            for (const auto& aq : quests_.active) {
                if (aq.complete) continue;
                QuestMetaInfo qm = db_.questMeta(aq.questId);
                for (const auto& obj : qm.objectives) {
                    if ((qm.completeType == 1 || qm.completeType == 2) &&
                        obj.targetId == dr.itemId && inventory_.itemCount(dr.itemId) < obj.requiredCount) {
                        needed = true;
                        break;
                    }
                }
                if (needed) break;
            }
            if (!needed) continue;
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            if ((rngSeed_ % 100u) < dr.chancePct) {
                const float ox = static_cast<float>(static_cast<int>(rngSeed_ & 15u) - 8);
                const float oy = static_cast<float>(static_cast<int>((rngSeed_ >> 4) & 7u) - 4);
                const Vec2 dropPos = map_.collision().findNearestWalkable({m.pos.x + ox, m.pos.y + oy});
                groundLoot_.spawnDrop(dr.itemId, 1, dropPos, true);
            }
        }
        if (qReady) {
            eventTipToast_ = "Quest objective complete!";
            eventTipTimer_ = 3.0f;
        }
        Entity& hero = party_[activePartyIdx_];
        auto cb = makeEventCallbacks();
        EventTriggerContext kctx{};
        kctx.mapId = map_.mapId();
        kctx.heroTileX = static_cast<int>(std::floor(hero.pos.x / 16.0f));
        kctx.heroTileY = static_cast<int>(std::floor(hero.pos.y / 16.0f));
        kctx.triggerReason = 6;
        kctx.objectType = 1;
        kctx.objectId = m.refId;
        if (events_.checkAndTriggerEvents(db_, kctx, cb)) {
            if (events_.active) mode_ = AppMode::Cutscene;
        } else {
            kctx.triggerReason = 4;
            if (events_.checkAndTriggerEvents(db_, kctx, cb)) {
                if (events_.active) mode_ = AppMode::Cutscene;
            } else if (qReady) {
                kctx.triggerReason = 0;
                if (events_.checkAndTriggerEvents(db_, kctx, cb)) {
                    if (events_.active) mode_ = AppMode::Cutscene;
                }
            }
        }
    }
}

// CHAR_GetAnimationFrame scales attack delay by attr 30 in per mille.
// Keep the port's minimum interval and the separate ally base cadence.
static float basicDelay(const Entity& actor,float base) {
    const float factor=1.f-actor.getAttr(30)/1000.f;
    return std::max(.32f,base*factor);
}

static float basicReach(bool phone,bool ranged) {
    return ranged ? 96.f : (phone ? 56.f : 48.f);
}

bool GameApp::triggerAttack(bool buttonPress) {
    Entity& hero = party_[activePartyIdx_];
    if (!hero.alive || hero.hp <= 0 || hero.atkCooldown > 0.0f || hero.state == CharState::SkillChannel ||
        hero.state == CharState::SkillCast) return false;
    resetOutOfCombatTimer();
    uint8_t atkAct = db_.basicAttackActId(hero.classId, inventory_.equipped[activePartyIdx_][6]);
    ActSkillData basicMeta = db_.actSkillMeta(atkAct, 1);
    const bool isRanged = basicMeta.isProjectile || hero.classId == 3 || hero.classId == 4 || hero.classId == 5;
    // Phase 13B #11: Range from ACTDATABASE + LOS wall check
    const float atkRange = basicReach(phoneUi_,isRanged);

    Entity* best = nullptr;
    const bool manual=phoneUi_ && (buttonPress || !autoBattleEnabled_);
    if (manual) {
        lockedTargetMonsterId_=0;
        float nearest=atkRange*atkRange;
        for (auto& m:monsters_) {
            if (!m.alive || !hero.isHostileTo(m)) continue;
            if (isUnprovokedPassive(m) && manualPassiveId_ && manualPassiveId_!=m.id) continue;
            const float dx=m.pos.x-hero.pos.x,dy=m.pos.y-hero.pos.y;
            if (dx*dx+dy*dy>nearest || !clearAttackLine(hero,m.pos,isRanged)) continue;
            nearest=dx*dx+dy*dy;
            best=&m;
        }
        // A held press cannot pull a passive that enters range later.
        if (!manualPassiveId_) manualPassiveId_=best ? best->id : UINT32_MAX;
        if (!best) return false;
    } else if (lockedTargetMonsterId_ != 0) {
        for (auto& m : monsters_) {
            if (!m.alive || !hero.isHostileTo(m) || m.id != lockedTargetMonsterId_ ||
                (phoneUi_ && isUnprovokedPassive(m))) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            if (dx * dx + dy * dy <= 165.0f * 165.0f &&
                clearAttackLine(hero,m.pos,isRanged)) { best = &m; break; }
        }
    }
    if (!best) {
        float bestScore = 1e9f;
        for (auto& m : monsters_) {
            if (!m.alive || !hero.isHostileTo(m)) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq > 165.0f * 165.0f || (phoneUi_ && isUnprovokedPassive(m))) continue;
            if (!clearAttackLine(hero,m.pos,isRanged)) continue;
            bool inFront = (hero.facing == 0 && dy >= -6.0f) || (hero.facing == 2 && dy <= 6.0f) ||
                           (hero.facing == 1 && dx <= 6.0f) || (hero.facing == 3 && dx >= -6.0f);
            float score = dSq - (inFront ? 225.0f : 0.0f);
            if (score < bestScore) { bestScore = score; best = &m; }
        }
    }
    if (best) {
        lockedTargetMonsterId_ = best->id;
        float dx = best->pos.x - hero.pos.x;
        float dy = best->pos.y - hero.pos.y;
        if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
        else hero.facing = (dy < 0.0f) ? 2 : 0;
        if (dx * dx + dy * dy > atkRange * atkRange ||
            (phoneUi_ && !isRanged && !map_.collision().clearWalkSegment(hero.pos,best->pos))) {
            return false; // Target locked; auto-engage in tick() walks closer
        }
    }

    bool isDoubleAtk = false;
    if (!isRanged && db_.isDoubleAttackReady(hero.classId, inventory_.equipped[activePartyIdx_][7])) {
        const int dblPermille = std::clamp<int>(hero.getAttr(41), 0, 950);
        if (dblPermille > 0) {
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            if (static_cast<int>(rngSeed_ % 1000u) < dblPermille) {
                atkAct = 11;
                isDoubleAtk = true;
            }
        }
    }
    AnimTypeInfo ai{};
    uint8_t effAct = atkAct;
    resolvePartyAnimParams(activePartyIdx_, atkAct, ai, effAct);
    static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
    const RawSpritePack* ap = ai.valid ? sprites_.packById(ai.packId) : nullptr;
    uint32_t fc = (ai.valid && ap) ? ap->animationFrameCount(
        static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 3u;
    if (fc == 0) fc = 3u;
    const float animDur = std::max(0.24f, static_cast<float>(fc) / 14.0f);
    const int wDelay = db_.weaponAttackDelay(inventory_.equipped[activePartyIdx_][6]);
    hero.atkCooldown = basicDelay(hero,static_cast<float>(wDelay)/15.f);
    hero.attackAnimTimer = animDur;
    hero.state = CharState::Attack;
    hero.activeSkillActId = atkAct;
    hero.stateTimer = animDur;
    hero.animTimer = 0.0f;
    if (!best) return false;
    pendingStrike_ = {true, activePartyIdx_, best->id, atkAct, 1, false, isDoubleAtk, animDur * 0.35f};
    return true;
}

int GameApp::entityHateSlot(const Entity& e) const {
    if (e.isSummon) return 3;
    for (int i = 0; i < 3; ++i) {
        if (&e == &party_[static_cast<size_t>(i)] || (e.id != 0 && e.id == party_[static_cast<size_t>(i)].id)) {
            return i;
        }
    }
    return -1;
}

void GameApp::addHateToMonster(Entity& m, const Entity& source, int32_t rawAmount) {
    // 1:1 HATESYSTEM_Add @0x8b218
    const int slot = entityHateSlot(source);
    if (slot < 0 || rawAmount <= 0 || !m.alive) return;
    int32_t mult = source.getAttr(78);
    if (mult <= 0) mult = 1000;
    const int64_t delta = (static_cast<int64_t>(rawAmount) * mult) / 1000;
    m.hateTable[static_cast<size_t>(slot)] = static_cast<int32_t>(
        std::min<int64_t>(100000000LL, static_cast<int64_t>(m.hateTable[static_cast<size_t>(slot)]) + std::max<int64_t>(1, delta)));
}

void GameApp::addHealHateToCombatMonsters(const Entity& healer, int healedAmount) {
    if (healedAmount <= 0) return;
    const int32_t raw = std::max(1, (healedAmount * 50) / 100);
    for (auto& m : monsters_) {
        if (m.alive && m.aggroed) addHateToMonster(m, healer, raw);
    }
}

void GameApp::decayMonsterHate() {
    // 1:1 HATESYSTEM_Process @0x8b31c (called every 3.0s inside regen timer block)
    for (auto& m : monsters_) {
        if (!m.alive) continue;
        const float r2 = m.aggroRangePx * m.aggroRangePx;
        for (int slot = 0; slot < 4; ++slot) {
            int32_t& h = m.hateTable[static_cast<size_t>(slot)];
            if (h <= 0) continue;
            const Entity* pe = (slot < 3)
                ? (partyPresent_[static_cast<size_t>(slot)] ? &party_[static_cast<size_t>(slot)] : nullptr)
                : (summonActive_ ? &summon_ : nullptr);
            if (!pe || !pe->alive || pe->isStealthed()) { h = 0; continue; }
            const float dx = pe->pos.x - m.pos.x;
            const float dy = pe->pos.y - m.pos.y;
            if (dx * dx + dy * dy > r2) {
                h = std::max<int32_t>(0, (h >> 1) - 10);
            }
        }
    }
}

Entity* GameApp::selectMonsterTarget(const Entity& m, float& outDistSq) {
    // Passive or friendly/neutral monsters (CHAR_IsHostile @0x79d98) ignore proximity.
    if (m.faction != 1u || isUnprovokedPassive(m)) {
        outDistSq = 1e9f;
        return nullptr;
    }
    // 1:1 HATESYSTEM_GetMaxHateSlot @0x8b374 with 110% switch hysteresis to avoid ping-pong
    Entity* bestHate = nullptr;
    int32_t maxHate = 0;
    float bestHateD2 = 1e9f;
    int32_t curTargetHate = 0;
    Entity* curTargetPtr = nullptr;
    float curTargetD2 = 1e9f;
    Entity* nearest = nullptr;
    float nearestD2 = 1e9f;
    for (int slot = 0; slot < 4; ++slot) {
        Entity* pe = (slot < 3)
            ? (partyPresent_[static_cast<size_t>(slot)] ? &party_[static_cast<size_t>(slot)] : nullptr)
            : (summonActive_ ? &summon_ : nullptr);
        if (!pe || !pe->alive || pe->isStealthed() || pe->hasState(11) || !m.isHostileTo(*pe)) continue;
        const float dx = pe->pos.x - m.pos.x;
        const float dy = pe->pos.y - m.pos.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < nearestD2) { nearestD2 = d2; nearest = pe; }
        const int32_t h = m.hateTable[static_cast<size_t>(slot)];
        if (m.targetId != 0 && pe->id == m.targetId) {
            curTargetPtr = pe;
            curTargetHate = h;
            curTargetD2 = d2;
        }
        if (h > maxHate) { maxHate = h; bestHate = pe; bestHateD2 = d2; }
    }
    if (bestHate) {
        if (curTargetPtr && curTargetPtr != bestHate && curTargetHate > 0 &&
            maxHate * 10 <= curTargetHate * 11) {
            outDistSq = curTargetD2;
            return curTargetPtr;
        }
        outDistSq = bestHateD2;
        return bestHate;
    }
    outDistSq = nearestD2;
    return nearest;
}

bool GameApp::summonGolem(Entity& caster, int casterPartyIdx, int skillLv) {
    // 1:1 CHAR_Act_Summon @0x7cacc
    dismissSummon();
    const int lv = std::max(1, skillLv);
    const uint16_t monId = (lv > 15) ? 325 : (lv > 12) ? 324 : (lv > 8) ? 323 : (lv >= 5) ? 322 : 321;
    summon_ = {};
    summon_.id = nextEntityId_++;
    summon_.kind = EntityKind::Ally;
    summon_.faction = 0;
    summon_.refId = monId;
    summon_.name = "Summoned Golem";
    summon_.level = caster.level;
    summon_.isSummon = true;
    summon_.summonOwnerPartyIdx = static_cast<uint8_t>(std::clamp(casterPartyIdx, 0, 2));
    summon_.summonRemainSec = 30.0f + 2.0f * static_cast<float>(lv);
    summon_.alive = true;
    summon_.state = CharState::Idle;
    summon_.facing = caster.facing;
    summon_.moveSpeedPx = 68.0f;
    summon_.atkDelaySec = 1.1f;
    const Vec2 dir = (caster.facing == 1) ? Vec2{-1.0f, 0.0f} : (caster.facing == 3 ? Vec2{1.0f, 0.0f} : (caster.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
    summon_.pos = map_.collision().moveWithSlide(caster.pos, {dir.x * 28.0f, dir.y * 28.0f});
    summon_.prevPos = summon_.pos;
    applySummonMasterAttrs(summon_, caster, db_);
    summon_.hp = summon_.stats.maxHp;
    summon_.mp = summon_.stats.maxMp;
    summonActive_ = true;
    spawnEffectById(summon_.pos, 29, false);
    return true;
}

void GameApp::dismissSummon() {
    if (!summonActive_) return;
    summonActive_ = false;
    summon_.alive = false;
    summon_.hp = 0;
    summon_.buffs.clear();
    for (auto& m : monsters_) m.hateTable[3] = 0;
}

void GameApp::explodeGolem(Entity& caster, int skillLv) {
    // 1:1 CHAR_Act_SummonBomb @0x7e1d8
    if (!hasSummon()) return;
    const Vec2 bombPos = summon_.pos;
    const int lv = std::max(1, skillLv);
    const int baseDmg = std::max(10, (summon_.stats.maxHp * (3 * lv)) / 100);
    const float stunSec = static_cast<float>(2 + lv / 5);
    std::array<uint32_t, 8> hitIds{};
    int hitCnt = 0;
    constexpr float kBombR2 = 112.0f * 112.0f;
    for (const auto& m : monsters_) {
        if (!m.alive || !caster.isHostileTo(m) || hitCnt >= 8) continue;
        const float dx = m.pos.x - bombPos.x;
        const float dy = m.pos.y - bombPos.y;
        if (dx * dx + dy * dy <= kBombR2) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
    }
    for (int i = 0; i < hitCnt; ++i) {
        for (auto& m : monsters_) {
            if (m.id != hitIds[static_cast<size_t>(i)] || !m.alive) continue;
            const CombatResolveResult res = resolveMagicAttack(caster, m, baseDmg, 101, db_, rngSeed_);
            const int totalDmg = res.damage + res.bonusProcDamage;
            const int prevHp = m.hp;
            m.hp = std::max(0, m.hp - totalDmg);
            m.hitstunTimer = 0.14f;
            m.aggroed = true;
            addHateToMonster(m, caster, totalDmg);
            spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, totalDmg, res.outcome == CombatOutcome::Critical, false, 0.85f, false, res.outcome);
            applyCombatSideEffects(caster, m, res, true);
            if (checkMonsterLowHpTrigger(m, prevHp)) break;
            if (m.alive) applyCharStateToEntity(caster, m, 3u, stunSec, 1000, true);
            if (m.hp == 0) handleMonsterKilled(caster, m);
            break;
        }
    }
    applyBuffToEntity(caster, 61, static_cast<uint8_t>(lv));
    recomputePartyStats();
    spawnEffectById(bombPos, 87, false);
    map_.triggerShake(0.24f, 3.5f);
    dismissSummon();
}

void GameApp::updateSummon(float dt) {
    if (!summonActive_) return;
    summon_.summonRemainSec -= dt;
    if (!summon_.alive || summon_.hp <= 0 || summon_.summonRemainSec <= 0.0f) {
        dismissSummon();
        return;
    }
    summon_.prevPos = summon_.pos;
    if (summon_.atkCooldown > 0.0f) summon_.atkCooldown = std::max(0.0f, summon_.atkCooldown - dt);
    if (summon_.attackAnimTimer > 0.0f) summon_.attackAnimTimer = std::max(0.0f, summon_.attackAnimTimer - dt);
    if (summon_.hitstunTimer > 0.0f) summon_.hitstunTimer = std::max(0.0f, summon_.hitstunTimer - dt);
    if (summon_.invulnTimer > 0.0f) summon_.invulnTimer = std::max(0.0f, summon_.invulnTimer - dt);
    if (summon_.stunTimer > 0.0f) summon_.stunTimer = std::max(0.0f, summon_.stunTimer - dt);

    bool expiredBuff = false;
    for (auto& b : summon_.buffs) {
        b.remainingSec -= dt;
        if (b.remainingSec <= 0.0f) expiredBuff = true;
    }
    if (expiredBuff) {
        summon_.buffs.erase(std::remove_if(summon_.buffs.begin(), summon_.buffs.end(),
                                           [](const ActiveBuff& b) { return b.remainingSec <= 0.0f; }),
                            summon_.buffs.end());
        applySummonMasterAttrs(summon_, party_[std::min<int>(summon_.summonOwnerPartyIdx, 2)], db_);
    }
    tickEntityStatesAndDots(summon_, dt, false);
    if (!summonActive_ || !summon_.alive) return;

    const Entity& owner = party_[std::min<int>(summon_.summonOwnerPartyIdx, 2)];
    if (!summon_.isImmobilized() && summon_.hitstunTimer <= 0.0f) {
        Entity* target = nullptr;
        float bestD2 = 150.0f * 150.0f;
        for (auto& m : monsters_) {
            if (!m.alive || !owner.isHostileTo(m) || isUnprovokedPassive(m)) continue;
            const float dx = m.pos.x - owner.pos.x;
            const float dy = m.pos.y - owner.pos.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestD2) { bestD2 = d2; target = &m; }
        }
        if (target) {
            const float dx = target->pos.x - summon_.pos.x;
            const float dy = target->pos.y - summon_.pos.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 > 34.0f * 34.0f) {
                const float d = std::sqrt(d2);
                summon_.pos = map_.collision().moveWithSlide(summon_.pos, {(dx / d) * summon_.moveSpeedPx * dt, (dy / d) * summon_.moveSpeedPx * dt});
                summon_.facing = (std::abs(dx) > std::abs(dy)) ? ((dx < 0.0f) ? 1 : 3) : ((dy < 0.0f) ? 2 : 0);
            } else if (summon_.atkCooldown <= 0.0f) {
                summon_.atkCooldown = summon_.atkDelaySec;
                summon_.attackAnimTimer = 0.28f;
                summon_.state = CharState::Attack;
                summon_.stateTimer = 0.28f;
                summon_.animTimer = 0.0f;
                dealDamageToMonster(summon_, *target, nullptr, 1);
            }
        } else {
            const float dx = owner.pos.x - summon_.pos.x;
            const float dy = owner.pos.y - summon_.pos.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 > 38.0f * 38.0f) {
                const float d = std::sqrt(d2);
                summon_.pos = map_.collision().moveWithSlide(summon_.pos, {(dx / d) * summon_.moveSpeedPx * dt, (dy / d) * summon_.moveSpeedPx * dt});
                summon_.facing = (std::abs(dx) > std::abs(dy)) ? ((dx < 0.0f) ? 1 : 3) : ((dy < 0.0f) ? 2 : 0);
            }
        }
    }
    const float mdx = summon_.pos.x - summon_.prevPos.x;
    const float mdy = summon_.pos.y - summon_.prevPos.y;
    summon_.isMoving = (mdx * mdx + mdy * mdy) > (0.08f * 0.08f);
    summon_.animTimer += dt;
}

bool GameApp::openShop(uint16_t npcId, bool isStall) {
    const int mapLv = std::max<int>(1, static_cast<int>(db_.mapInfo(static_cast<uint16_t>(map_.mapId())).field5));
    if (!shop_.open(npcId, isStall, db_, party_[activePartyIdx_].level, mapLv, &rngSeed_)) {
        eventTipToast_ = shop_.statusMessage().empty() ? "Shop unavailable" : shop_.statusMessage();
        eventTipTimer_ = 1.6f;
        return false;
    }
    mode_ = AppMode::Shop;
    return true;
}

bool GameApp::openStorage(uint16_t npcId) {
    shop_.openStorage(npcId);
    mode_ = AppMode::Shop;
    return true;
}

bool GameApp::restAtInn() {
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        party_[i].alive = true;
        party_[i].state = CharState::Idle;
        party_[i].hp = party_[i].stats.maxHp;
        party_[i].mp = party_[i].stats.maxMp;
        if (i >= 1) {
            groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(i));
        }
    }
    eventTipToast_ = "Rested at Inn! HP/MP restored.";
    eventTipTimer_ = 2.0f;
    return true;
}

bool GameApp::openWorldMap() {
    if (prologueBlockActive_ || eventCombatActive_) {
        eventTipToast_ = "Cannot open World Map during story event";
        eventTipTimer_ = 1.6f;
        return false;
    }
    worldMapFocusNode_ = db_.worldMapNodeForMap(map_.mapId());
    if (map_.mapId() >= 0 && map_.mapId() < 256) worldMapVisited_[static_cast<size_t>(map_.mapId())] = 1;
    mode_ = AppMode::WorldMap;
    return true;
}

bool GameApp::storyAllowsTravel(int destMapId) const {
    // Q11 routes the party east. Events 17 and 18 move then lift the cave
    // barriers (NPCs 67..70). A visited bit from an older save is insufficient.
    if (destMapId < 11 || destMapId > 16) return true;
    if (quests_.isCompleted(11)) return true;
    if (!quests_.isActive(11)) return false;
    return destMapId == 11 || (quests_.isCompleted(17) && quests_.isCompleted(18));
}

#include "quest_guide.inl"

bool GameApp::isMapVisited(int mapId) const {
    return (mapId >= 0 && mapId < 256 && worldMapVisited_[static_cast<size_t>(mapId)] != 0);
}

bool GameApp::openMixture() {
    if (!mixture_.open(db_)) {
        eventTipToast_ = mixture_.statusMessage().empty() ? "Fusion unavailable" : mixture_.statusMessage();
        eventTipTimer_ = 1.6f;
        return false;
    }
    mode_ = AppMode::Mixture;
    return true;
}

bool GameApp::recruitMercenaryFromBag(int bagIdx) {
    if (bagIdx < 0 || static_cast<size_t>(bagIdx) >= inventory_.bag.size()) return false;
    if (mercenaries_.isWaitRoomFull()) {
        eventTipToast_ = "Mercenary wait room full (15/15)";
        eventTipTimer_ = 2.0f;
        return false;
    }
    const ItemStack soul = inventory_.bag[static_cast<size_t>(bagIdx)];
    const int heroLv = party_[activePartyIdx_].level;
    const int slotIdx = mercenaries_.recruitFromSoul(soul, heroLv, db_, rngSeed_);
    if (slotIdx < 0) {
        eventTipToast_ = "Failed to recruit mercenary";
        eventTipTimer_ = 1.8f;
        return false;
    }
    inventory_.removeBagIndex(bagIdx, 1);
    quests_.onItemChanged(soul.itemId, inventory_.itemCount(soul.itemId), db_, events_.completedEvents);
    // Quest 12 requires successful recruitment, and has no destination map.
    if (quests_.isActive(12)) quests_.completeQuestFlag(12);
    const std::string mName = mercenaries_.reserveSlots()[static_cast<size_t>(slotIdx)].entity.name;
    eventTipToast_ = "Recruited " + mName + "!";
    eventTipTimer_ = 2.2f;
    return true;
}

bool GameApp::swapReserveMercenary(int reserveIdx, int partySlot1or2) {
    if (reserveIdx < 0 || static_cast<size_t>(reserveIdx) >= MercenaryManager::kMaxReserveSlots ||
        !mercenaries_.reserveSlots()[static_cast<size_t>(reserveIdx)].occupied ||
        partySlot1or2 < 1 || partySlot1or2 > 2) return false;
    const bool changesLeader = partySlot1or2 == activePartyIdx_;
    if (changesLeader) party_[partySlot1or2].storedShortcuts = inventory_.shortcuts;
    if (!mercenaries_.swapWithParty(reserveIdx, partySlot1or2, party_, partyPresent_, inventory_, db_)) {
        if (changesLeader) party_[partySlot1or2].storedShortcuts = {};
        return false;
    }
    // Projectiles and grave markers refer to slots, not character IDs.
    cancelPartyAttacks(partySlot1or2);
    groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(partySlot1or2));
    if (changesLeader) {
        inventory_.shortcuts = party_[partySlot1or2].storedShortcuts;
        party_[partySlot1or2].storedShortcuts = {};
    }
    recomputePartyStats();
    if (mode_ == AppMode::PauseMenu && pauseTab_ == 3) {
        pauseMercPickerOpen_ = false;
        setMenuCharIdx(partySlot1or2);
    }
    eventTipToast_ = "Swapped " + party_[partySlot1or2].name + " into party";
    eventTipTimer_ = 1.8f;
    return true;
}

bool GameApp::reviveNearestTombstone() {
    const Entity& hero = party_[activePartyIdx_];
    for (int pi = 1; pi < 3; ++pi) {
        if (!partyPresent_[pi] || party_[pi].alive) continue;
        Vec2 tbPos{};
        if (!groundLoot_.findDeadMercenary(map_.mapId(), static_cast<int8_t>(pi), tbPos)) continue;
        const float dx = tbPos.x - hero.pos.x;
        const float dy = tbPos.y - hero.pos.y;
        if (dx * dx + dy * dy > 28.0f * 28.0f) continue;
        uint16_t usedScroll = 0;
        for (uint16_t sid : {static_cast<uint16_t>(347u), static_cast<uint16_t>(647u), kResurrectionScrollItemId}) {
            if (inventory_.itemCount(sid) > 0 && inventory_.removeItem(sid, 1)) {
                usedScroll = sid;
                break;
            }
        }
        if (usedScroll == 0) {
            eventTipToast_ = "Need Resurrection Scroll";
            eventTipTimer_ = 1.8f;
            return false;
        }
        quests_.onItemChanged(usedScroll, inventory_.itemCount(usedScroll), db_, events_.completedEvents);
        const int pct = (usedScroll == 347u) ? 10 : 100;
        party_[pi].buffs.clear();
        party_[pi].stateTimers.fill(0.0f);
        party_[pi].stunTimer = 0.0f;
        party_[pi].alive = true;
        party_[pi].state = CharState::Idle;
        party_[pi].hp = std::max(1, (party_[pi].stats.maxHp * pct) / 100);
        party_[pi].mp = (party_[pi].stats.maxMp * pct) / 100;
        party_[pi].pos = tbPos;
        groundLoot_.removeDeadMercenary(map_.mapId(), static_cast<int8_t>(pi));
        recomputePartyStats();
        spawnFloatNum({tbPos.x, tbPos.y - 18.0f}, party_[pi].hp, false, true, 1.0f, false);
        eventTipToast_ = "Revived " + party_[pi].name + "!";
        eventTipTimer_ = 2.0f;
        return true;
    }
    return false;
}

// REVIVER_Process and CHAR_GetReviveCost: charge only for fallen members.
int GameApp::partyRevivalCost() const {
    int cost = 0;
    bool fallen = false;
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i] || party_[i].alive) continue;
        fallen = true;
        // UNVERIFIED: the original exempts mercenaries carried as inventory items.
        // This engine represents deaths as world tombstones, not carried members.
        cost += 20 * party_[i].level;
    }
    return fallen ? cost : -1;
}

void GameApp::resolveRevival(bool accept) {
    const int quote = revivalQuote_;
    revivalQuote_ = -1;
    cancelNpcChatIfAllowed();
    if (!accept || quote < 0 || partyRevivalCost() != quote) return;
    if (inventory_.gold < quote) {
        eventTipToast_ = "Not enough gold";
    } else {
        inventory_.gold -= quote;
        for (int i = 0; i < 3; ++i) {
            Entity& member = party_[i];
            if (!partyPresent_[i] || member.alive) continue;
            member.buffs.clear();
            member.stateTimers.fill(0);
            member.allySkillCooldowns.fill(0);
            member.stateTimer = member.hitstunTimer = member.stunTimer = member.atkCooldown = 0;
            member.hitFramePendingTimer = -1;
            member.state = CharState::Idle;
            member.alive = true;
            member.prevPos = member.pos = party_[activePartyIdx_].pos;
            rebuildCharAttrs(member, &inventory_.equipped[i], &inventory_.equippedItems[i], db_);
            member.hp = member.stats.maxHp;
            member.mp = member.stats.maxMp;
            groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(i));
        }
        eventTipToast_ = "Party resurrected!";
    }
    eventTipTimer_ = 2.0f;
}

void GameApp::drinkSpring(Entity& npc) {
    // CHAR_DrinkSpring (0x7cf20): unmatched rolls leave the spring available.
    const auto* drops = db_.table(TableId::DROPEVTBASE);
    if (!drops || drops->rowSize < 8) return;
    rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
    unsigned roll = rngSeed_ % 10000u;
    for (uint32_t i = 0; i < drops->rowCount; ++i) {
        const auto* row = drops->data.data() + static_cast<size_t>(i) * drops->rowSize;
        if (row[0] != 2 || (row[1] | (row[2] << 8)) != npc.refId) continue;
        const unsigned weight = row[6] | (row[7] << 8);
        if (roll >= weight) { roll -= weight; continue; }
        const uint16_t value = row[4] | (row[5] << 8);
        const int type = row[3];
        Entity& hero = party_[activePartyIdx_];
        if (type <= 2) {
            for (int j = 0; j < 3; ++j) {
                Entity& member = party_[j];
                if (!partyPresent_[j] || !member.alive) continue;
                if (type != 2) member.hp = std::min(member.stats.maxHp, member.hp + member.stats.maxHp * value / 100);
                if (type != 1) member.mp = std::min(member.stats.maxMp, member.mp + member.stats.maxMp * value / 100);
            }
            spawnEffectById(hero.pos, 59, false, activePartyIdx_);
            eventTipToast_ = type == 0 ? "HP and MP restored" : (type == 1 ? "HP restored" : "MP restored");
        } else if (type == 3) {
            if (GameDatabase::isBackpackItem(value)) {
                eventTipToast_ = "Bag already maxed";
                eventTipTimer_ = 1.5f;
                return;
            }
            if (!inventory_.addItem(value, 1, &db_)) {
                if (!groundLoot_.spawnDrop(value, 1, map_.collision().findNearestWalkable(hero.pos), true)) return;
            } else {
                quests_.onItemChanged(value, inventory_.itemCount(value), db_, events_.completedEvents);
            }
            eventTipToast_ = db_.itemName(value);
        } else if (type == 4) {
            applyBuffToEntity(hero, value, 1, true);
            eventTipToast_ = db_.buffMeta(value).name;
        } else {
            return;
        }
        npc.refId = 287; // Dried Spring, literal at 0x7d104
        npc.name = db_.npcName(npc.refId);
        eventTipTimer_ = 2.0f;
        return;
    }
    eventTipToast_ = "No effect";
    eventTipTimer_ = 1.5f;
}

void GameApp::openTreasureChest(Entity& npc) {
    // CHAR_OpenTreasureBox (0x7adb0) consumes item 0x15c. CHARSYSTEM_DropItem
    // (0x846b0) selects DROPINFOBASE[4] specifically for NPC 160.
    constexpr uint16_t keyId = 0x15c;
    const auto* drop = db_.table(TableId::DROPINFOBASE);
    const auto* misc = db_.table(TableId::DROPMISCBASE);
    const auto* items = db_.table(TableId::ITEMDATABASE);
    eventTipTimer_ = 2.0f;
    if (!drop || drop->rowCount <= 4 || drop->rowSize < 13 ||
        !misc || misc->rowSize < 6 || !items || items->rowSize < 7) {
        eventTipToast_ = "Chest data unavailable";
        return;
    }
    const auto* row = drop->data.data() + 4u * drop->rowSize;
    const auto word = [](const uint8_t* p) { return p[0] | (p[1] << 8); };
    const uint32_t first = word(row + 10);
    if (first + row[12] > misc->rowCount) {
        eventTipToast_ = "Chest data unavailable";
        return;
    }
    if (!inventory_.removeItem(keyId, 1)) {
        eventTipToast_ = "Need " + db_.itemName(keyId);
        return;
    }
    quests_.onItemChanged(keyId, inventory_.itemCount(keyId), db_, events_.completedEvents);
    npc.alive = false; // Keep the spawn occupied on dialog refresh, until map unload.
    const auto randomBelow = [this](unsigned limit) {
        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
        return static_cast<int>((static_cast<uint64_t>(rngSeed_) * limit) >> 32);
    };
    int chance = 1000;
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i] && party_[i].alive) chance += party_[i].getAttr(27);
    }
    const auto rolls = [&](int offset) {
        const int rate = word(row + offset);
        return rate && 1 + randomBelow(9999) < rate * chance / 1000;
    };
    const int mapLv = static_cast<int>(db_.mapInfo(static_cast<uint16_t>(map_.mapId())).field5);
    const int level = std::max(1, mapLv > 0 ? mapLv : (npc.level > 1 ? npc.level : party_[activePartyIdx_].level));
    int gold = 0;
    if (rolls(0)) {
        gold = evalInotiaFormula(db_.formulaText(16), level, 1) * (50 + randomBelow(51)) / 100;
        inventory_.gold += gold;
    }
    // GroundDrop currently carries base item IDs only. Grade, options and
    // broken-state rolls remain UNVERIFIED for chest equipment.
    const auto equipment = [&](bool unique) {
        int lo = 0, hi = level, group = -1;
        if (!unique) {
            const int rolled = (2 * level - 20 + randomBelow(11) + randomBelow(11)) / 2;
            lo = std::max(1, rolled - 10);
            hi = std::max(lo, rolled + level / 10);
            const int draw = randomBelow(100);
            group = draw < 20 ? 0 : (draw < 75 ? 1 : 2);
        }
        uint16_t selected = 0;
        unsigned count = 0;
        for (uint32_t i = 1; i < items->rowCount; ++i) {
            const auto* item = items->data.data() + static_cast<size_t>(i) * items->rowSize;
            if (item[4] < lo || item[4] > hi || (item[6] & 0x10)) continue;
            const auto id = static_cast<uint16_t>(i);
            if (unique) {
                if (!(item[5] & 8)) continue;
            } else {
                if (item[5] & 2) continue;
                const uint8_t flags = db_.itemClassFlags(id);
                if ((group == 0 && !(flags & 2)) || (group == 1 && !(flags & 4)) ||
                    (group == 2 && item[2] != 23 && item[2] != 24)) continue;
            }
            if (randomBelow(++count) == 0) selected = id;
            if (!unique && count == 64) break;
        }
        if (selected) groundLoot_.spawnDrop(selected, 1, map_.collision().findNearestWalkable(npc.pos), true);
    };
    if (rolls(2)) equipment(false);
    if (rolls(4)) {
        // ITEMSYSTEM_MakeMisc groups variants by level, bits 0/1 delimit the group.
        int ticket = randomBelow(10001);
        bool inGroup = false, chosen = false;
        for (uint32_t i = first; i < first + row[12]; ++i) {
            const auto* entry = misc->data.data() + static_cast<size_t>(i) * misc->rowSize;
            if (entry[5] & 1) inGroup = true;
            if (!chosen && level >= entry[4]) {
                ticket -= word(entry + 2);
                chosen = true;
                if (ticket < 0) {
                    const auto id = static_cast<uint16_t>(word(entry));
                    if (!GameDatabase::isBackpackItem(id)) {
                        groundLoot_.spawnDrop(id, 1, map_.collision().findNearestWalkable(npc.pos), true);
                    }
                    break;
                }
            }
            if (entry[5] & 2) inGroup = false;
            if (!inGroup) chosen = false;
        }
    }
    if (rolls(6)) equipment(true);
    eventTipToast_ = gold > 0 ? "Chest opened +" + std::to_string(gold) + " G" : "Chest opened";
}

bool GameApp::useNpcService(Entity& npc) {
    // GAMESTATE_PressKeyNPC switch at 0x625b4 uses T48 function IDs, independent of language.
    for (const auto id : db_.npcFuncIds(npc.refId)) {
        if (id == 33) { drinkSpring(npc); return true; }
        if (id == 34) { openTreasureChest(npc); return true; }
        if (id == 47) {
            openWorldMap(); // Keep the visited-map and story gates even when opening from a stone.
            return true;
        }
        if (id == 36) {
            revivalQuote_ = partyRevivalCost();
            if (revivalQuote_ < 0) {
                eventTipToast_ = "No fallen party members";
                eventTipTimer_ = 2.0f;
                return true;
            }
            events_.startCutscene(npc.name, db_.npcFuncLabel(id), true, 2, npc.refId, db_.portraitIconForChar(2, npc.refId));
            events_.choices = {"Revive (" + std::to_string(revivalQuote_) + " G)", "Cancel"};
            events_.selectedChoiceIdx = 1;
            mode_ = AppMode::Cutscene;
            return true;
        }
    }
    return false;
}

bool GameApp::hasNpcInteraction(uint16_t npcId) const {
    if (quests_.objectChange(npcId, false, db_)) return true;
    for (const auto id : db_.npcFuncIds(npcId)) {
        if (id == 33 || id == 34 || id == 36 || id == 47) return true;
    }
    if (db_.isShopNpc(npcId) || db_.isStorageNpc(npcId) || db_.isInnNpc(npcId) || db_.isMixtureNpc(npcId)) {
        return true;
    }
    if (!db_.npcGreetingText(npcId).empty()) return true;
    if (db_.hasQuestOfferedByNpc(npcId, [this](uint16_t q) { return quests_.questState(q); })) return true;
    for (const auto& aq : quests_.active) {
        QuestMetaInfo meta = db_.questMeta(aq.questId);
        if (quests_.canTurnIn(aq.questId) && meta.endNpcId == static_cast<int16_t>(npcId)) return true;
        if (!aq.complete && (meta.completeType == 0 || meta.completeType == 2) && meta.endNpcId == static_cast<int16_t>(npcId)) return true;
    }
    EventCallbacks probeCb{};
    probeCb.getQuestState = [this](uint16_t q) { return quests_.questState(q); };
    return events_.hasMatchingNpcEvent(db_, map_.mapId(), npcId, probeCb);
}

bool GameApp::interactNearestNpc() {
    if (reviveNearestTombstone()) return true;
    const Entity& hero = party_[activePartyIdx_];
    Entity* bestNpc = nullptr;
    float bestScore = 1e9f;
    for (auto& n : npcs_) {
        if (!n.alive || n.refId == 287) continue;
        float dx = n.pos.x - hero.pos.x;
        float dy = n.pos.y - hero.pos.y;
        float dSq = dx * dx + dy * dy;
        if (dSq > 36.0f * 36.0f || !hasNpcInteraction(n.refId)) continue;
        bool inFront = (hero.facing == 0 && dy >= -6.0f) || (hero.facing == 2 && dy <= 6.0f) ||
                       (hero.facing == 1 && dx <= 6.0f) || (hero.facing == 3 && dx >= -6.0f);
        float score = dSq - (inFront ? 225.0f : 0.0f);
        if (score < bestScore) { bestScore = score; bestNpc = &n; }
    }
    if (!bestNpc) return false;
    Entity& n = *bestNpc;
    {
        auto cb = makeEventCallbacks();
        int htx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
        int hty = static_cast<int>(std::floor(hero.pos.y / 16.0f));
        EventTriggerContext ctx{};
        ctx.mapId = map_.mapId();
        ctx.heroTileX = htx;
        ctx.heroTileY = hty;
        ctx.interactedNpcId = static_cast<int>(n.refId);
        ctx.triggerReason = 1;
        const uint16_t npcRefId = n.refId;
        const int faceToHero = hero.facing ^ 2;
        if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
            for (auto& np : npcs_) {
                if (np.refId == npcRefId) { np.facing = faceToHero; break; }
            }
            if (events_.active) mode_ = AppMode::Cutscene;
            return true;
        }

        if (const auto* change = quests_.objectChange(n.refId, false, db_)) {
            const bool qReady = quests_.advanceTarget(3, n.refId, db_);
            cachedNpcBadgeStateHash_ = 0;
            eventTipToast_ = db_.textString(change[9] | (change[10] << 8));
            if (qReady && eventTipToast_.empty()) eventTipToast_ = "Quest objective complete!";
            eventTipTimer_ = 2.4f;
            noticeElapsed_ = 0.0f;
            if (change[6]) {
                const auto ref = n.refId;
                const bool finished = !quests_.objectChange(ref, false, db_);
                // A wounded NPC occupies its source spawn until collected.
                // Release any surplus captures of this type on the last turn-in.
                npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(), [&](const Entity& e) {
                    constexpr uint32_t capture = 0x40000000u;
                    const bool surplus = finished && (e.id & capture) && e.refId == ref;
                    if (&e != bestNpc && !surplus) return false;
                    if (e.id & capture) {
                        for (auto& m : monsters_) {
                            if (!m.alive && m.id == (e.id & ~capture)) scheduleAreaRespawn(m);
                        }
                    }
                    return true;
                }), npcs_.end());
            }
            return true;
        }
        for (const auto& active : quests_.active) {
            if (active.complete) continue;
            const auto delivery = db_.questMeta(active.questId);
            if (delivery.completeType == 2 && delivery.endNpcId == n.refId) {
                quests_.restoreDeliveries(inventory_, db_);
                break;
            }
        }
        quests_.onTalkNpc(n.refId, db_);
        quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
        for (size_t i = 0; i < quests_.active.size(); ++i) {
            uint16_t qid = quests_.active[i].questId;
            QuestMetaInfo meta = db_.questMeta(qid);
            if (quests_.canTurnIn(qid) && meta.endNpcId == static_cast<int16_t>(n.refId)) {
                QuestRewardInfo rw;
                if (quests_.turnInQuest(qid, db_, rw, party_[0].classId)) {
                    applyQuestTurnInRewards(qid, meta, rw);
                    std::string msg = meta.completeSummary;
                    if (!msg.empty()) msg += "\n";
                    msg += "Reward: +" + std::to_string(rw.gold) + "G, +" + std::to_string(rw.exp) + " EXP.";
                    n.facing = hero.facing ^ 2;
                    events_.startCutscene(n.name, msg, true, 2, n.refId, db_.portraitIconForChar(2, n.refId));
                    mode_ = AppMode::Cutscene;
                    return true;
                }
            }
        }

        // 1:1 with QUESTSYSTEM_IsReadyToBegin @0x9a7c8: offer available quests from beginNpcId
        auto offered = db_.questsOfferedByNpc(n.refId, [this](uint16_t q) { return quests_.questState(q); });
        if (!offered.empty()) {
            const uint16_t qid = offered.front();
            QuestMetaInfo meta = db_.questMeta(qid);
            if (beginQuest(qid)) {
                quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
                std::string msg = meta.title;
                if (!meta.summary.empty()) {
                    if (!msg.empty()) msg += "\n";
                    msg += meta.summary;
                }
                n.facing = hero.facing ^ 2;
                events_.startCutscene(n.name, msg, true, 2, n.refId, db_.portraitIconForChar(2, n.refId));
                mode_ = AppMode::Cutscene;
                return true;
            }
            // If bag is full, fall through so player can still use Shop/Storage/Inn at this NPC.
        }

        if (useNpcService(n)) return true;
        if (db_.isShopNpc(n.refId)) {
            if (openShop(n.refId, false)) return true;
        }
        if (db_.isStorageNpc(n.refId)) {
            if (openStorage(n.refId)) return true;
        }
        if (db_.isInnNpc(n.refId)) {
            if (restAtInn()) return true;
        }
        if (db_.isMixtureNpc(n.refId)) {
            if (openMixture()) return true;
        }

        const std::string greeting = db_.npcGreetingText(n.refId);
        if (!greeting.empty()) {
            n.facing = hero.facing ^ 2;
            events_.startCutscene(n.name, greeting, true, 2, n.refId, db_.portraitIconForChar(2, n.refId));
            mode_ = AppMode::Cutscene;
            return true;
        }
        return false;
    }
    return false;
}

// T32 row 64 assigns Prayer of Light to Priest. Use the learned rank,
// mana and party-wide ACTUNIT effect shared with manual casts.
bool GameApp::tryPartyPrayer(int slot) {
    if (slot<0 || slot>=3) return false;
    constexpr auto prayer=kPrayerOfLight;
    auto& ally=party_[slot];
    if (!partyPresent_[slot] || slot==activePartyIdx_ || !ally.alive || ally.hp<=0 ||
        !knowsPrayer(ally) || ally.aiMode==PartyAiMode::Hold ||
        ally.atkCooldown>0 || ally.allySkillCooldowns[0]>0 || ally.isSilenced() ||
        ally.isImmobilized() || ally.state==CharState::Hitstun) return false;
    for (const auto& sc:ally.storedShortcuts)
        if (sc.kind==1 && sc.id==prayer && sc.cooldownSec>0) return false;
    const int threshold=ally.aiMode==PartyAiMode::HealFocus?70:55;
    for (int p=0;p<3;++p) {
        const auto& member=party_[p];
        if (!partyPresent_[p] || !member.alive || member.hp<=0 ||
            member.hp*100>=member.stats.maxHp*threshold) continue;
        const int rank=ally.skillLevel(prayer);
        const auto sk=db_.actSkillMeta(prayer,rank);
        if (!sk.isHeal || ally.mp<sk.mpCost) return false;
        ally.mp-=sk.mpCost;
        ally.allySkillCooldowns[0]=sk.cooldownSec;
        for (auto& sc:ally.storedShortcuts)
            if (sc.kind==1 && sc.id==prayer) sc.cooldownSec=sc.maxCooldownSec=sk.cooldownSec;
        ally.state=CharState::SkillCast;
        ally.activeSkillActId=prayer;
        ally.animTimer=0;
        ally.stateTimer=ally.attackAnimTimer=ally.atkCooldown=.28f;
        for (int i=0;i<3;++i)
            if (partyPresent_[i] && party_[i].alive && party_[i].hp>0 && party_[i].hp<party_[i].stats.maxHp)
                executeActUnitsOnTarget(ally,party_[i],prayer,rank,true,false);
        return true;
    }
    return false;
}

bool GameApp::castShortcutSlot(int slot0to5,bool automatic) {
    if (mode_ != AppMode::Gameplay || slot0to5 < 0 || slot0to5 >= 6) return false;
    const int idx = shortcutPage_ + slot0to5;
    ShortcutEntry& sc = inventory_.shortcuts[idx];
    if (sc.kind == 0 || sc.cooldownSec > 0.0f) return false;
    Entity& hero = party_[activePartyIdx_];
    if (!hero.alive || hero.hp <= 0) return false;
    if (sc.kind == 1) {
        if (hero.state == CharState::SkillChannel || hero.state == CharState::SkillCast) return false;
        const auto& passives = db_.passiveSkillsForClass(static_cast<uint8_t>(hero.classId));
        if (std::any_of(passives.begin(), passives.end(), [&](const SkillInfo& sk) { return sk.actId == sc.id; })) return false;
        int slv = hero.skillLevel(sc.id);
        if (slv <= 0) {
            eventTipToast_ = "Skill not learned";
            eventTipTimer_ = 1.5f;
            return false;
        }
        ActSkillData sk = db_.actSkillMeta(sc.id, slv);
        if (hero.mp < sk.mpCost || (sc.id==kPrayerOfLight && (hero.classId!=4 || hero.allySkillCooldowns[0]>0))) return false;
        if (hero.isSilenced()) {
            eventTipToast_ = "Silenced!";
            eventTipTimer_ = 1.2f;
            return false;
        }
        auto reject=[&](const char* why) {
            if (!automatic) { eventTipToast_=why; eventTipTimer_=1.3f; }
            return false;
        };
        if (phoneUi_ && sk.condition && !db_.checkAnimCondition(sk.condition,hero.classId,
                inventory_.equipped[activePartyIdx_][6],inventory_.equipped[activePartyIdx_][7],
                0,0,hero.activeStateMask()))
            return reject(sk.condition==19 ? "Equip a bow or crossbow" : "Skill requirements not met");
        if (sk.targetType==10 && !hasSummon()) return reject("No active Golem");

        // Validate before committing MP, cooldown, combat state, animation or sound.
        const float reach=skillReach(sk);
        const bool needsEnemy=requiresEnemy(sk);
        auto eligible=[&](const Entity& m) {
            if (!m.alive || !hero.isHostileTo(m) || (automatic && isUnprovokedPassive(m))) return false;
            const float x=m.pos.x-hero.pos.x,y=m.pos.y-hero.pos.y;
            if (x*x+y*y>reach*reach) return false;
            return !phoneUi_ || map_.collision().hasLineOfSight(hero.pos,m.pos);
        };
        Entity* primary=nullptr;
        float bestDist=reach*reach+1;
        if (needsEnemy) {
            for (auto& m:monsters_) {
                if (!eligible(m)) continue;
                const float x=m.pos.x-hero.pos.x,y=m.pos.y-hero.pos.y;
                if (m.id==lockedTargetMonsterId_) { primary=&m; break; }
                if (x*x+y*y<bestDist) { bestDist=x*x+y*y; primary=&m; }
            }
            if (phoneUi_ && !primary) return reject("No visible enemy in range");
            if (primary) {
                const float dx=primary->pos.x-hero.pos.x,dy=primary->pos.y-hero.pos.y;
                hero.facing=std::abs(dx)>std::abs(dy) ? (dx<0 ? 1 : 3) : (dy<0 ? 2 : 0);
            }
        }
        hero.mp -= sk.mpCost;
        if (sc.id==kPrayerOfLight) hero.allySkillCooldowns[0]=sk.cooldownSec;
        AnimTypeInfo ai{};
        uint8_t effAct = static_cast<uint8_t>(sc.id);
        resolvePartyAnimParams(activePartyIdx_, static_cast<uint8_t>(sc.id), ai, effAct);
        static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
        const RawSpritePack* ap = ai.valid ? sprites_.packById(ai.packId) : nullptr;
        uint32_t fc = (ai.valid && ap) ? ap->animationFrameCount(
            static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 4u;
        if (fc == 0) fc = 4u;
        const float animDur = std::max(0.24f, static_cast<float>(fc) / 14.0f);
        hero.state = CharState::SkillCast;
        hero.activeSkillActId = sc.id;
        hero.stateTimer = animDur;
        hero.attackAnimTimer = animDur;
        hero.animTimer = 0.0f;
        // A skill may appear on both pages, but has one cooldown.
        for (auto& binding : inventory_.shortcuts) {
            if (binding.kind == 1 && binding.id == sc.id) {
                binding.cooldownSec = sk.cooldownSec;
                binding.maxCooldownSec = sk.cooldownSec;
            }
        }
        // 1:1 CHAR_ProcessAction @0x7e9b0: caster VFX & SFX
        const bool hFlip = (hero.facing == 1);
        if (sk.castEffectId1 >= 0) spawnEffectById(hero.pos, sk.castEffectId1, hFlip, activePartyIdx_);
        if (sk.castEffectId2 >= 0) spawnEffectById(hero.pos, sk.castEffectId2, hFlip, activePartyIdx_);
        if (sk.castEffectId3 >= 0) spawnEffectById(hero.pos, sk.castEffectId3, hFlip, activePartyIdx_);
        if (sk.castSfxId >= 0 && audio_ && sfxVolume_ > 0) {
            std::string sfx = db_.sfxFilename(sk.castSfxId);
            if (!sfx.empty()) audio_->playSfx(sfx);
        }
        if (sk.triggersShake) map_.triggerShake(0.20f, 2.5f);
        if (needsEnemy) resetOutOfCombatTimer();
        if (sk.targetType==1 && !needsEnemy && sk.buffTargetSelf) {
            executeActUnitsOnTarget(hero,hero,sc.id,slv,true,false);
            return true;
        }
        if (sk.isHeal) {
            if (sk.actId == kPrayerOfLight) {
                // 1:1 Prayer of Light (scope == 5): heal all alive party members
                for (int i = 0; i < 3; ++i) {
                    if (!partyPresent_[i] || !party_[i].alive) continue;
                    executeActUnitsOnTarget(hero, party_[i], sc.id, slv, true, false);
                }
            } else {
                int targetIdx = activePartyIdx_;
                float lowFrac = 2.0f;
                for (int i = 0; i < 3; ++i) {
                    if (!partyPresent_[i] || !party_[i].alive) continue;
                    float frac = static_cast<float>(party_[i].hp) / std::max(1, party_[i].stats.maxHp);
                    if (frac < lowFrac) { lowFrac = frac; targetIdx = i; }
                }
                executeActUnitsOnTarget(hero, party_[targetIdx], sc.id, slv, true, false);
            }
            return true;
        }
        if (sk.actId == 46 || sk.actId == 63 || sk.actId == 80) {
            // Self-state skills (Hiding, Sniping, True Vision)
            executeActUnitsOnTarget(hero, hero, sc.id, slv, true, false);
            return true;
        }
        if (sk.actId == 35 || sk.actId == 67 || sk.actId == 69 || sk.actId == 83 || sk.actId == 84) {
            // All-party buff/state skills (Barrier of Light, Weakness Exposed, Group Hiding, Darkness Blade, Holy Ground)
            for (int i = 0; i < 3; ++i) {
                if (!partyPresent_[i] || !party_[i].alive) continue;
                executeActUnitsOnTarget(hero, party_[i], sc.id, slv, true, false);
            }
            return true;
        }
        bool hitAny = false;
        // Phase B-3: exact actId special skill processors (1:1 libgame.so)
        if (sk.actId == 95) {
            // 1:1 CHAR_Act_Summon @0x7cacc (Summon Golem)
            return summonGolem(hero, activePartyIdx_, slv);
        }
        if (sk.actId == 97) {
            applyBuffToEntity(summon_, 32, static_cast<uint8_t>(slv));
            applySummonMasterAttrs(summon_, hero, db_);
            spawnEffectById(summon_.pos, 17, false);
            return true;
        }
        if (sk.actId == 101) {
            explodeGolem(hero, slv);
            return true;
        }
        std::array<uint32_t,8> targets{};
        int tgtCount=0;
        if (sk.actId==62 || sk.actId==99) {
            if (primary) targets[tgtCount++]=primary->id;
            for (const auto& m:monsters_) {
                if (tgtCount==int(targets.size())) break;
                if (&m!=primary && eligible(m)) targets[tgtCount++]=m.id;
            }
        }
        if (sk.actId == 62) {
            const int shots = std::clamp<int>(hero.getAttr(81) > 0 ? hero.getAttr(81) : (3 + slv / 5), 3, 8);
            Vec2 baseDir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            for (int si = 0; si < shots; ++si) {
                uint32_t tid = (tgtCount == 0) ? 0u : targets[static_cast<size_t>(si % tgtCount)];
                const float angle = (shots > 1) ? (-0.30f + 0.60f * static_cast<float>(si) / static_cast<float>(shots - 1)) : 0.0f;
                const float c = std::cos(angle), s = std::sin(angle);
                Vec2 dir{baseDir.x * c - baseDir.y * s, baseDir.x * s + baseDir.y * c};
                spawnProjectile(hero.pos, tid, activePartyIdx_, sk.actId, slv, true, sk.hitEffectId, dir);
            }
            return true;
        }
        if (sk.actId == 99) {
            const int shots = std::clamp<int>(hero.getAttr(81) > 0 ? hero.getAttr(81) : (4 + slv / 4), 3, 10);
            Vec2 baseDir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            const float perpX = -baseDir.y;
            const float perpY = baseDir.x;
            for (int si = 0; si < shots; ++si) {
                const uint32_t tid = (tgtCount == 0) ? 0u : targets[static_cast<size_t>(si % tgtCount)];
                const float lat = (si % 3 == 1) ? -24.0f : ((si % 3 == 2) ? 24.0f : 0.0f);
                spawnProjectile({hero.pos.x + perpX * lat, hero.pos.y + perpY * lat}, tid, activePartyIdx_, sk.actId, slv, true, sk.hitEffectId, baseDir);
            }
            return true;
        }
        if (sk.actId == 68) {
            // 1:1 CHAR_ProcessArrowRain @0x7ec1c: 3x3 volley grid (42px spacing) + executeActUnitsOnTarget AoE
            Vec2 baseDir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            const Vec2 center=primary ? primary->pos : Vec2{hero.pos.x+baseDir.x*64,hero.pos.y+baseDir.y*64};
            const int16_t fxId = (sk.hitEffectId >= 0) ? sk.hitEffectId : static_cast<int16_t>(sk.effectId);
            for (int gx = -1; gx <= 1; ++gx) {
                for (int gy = -1; gy <= 1; ++gy) {
                    rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                    const float jx = static_cast<float>(static_cast<int>(rngSeed_ % 13u) - 6);
                    const float jy = static_cast<float>(static_cast<int>((rngSeed_ >> 8) % 13u) - 6);
                    spawnEffectById({center.x + gx * 42.0f + jx, center.y + gy * 42.0f + jy}, fxId, hFlip);
                }
            }
            std::array<uint32_t, 8> hitIds{};
            int hitCnt = 0;
            for (const auto& m : monsters_) {
                if (!m.alive || !hero.isHostileTo(m) || hitCnt >= 8) continue;
                float dx = m.pos.x - center.x;
                float dy = m.pos.y - center.y;
                if (dx * dx + dy * dy <= 72.0f * 72.0f && (!phoneUi_ || map_.collision().hasLineOfSight(center,m.pos))) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
            }
            for (int hi = 0; hi < hitCnt; ++hi) {
                for (auto& m : monsters_) {
                    if (m.id == hitIds[static_cast<size_t>(hi)] && m.alive) {
                        executeActUnitsOnTarget(hero, m, sk.actId, slv, true, true);
                        break;
                    }
                }
            }
            return true;
        }
        if (sk.actId == 14) {
            // 1:1 CHAR_ProcessCrazyRush @0x7edac: collision-safe dash toward target and execute units
            Entity* tgt=primary;
            if (tgt) {
                float dx = tgt->pos.x - hero.pos.x;
                float dy = tgt->pos.y - hero.pos.y;
                float d = std::hypot(dx,dy);
                if (d > 14.0f) {
                    float step = std::min(64.0f, d - 12.0f);
                    hero.pos = map_.collision().moveWithSlide(hero.pos, {(dx / d) * step, (dy / d) * step});
                }
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (sk.hitEffectId >= 0) spawnEffectById(tgt->pos, sk.hitEffectId, hFlip, -1, tgt->id);
                executeActUnitsOnTarget(hero, *tgt, sk.actId, slv, true, true);
                return true;
            }
        }
        if (sk.actId == 48) {
            // 1:1 CHAR_ProcessShadowAttack @0x7eb5c: teleport behind target, face target, execute units
            Entity* tgt=primary;
            if (tgt) {
                const Vec2 backOff = (tgt->facing == 0) ? Vec2{0.0f, -18.0f}
                                   : (tgt->facing == 1) ? Vec2{18.0f, 0.0f}
                                   : (tgt->facing == 2) ? Vec2{0.0f, 18.0f}
                                   : Vec2{-18.0f, 0.0f};
                const Vec2 behind{tgt->pos.x + backOff.x, tgt->pos.y + backOff.y};
                hero.pos = map_.collision().isWalkable(behind.x, behind.y)
                    ? behind
                    : map_.collision().moveWithSlide(tgt->pos, backOff);
                const float dx = tgt->pos.x - hero.pos.x;
                const float dy = tgt->pos.y - hero.pos.y;
                hero.facing = (std::abs(dx) > std::abs(dy)) ? ((dx < 0.0f) ? 1 : 3) : ((dy < 0.0f) ? 2 : 0);
                if (sk.hitEffectId >= 0) spawnEffectById(tgt->pos, sk.hitEffectId, hero.facing == 1, -1, tgt->id);
                executeActUnitsOnTarget(hero, *tgt, 48, slv, true, true);
                return true;
            }
        }
        if (sk.actId == 52) {
            // 1:1 CHAR_ProcessPoisonKill @0x7eebc: spread Poisoning (49) within 6 tiles (96px) if target is poisoned
            Entity* tgt=primary;
            if (tgt) {
                const bool wasPoisoned = tgt->hasState(1) || tgt->hasState(14);
                const Vec2 spreadCenter = tgt->pos;
                const uint32_t primaryId = tgt->id;
                executeActUnitsOnTarget(hero, *tgt, 52, slv, true, true);
                const int poisonLv = hero.skillLevel(49);
                if (wasPoisoned && poisonLv > 0) {
                    std::array<uint32_t, 8> spreadIds{};
                    int spreadCnt = 0;
                    for (const auto& m : monsters_) {
                        if (!m.alive || !hero.isHostileTo(m) || m.id == primaryId || spreadCnt >= 8) continue;
                        float dx = m.pos.x - spreadCenter.x;
                        float dy = m.pos.y - spreadCenter.y;
                        if (dx * dx + dy * dy <= 96.0f * 96.0f) spreadIds[static_cast<size_t>(spreadCnt++)] = m.id;
                    }
                    for (int si = 0; si < spreadCnt; ++si) {
                        for (auto& m : monsters_) {
                            if (m.id == spreadIds[static_cast<size_t>(si)] && m.alive) {
                                executeActUnitsOnTarget(hero, m, 49, poisonLv, true, true);
                                break;
                            }
                        }
                    }
                }
                return true;
            }
        }
        if (sk.actId == 20 || sk.actId == 149 || sk.actId == 183 || sk.actId == 187) {
            hero.state = CharState::SkillChannel;
            hero.whirlSkillLv = slv;
            return true;
        }
        const uint32_t nearestId=primary ? primary->id : 0;
        // Targeted splash spells travel to their target before applying T26
        // area units. Ground/self areas still resolve around the caster.
        const bool splash=sk.isAoe && sk.targetType==2 && sk.isProjectile;
        std::vector<uint32_t> targetIds;
        if (sk.isAoe && !splash) {
            for (const auto& m:monsters_) if (eligible(m)) targetIds.push_back(m.id);
        }
        auto findMonsterById = [&](uint32_t id) -> Entity* {
            for (auto& m : monsters_) if (m.id == id) return &m;
            return nullptr;
        };
        if (sk.isAoe && !splash) {
            for (uint32_t tid : targetIds) {
                if (mode_ != AppMode::Gameplay) break;
                Entity* mp = findMonsterById(tid);
                if (!mp || !mp->alive) continue;
                float dx = mp->pos.x - hero.pos.x;
                float dy = mp->pos.y - hero.pos.y;
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (sk.hitEffectId >= 0) spawnEffectById(mp->pos, sk.hitEffectId, hFlip, -1, mp->id);
                executeActUnitsOnTarget(hero, *mp, sc.id, slv, true, true);
                hitAny = true;
            }
        } else if (nearestId != 0) {
            lockedTargetMonsterId_ = nearestId;
            Entity* mp = findMonsterById(nearestId);
            if (mp && mp->alive) {
                float dx = mp->pos.x - hero.pos.x;
                float dy = mp->pos.y - hero.pos.y;
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (sk.isProjectile) {
                    int16_t projEff = (sk.isMagic) ? static_cast<int16_t>(40) : static_cast<int16_t>(47);
                    spawnProjectile(hero.pos, nearestId, activePartyIdx_, sc.id, slv, true, projEff);
                    hitAny = true;
                } else {
                    if (sk.hitEffectId >= 0) spawnEffectById(mp->pos, sk.hitEffectId, hFlip, -1, mp->id);
                    executeActUnitsOnTarget(hero, *mp, sc.id, slv, true, true);
                    hitAny = true;
                }
            }
        }
        if (sk.isAoe && hitAny) map_.triggerShake(0.18f, 2.5f);
        if (!hitAny && sk.isProjectile) {
            int16_t projEff = (sk.isMagic) ? static_cast<int16_t>(40) : static_cast<int16_t>(47);
            Vec2 dir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            spawnProjectile(hero.pos, 0, activePartyIdx_, sc.id, slv, true, projEff, dir);
        }
        if (!hitAny && sk.hitEffectId >= 0) {
            spawnEffectById(hero.pos, sk.hitEffectId, hFlip);
        }
        return true;
    }
    if (sc.kind == 2) {
        int bagIdx = -1;
        for (size_t i = 0; i < inventory_.bag.size(); ++i) {
            if (inventory_.bag[i].itemId == sc.id && inventory_.bag[i].count > 0) {
                bagIdx = static_cast<int>(i);
                break;
            }
        }
        if (bagIdx < 0) {
            eventTipToast_ = "Out of " + db_.itemName(sc.id);
            eventTipTimer_ = 1.4f;
            playSfxById(2);
            return false;
        }
        int targetIdx = activePartyIdx_;
        if (sc.id == 347u || sc.id == 647u || sc.id == kResurrectionScrollItemId) {
            targetIdx = -1;
            for (int pi = 0; pi < 3; ++pi) {
                if (partyPresent_[pi] && (!party_[pi].alive || party_[pi].hp <= 0)) {
                    targetIdx = pi;
                    break;
                }
            }
            if (targetIdx < 0) {
                eventTipToast_ = "No fallen ally";
                eventTipTimer_ = 1.4f;
                playSfxById(2);
                return false;
            }
        }
        if (!useOrEquipBagIndexForChar(bagIdx, targetIdx)) return false;
        for (auto& binding : inventory_.shortcuts) {
            if (binding.kind == 2 && binding.id == sc.id) {
                binding.cooldownSec = 1.0f;
                binding.maxCooldownSec = 1.0f;
            }
        }
        return true;
    }
    return false;
}

void GameApp::adjustDropCount(int delta) {
    const int raw = inventory_.bagIndexForCell(pauseCursor_);
    if (raw < 0 || inventory_.bag[raw].count <= 0 || db_.isQuestItem(inventory_.bag[raw].itemId)) {
        dropCount_ = 0;
        return;
    }
    dropCount_ = std::clamp(dropCount_ + delta, 1, static_cast<int>(inventory_.bag[raw].count));
}

void GameApp::confirmDrop() {
    const int raw = inventory_.bagIndexForCell(pauseCursor_);
    const int count = dropCount_;
    dropCount_ = 0;
    if (raw < 0 || count <= 0 || count > inventory_.bag[raw].count) return;
    const auto itemId = inventory_.bag[raw].itemId;
    if (db_.isQuestItem(itemId)) return;
    if (phoneUi_) {
        const auto pos=map_.collision().findNearestWalkable(party_[activePartyIdx_].pos);
        if (!map_.collision().isWalkable(pos.x,pos.y) || !groundLoot_.dropFromBag(inventory_,raw,count,pos)) {
            eventTipToast_="No space on ground"; eventTipTimer_=2;
            return;
        }
        pauseDetailOpen_=false;
        eventTipToast_="Walk away and return to pick up"; eventTipTimer_=2;
    } else if (!inventory_.removeBagIndex(raw,count)) return;
    quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
    playSfxById(1);
}

bool GameApp::useOrEquipBagIndex(int bagIdx) {
    return useOrEquipBagIndexForChar(bagIdx, activePartyIdx_);
}

// Share offhand selection between the equipment comparison and the actual swap.
int GameApp::preferredEquipSlot(int ci, uint16_t itemId) const {
    const auto cls = party_[ci].classId;
    const auto& worn = inventory_.equipped[ci];
    return db_.itemEquipSlot(itemId)==6 && (cls==0 || cls==2) && db_.isDualWieldWeapon(itemId) &&
        worn[6]!=0 && worn[7]==0 && !db_.isTwoHandedWeapon(worn[6]) && db_.isDualWieldWeapon(worn[6]) ? 7 : -1;
}

#include "phone_items.inl"

bool GameApp::useOrEquipBagIndexForChar(int bagIdx, int targetPartyIdx) {
    if (targetPartyIdx < 0 || targetPartyIdx >= 3 || !partyPresent_[targetPartyIdx]) return false;
    if (bagIdx < 0 || bagIdx >= static_cast<int>(inventory_.bag.size())) return false;
    const uint16_t itemId = inventory_.bag[static_cast<size_t>(bagIdx)].itemId;
    if (itemId == 34 || itemId == 35) return false;
    Entity& target = party_[targetPartyIdx];
    if (db_.itemClassId(itemId)==30) {
        eventTipToast_="Crafting material for the Fusion Machine";
        eventTipTimer_=2.f;
        return false;
    }
    if (phoneTouch() && previewItemUse(bagIdx,targetPartyIdx)) return false;

    if (db_.isMercenarySoulItem(itemId)) {
        return recruitMercenaryFromBag(bagIdx);
    }
    if (db_.isRecipeBookItem(itemId)) {
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        const size_t bitIdx = static_cast<size_t>(itemId % 56u);
        recipeBookBits_[bitIdx / 8u] |= static_cast<uint8_t>(1u << (bitIdx % 8u));
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        eventTipToast_ = "Learned recipe: " + db_.itemName(itemId);
        eventTipTimer_ = 2.0f;
        playSfxById(16); // UI_Skill
        return true;
    }
    if (db_.isSkillBookItem(itemId) || itemId == 1075u) {
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        target.skillPoints += 1;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        eventTipToast_ = target.name + " gained +1 Skill Point!";
        eventTipTimer_ = 2.0f;
        playSfxById(16);
        return true;
    }
    if (itemId == 830u) { // Skill Reset (CHAR_InitializeSkill @0x7c514)
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        const uint16_t starterAct = db_.classStarterInfo(target.classId).starterActId;
        int refunded = 0;
        for (const auto& kv : target.skillLevels) {
            if (kv.first == starterAct) refunded += std::max(0, static_cast<int>(kv.second) - 1);
            else refunded += static_cast<int>(kv.second);
        }
        target.skillLevels.clear();
        if (starterAct > 0) target.skillLevels[starterAct] = 1;
        target.skillPoints += refunded;
        auto& bar = (targetPartyIdx == activePartyIdx_) ? inventory_.shortcuts : target.storedShortcuts;
        for (auto& sc : bar) {
            if (sc.kind == 1 && sc.id != starterAct) sc = ShortcutEntry{};
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        recomputePartyStats();
        eventTipToast_ = target.name + " skills reset (+" + std::to_string(refunded) + " SP)";
        eventTipTimer_ = 2.0f;
        playSfxById(16);
        return true;
    }
    if (itemId == 831u) { // Stat Reset (CHAR_InitializeStatus @0x7c5bc)
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        int bStr = 10, bDex = 10, bVit = 10, bInt = 10, bMen = 10;
        bool gotBase = false;
        if (targetPartyIdx > 0 && target.refId > 0) {
            const NpcAbilityData ab = db_.npcAbilityData(target.refId);
            if (ab.hasStats) {
                bStr = ab.str; bDex = ab.dex; bVit = ab.vit; bInt = ab.intel; bMen = ab.men;
                gotBase = true;
            }
        }
        if (!gotBase) {
            const ClassStarterInfo ci = db_.classStarterInfo(target.classId);
            bStr = ci.str; bDex = ci.dex; bVit = ci.vit; bInt = ci.intel; bMen = ci.men;
        }
        // A Dice roll can move points below the initial class value.
        const int refund = phoneUi_ ? std::max(0, target.baseStats.str - bStr +
            target.baseStats.dex - bDex + target.baseStats.vit - bVit +
            target.baseStats.intel - bInt + target.baseStats.men - bMen) :
                           std::max(0, target.baseStats.str - bStr) +
                           std::max(0, target.baseStats.dex - bDex) +
                           std::max(0, target.baseStats.vit - bVit) +
                           std::max(0, target.baseStats.intel - bInt) +
                           std::max(0, target.baseStats.men - bMen);
        target.baseStats.str = bStr;
        target.baseStats.dex = bDex;
        target.baseStats.vit = bVit;
        target.baseStats.intel = bInt;
        target.baseStats.men = bMen;
        target.statPoints += refund;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        recomputePartyStats();
        eventTipToast_ = target.name + " stats reset (+" + std::to_string(refund) + " pts)";
        eventTipTimer_ = 2.0f;
        playSfxById(16);
        return true;
    }
    if (itemId == 878u) { // Restoration Potion (CHAR_ProcessFreeWill @0x7ca3c)
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        for (int pi = 0; pi < 3; ++pi) {
            if (!partyPresent_[pi] || !party_[pi].alive || party_[pi].hp <= 0) continue;
            Entity& pm = party_[pi];
            pm.buffs.erase(std::remove_if(pm.buffs.begin(), pm.buffs.end(),
                                           [](const ActiveBuff& b) { return b.isDebuff; }),
                           pm.buffs.end());
            pm.stunTimer = 0.0f;
            for (size_t si = 0; si < Entity::kMaxCharStates; ++si) {
                if (si == 6u || si == 9u || si == 10u || si == 11u) continue;
                pm.stateTimers[si] = 0.0f;
            }
            spawnEffectById(pm.pos, 59, false, pi);
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        recomputePartyStats();
        eventTipToast_ = "Debuffs cleansed!";
        eventTipTimer_ = 1.8f;
        playSfxById(5);
        return true;
    }
    if (itemId == 879u) { // Toy Bomb (CHAR_ProcessSiegeBomb @0x7d3a0: 10 tiles = 160px, max 16 targets, 10000 dmg)
        const Entity& hero = party_[activePartyIdx_];
        std::vector<uint32_t> hitIds;
        hitIds.reserve(16);
        for (const auto& m : monsters_) {
            if (!m.alive || !hero.isHostileTo(m)) continue;
            const float dx = m.pos.x - hero.pos.x;
            const float dy = m.pos.y - hero.pos.y;
            if (dx * dx + dy * dy <= 160.0f * 160.0f) {
                hitIds.push_back(m.id);
                if (hitIds.size() >= 16u) break;
            }
        }
        if (hitIds.empty()) {
            eventTipToast_ = "No enemies in range";
            eventTipTimer_ = 1.5f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        map_.triggerShake(0.22f, 3.0f);
        playSfxById(15);
        for (uint32_t mid : hitIds) {
            if (mode_ != AppMode::Gameplay) break;
            Entity* mp = nullptr;
            for (auto& m : monsters_) {
                if (m.id == mid && m.alive) { mp = &m; break; }
            }
            if (!mp) continue;
            const int prevHp = mp->hp;
            mp->hp = std::max(0, mp->hp - 10000);
            mp->aggroed = true;
            spawnFloatNum({mp->pos.x, mp->pos.y - 16.0f}, 10000, true, false, 0.9f, false, CombatOutcome::Critical);
            if (!checkMonsterLowHpTrigger(*mp, prevHp) && mp->hp == 0) {
                handleMonsterKilled(party_[activePartyIdx_], *mp);
            }
        }
        return true;
    }
    if (itemId == 949u) { // Holy Creature Potion (CHAR_ProcessLuckPotion @0x76bd8)
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        eventTipToast_ = target.name + " LUK: " + std::to_string(target.stats.effectivePrimary.luk);
        eventTipTimer_ = 2.0f;
        playSfxById(6);
        return true;
    }
    if (itemId >= 943u && itemId <= 947u) { // Super Potions (ITEMSYSTEM_IsSuperPotion @0x8ed40)
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        const char* statName = "STR";
        switch (itemId - 943u) {
            case 0: target.baseStats.str += 1; statName = "STR"; break;
            case 1: target.baseStats.dex += 1; statName = "DEX"; break;
            case 2: target.baseStats.vit += 1; statName = "VIT"; break;
            case 3: target.baseStats.intel += 1; statName = "INT"; break;
            case 4: target.baseStats.men += 1; statName = "MEN"; break;
            default: break;
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        recomputePartyStats();
        eventTipToast_ = target.name + " " + statName + " +1!";
        eventTipTimer_ = 2.0f;
        playSfxById(16);
        return true;
    }
    if (itemId == 1076u) { // EXIT POTION (CHAR_UseExitPotion @0x79480)
        if (prologueBlockActive_ || eventCombatActive_) {
            eventTipToast_ = "Cannot use here";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        int destMapId = 10;
        int destTx = -1, destTy = -1;
        for (int mid = 1; mid < 256; ++mid) {
            if (!worldMapVisited_[static_cast<size_t>(mid)]) continue;
            int tx = -1, ty = -1;
            if (db_.portalStoneLanding(mid, tx, ty)) {
                destMapId = mid;
                destTx = tx;
                destTy = ty;
                break;
            }
        }
        if (destTx < 0 || destTy < 0) db_.portalStoneLanding(destMapId, destTx, destTy);
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        if (map_.loadMap(resDir_, destMapId, db_, audio_)) {
            worldMapVisited_[static_cast<size_t>(destMapId)] = 1;
            Vec2 landing = (destTx >= 0 && destTy >= 0)
                ? map_.collision().findNearestWalkable({destTx * 16.0f + 8.0f, destTy * 16.0f + 8.0f})
                : map_.collision().findNearestWalkable({map_.data().width * 8.0f, map_.data().height * 8.0f});
            for (int pi = 0; pi < 3; ++pi) {
                if (!partyPresent_[pi]) continue;
                party_[pi].pos = landing;
                party_[pi].prevPos = landing;
            }
            map_.markPortalArrival(landing);
            clearCombatPools();
            dismissSummon();
            groundLoot_.clearMapDrops();
            populateMapEntities(destMapId);
            spaceArrivingParty();
            map_.snapCamera(landing, vp_);
            portalCooldownSec_ = 1.2f;
            setMode(AppMode::Gameplay);
        }
        playSfxById(6);
        return true;
    }
    int slot = db_.itemEquipSlot(itemId);
    if (slot >= 0 && slot < Inventory::kEquipSlots) {
        if (prologueBlockActive_) {
            eventTipToast_ = "Cannot change gear during prologue";
            eventTipTimer_ = 1.8f;
            playSfxById(2);
            return false;
        }
        const int targetSlot = preferredEquipSlot(targetPartyIdx,itemId);
        std::string reason;
        if (!db_.canEquipItem(itemId, target.level, target.classId, &reason, targetSlot)) {
            eventTipToast_ = reason.empty() ? "Cannot equip" : reason;
            eventTipTimer_ = 2.0f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.equipBagIndex(targetPartyIdx, bagIdx, target.classId, db_, targetSlot)) {
            eventTipToast_ = "Bag is full";
            eventTipTimer_ = 1.8f;
            playSfxById(2);
            return false;
        }
        recomputePartyStats();
        playSfxById((slot == 6 || slot == 7) ? 13 : 12); // UI_Item_Weapon / UI_Item_Armor
        return true;
    }
    if (itemId == 347u || itemId == 647u || itemId == kResurrectionScrollItemId) {
        if (target.alive && target.hp > 0) {
            eventTipToast_ = target.name + " is already alive";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        const int pct = (itemId == 347u) ? 10 : 100;
        target.buffs.clear();
        target.stateTimers.fill(0.0f);
        target.stunTimer = 0.0f;
        target.alive = true;
        target.state = CharState::Idle;
        target.hp = std::max(1, (target.stats.maxHp * pct) / 100);
        target.mp = (target.stats.maxMp * pct) / 100;
        if (targetPartyIdx >= 1) {
            groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(targetPartyIdx));
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        recomputePartyStats();
        playSfxById(5);
        eventTipToast_ = "Revived " + target.name + "!";
        eventTipTimer_ = 2.0f;
        return true;
    }
    // Check ITEMRECOVERBASE (potions, 1:1 PARTY_AddHPMP @0x990ac)
    ItemRecoverInfo ri = db_.itemRecoverInfo(itemId);
    if (ri.type != 0) {
        bool anyAlive = false;
        for (int pi = 0; pi < 3; ++pi) {
            if (partyPresent_[pi] && party_[pi].alive && party_[pi].hp > 0) { anyAlive = true; break; }
        }
        if (!anyAlive) {
            eventTipToast_ = target.name + " is fallen";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        int amount = (ri.minVal == 0 && ri.maxVal == 0) ? 0xFFFF : static_cast<int>(ri.minVal);
        if (ri.maxVal > ri.minVal) {
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            amount += static_cast<int>(rngSeed_ % static_cast<uint32_t>(ri.maxVal - ri.minVal + 1));
        }
        for (int pi = 0; pi < 3; ++pi) {
            if (!partyPresent_[pi] || !party_[pi].alive || party_[pi].hp <= 0) continue;
            Entity& pm = party_[pi];
            if (ri.type == 2) pm.mp = std::min(pm.stats.maxMp, pm.mp + amount);
            else if (ri.type == 3) {
                pm.hp = std::min(pm.stats.maxHp, pm.hp + amount);
                pm.mp = std::min(pm.stats.maxMp, pm.mp + amount);
            } else {
                pm.hp = std::min(pm.stats.maxHp, pm.hp + amount);
            }
            spawnFloatNum({pm.pos.x, pm.pos.y - 18.0f},
                          (amount == 0xFFFF) ? pm.stats.maxHp : amount, false, true, 0.85f, false);
        }
        playSfxById(5); // UI_Health
        return true;
    }
    // Check ITEMBUFFBASE (buff consumables, 1:1 CHAR_UseItem @0x7d648)
    if (const int buff=db_.itemBuffId(itemId); buff>=0) {
        bool anyApplied = false;
        for (int pi = 0; pi < 3; ++pi) {
            if (!partyPresent_[pi] || !party_[pi].alive || party_[pi].hp <= 0) continue;
            anyApplied = true;
        }
        if (!anyApplied) {
            eventTipToast_ = target.name + " is fallen";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        for (int pi = 0; pi < 3; ++pi) {
            if (!partyPresent_[pi] || !party_[pi].alive || party_[pi].hp <= 0) continue;
            applyBuffToEntity(party_[pi], static_cast<uint16_t>(buff), 1);
        }
        recomputePartyStats();
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_, events_.completedEvents);
        playSfxById(6); // UI_Item
        return true;
    }
    // Materials, quest items, enchant scrolls, junk cannot be consumed as fake potions!
    eventTipToast_ = "Cannot use this item";
    eventTipTimer_ = 1.6f;
    playSfxById(2);
    return false;
}

std::string GameApp::skillUpgradeBlock(int charIdx, uint16_t actId, int cachedMaxLevel) const {
    if (charIdx < 0 || charIdx >= 3 || !partyPresent_[charIdx]) return "UNAVAILABLE";
    const Entity& ch = party_[charIdx];
    const int level = ch.skillLevel(actId);
    const int maxLevel = cachedMaxLevel > 0 ? cachedMaxLevel : db_.actSkillMeta(actId, std::max(1, level)).maxLevel;
    if (level >= maxLevel) return "MAX";
    if (charIdx != 0 && ch.refId && !level) {
        const auto profile = db_.npcAbilityData(ch.refId);
        if (profile.hasStats && !profile.openSkills.empty() &&
            std::find(profile.openSkills.begin(), profile.openSkills.end(), actId) == profile.openSkills.end())
            return "ALLY LOCKED";
    }
    const int required = db_.neededLevelForSkill(actId, level + 1);
    if (ch.level < required) return "NEED LV." + std::to_string(required);
    return ch.skillPoints > 0 ? "" : "NEED 1 SP";
}

void GameApp::requestSkillUpgrade(int ci,uint16_t actId) {
    if (phoneUi_ && skillUpgradeBlock(ci,actId).empty()) {
        const auto& actor=party_[ci];
        upgrade_.member=ci;
        upgrade_.act=actId;
        upgrade_.rank=actor.skillLevel(actId);
        upgrade_.rows=db_.skillChanges(actId,upgrade_.rank);
        // T31 gives the advertised values. Prefer known port calculations
        // for the summon duration and modifiers that currently increase miss.
        if (actId==95) {
            auto& duration=upgrade_.rows[0];
            duration.before=30+2*upgrade_.rank;
            duration.after=duration.before+2;
        }
        if (actId==60 || actId==74) {
            auto& miss=upgrade_.rows[actId==60 ? 2 : 1];
            miss.label=actId==60 ? "Hidden Assassination miss (+%)" : "Multi Shot / Shower miss (+%)";
            miss.penalty=true;
        }
        playSfxById(0);
        return;
    }
    playSfxById(learnOrUpgradeSkill(ci,actId) ? 16 : 2);
}

void GameApp::finishSkillUpgrade(bool confirm) {
    const int ci=upgrade_.member,rank=upgrade_.rank;
    const auto act=upgrade_.act;
    upgrade_={};
    if (!confirm || mode_!=AppMode::PauseMenu || pauseTab_!=2 || ci!=menuCharIdx_ ||
        ci<0 || ci>=3 || !partyPresent_[ci] || party_[ci].skillLevel(act)!=rank) return;
    playSfxById(learnOrUpgradeSkill(ci,act) ? 16 : 2);
}

bool GameApp::learnOrUpgradeSkill(int charIdx, uint16_t actId) {
    const auto reason = skillUpgradeBlock(charIdx, actId);
    if (!reason.empty()) {
        eventTipToast_ = reason == "ALLY LOCKED" ? "Skill unavailable to this companion" : reason;
        eventTipTimer_ = 1.8f;
        return false;
    }
    Entity& ch = party_[charIdx];
    const int curLv = ch.skillLevel(actId);
    const auto sk = db_.actSkillMeta(actId, std::max(1, curLv));
    ch.skillLevels[actId] = static_cast<uint8_t>(curLv + 1);
    ch.skillPoints -= 1;
    recomputePartyStats();
    eventTipToast_ = sk.name + " Lv." + std::to_string(curLv + 1);
    eventTipTimer_ = 2.0f;
    return true;
}

void GameApp::selectPauseStat(int row, bool spend) {
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 0 || row < 0 || row >= 5) return;
    pauseCursor_ = row;
    if (!spend) return;
    const int ci = menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]
        ? menuCharIdx_ : activePartyIdx_;
    if (ci < 0 || ci >= 3 || !partyPresent_[ci]) return;
    auto& member = party_[ci];
    if (member.statPoints <= 0) return;
    if (phoneTouch()) {
        if (stagedPoints()<member.statPoints) ++stagedStats_[row];
        return;
    }
    auto& stats = member.baseStats;
    switch (row) {
        case 0: ++stats.str; break;
        case 1: ++stats.dex; break;
        case 2: ++stats.vit; break;
        case 3: ++stats.intel; break;
        case 4: ++stats.men; break;
    }
    --member.statPoints;
    recomputePartyStats();
    playSfxById(1);
}

void GameApp::applyStats() {
    const int n=stagedPoints(),ci=menuCharIdx_;
    if (!n || ci<0 || ci>=3 || !partyPresent_[ci] || party_[ci].statPoints<n) return;
    auto& b=party_[ci].baseStats;
    b.str+=stagedStats_[0]; b.dex+=stagedStats_[1]; b.vit+=stagedStats_[2];
    b.intel+=stagedStats_[3]; b.men+=stagedStats_[4];
    party_[ci].statPoints-=n;
    stagedStats_={};
    recomputePartyStats();
    playSfxById(1);
}

int GameApp::bindingSkillIndex() const {
    // Phase 13D #5 (BP1): Decouple binding from the blocking modal. Any learned Active skill
    // focused on the leader's Skill tab is immediately bindable via 2nd screen or X button.
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 2 || pauseSkillPane_ != 0 ||
        (!phoneTouch() && menuCharIdx_ != activePartyIdx_) || menuCharIdx_ < 0 ||
        menuCharIdx_ >= 3 || !partyPresent_[menuCharIdx_] || pauseCursor_ < 0) return -1;
    const auto& member = party_[menuCharIdx_];
    const auto& list = db_.activeSkillsForClass(static_cast<uint8_t>(member.classId));
    if (pauseCursor_ >= static_cast<int>(list.size())) return -1;
    const auto& skill = list[pauseCursor_];
    return !skill.isPassive && member.skillLevel(skill.actId) > 0 ? pauseCursor_ : -1;
}

void GameApp::selectPauseSkill(int pane, int index) {
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 2 || pane < 0 || pane > 1) return;
    pauseSkillAction_ = -1;
    pauseSkillPane_ = pane;
    pauseCursor_ = std::clamp(index, 0, 7);
}

bool GameApp::openSkillBindMode() {
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 2) return false;
    if (bindingSkillIndex() >= 0) {
        phoneBindPage_ = shortcutPage_;
        pauseSkillAction_ = 0;
        playSfxById(0);
        return true;
    }
    if (!phoneTouch() && menuCharIdx_ != activePartyIdx_) {
        eventTipToast_ = "Switch leader to bind skill";
    } else if (pauseSkillPane_ != 0) {
        eventTipToast_ = "Passive skills cannot be bound";
    } else {
        eventTipToast_ = "Learn skill first (1 SP)";
    }
    eventTipTimer_ = 1.8f;
    playSfxById(2);
    return false;
}

bool GameApp::assignSkillToShortcut(uint16_t actId, int slot0to5) {
    if (!phoneTouch() && menuCharIdx_ != activePartyIdx_) {
        eventTipToast_ = "Switch leader to bind skill";
        eventTipTimer_ = 1.8f;
        playSfxById(2);
        return false;
    }
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 2 || slot0to5 < 0 || slot0to5 >= 6) {
        return false;
    }
    if (menuCharIdx_ < 0 || menuCharIdx_ >= 3 || !partyPresent_[menuCharIdx_]) return false;
    const auto& member = party_[menuCharIdx_];
    const auto& skills = db_.activeSkillsForClass(static_cast<uint8_t>(member.classId));
    int matchedIdx = -1;
    for (size_t i = 0; i < skills.size(); ++i) {
        if (skills[i].actId == actId) {
            matchedIdx = static_cast<int>(i);
            break;
        }
    }
    if (matchedIdx < 0 || skills[matchedIdx].isPassive || member.skillLevel(actId) <= 0) {
        eventTipToast_ = "Learn an active skill first";
        eventTipTimer_ = 1.8f;
        playSfxById(2);
        return false;
    }
    pauseSkillPane_ = 0;
    pauseCursor_ = matchedIdx;
    auto& bar = menuCharIdx_ == activePartyIdx_ ? inventory_.shortcuts : party_[menuCharIdx_].storedShortcuts;
    const int page = phoneTouch() && pauseSkillAction_ >= 0 ? phoneBindPage_ : shortcutPage_;
    const int target = page + slot0to5;
    auto& old = bar[target];
    if (old.kind != 1 || old.id != actId) {
        if (old.cooldownSec > 0.0f) {
            eventTipToast_ = "Slot is on cooldown";
            eventTipTimer_ = 1.8f;
            playSfxById(2);
            return false;
        }
        ShortcutEntry replacement{1, actId};
        for (int s = 0; s < Inventory::kShortcutSlots; ++s) {
            auto& binding = bar[s];
            if (binding.kind == 1 && binding.id == actId) {
                if (binding.cooldownSec > replacement.cooldownSec) replacement = binding;
                if (s >= page && s < page + 6 && s != target && binding.cooldownSec <= 0.0f) {
                    binding = ShortcutEntry{};
                }
            }
        }
        old = replacement;
    }
    pauseSkillAction_ = -1;
    const char pageCh = (page == 0) ? 'A' : 'B';
    eventTipToast_ = "Bound " + skills[matchedIdx].name + " to " + pageCh + std::to_string(slot0to5 + 1);
    eventTipTimer_ = 2.0f;
    playSfxById(1);
    return true;
}

void GameApp::selectDialogChoice(int choiceIdx) {
    if (mode_ != AppMode::Cutscene || events_.choices.empty() || dialogGuard_ > 0.0f) return;
    dialogGuard_ = kDialogTransitionSec;
    if (revivalQuote_ >= 0) {
        if (mode_ == AppMode::Cutscene && !events_.isDbEvent()) resolveRevival(choiceIdx == 0);
        return;
    }
    auto cb = makeEventCallbacks();
    events_.selectChoice(choiceIdx, db_, cb);
    if (!events_.active) onCutsceneEnded(0.8f);
}

void GameApp::executeBossSkill(Entity& boss, Entity& primaryTarget, uint16_t actId, float dmgMult,
                               bool isAoe, float aoeRadiusPx, bool stun) {
    (void)actId;
    const float rSq = aoeRadiusPx * aoeRadiusPx;
    std::array<Entity*, 4> candidates{
        partyPresent_[0] ? &party_[0] : nullptr,
        partyPresent_[1] ? &party_[1] : nullptr,
        partyPresent_[2] ? &party_[2] : nullptr,
        (summonActive_ && summon_.alive) ? &summon_ : nullptr,
    };
    for (Entity* tp : candidates) {
        if (!tp || !tp->alive) continue;
        Entity& tgt = *tp;
        if (!isAoe && &tgt != &primaryTarget) continue;
        if (isAoe) {
            const float dx = tgt.pos.x - boss.pos.x;
            const float dy = tgt.pos.y - boss.pos.y;
            if (dx * dx + dy * dy > rSq) continue;
        }
        if (tgt.invulnTimer > 0.0f) continue;
        tgt.invulnTimer = 0.25f;
        const int baseRoll = rollAttackBaseDamage(boss, false, rngSeed_);
        const int atk = std::max(1, static_cast<int>(std::round(baseRoll * dmgMult)));
        const CombatResolveResult res = resolvePhysicalAttack(boss, tgt, atk, actId, db_, rngSeed_);
        if (res.outcome == CombatOutcome::Miss || res.outcome == CombatOutcome::Evade || res.outcome == CombatOutcome::PerfectEvade) {
            spawnFloatNum({tgt.pos.x, tgt.pos.y - 20.0f}, 0, false, false, 0.8f, true, res.outcome);
            applyCombatSideEffects(boss, tgt, res, false);
            continue;
        }
        if (res.outcome == CombatOutcome::WeaponBlock) {
            spawnFloatNum({tgt.pos.x, tgt.pos.y - 20.0f}, 0, false, false, 0.8f, false, CombatOutcome::WeaponBlock);
            applyCombatSideEffects(boss, tgt, res, false);
            if (res.counterDamage > 0 && boss.alive) {
                const int prevHp = boss.hp;
                boss.hp = std::max(0, boss.hp - res.counterDamage);
                spawnFloatNum({boss.pos.x, boss.pos.y - 16.0f}, res.counterDamage, false, false, 0.75f, false);
                if (checkMonsterLowHpTrigger(boss, prevHp)) return;
                if (boss.hp == 0) { handleMonsterKilled(tgt, boss); return; }
            }
            continue;
        }
        applyCombatSideEffects(boss, tgt, res, false);
        if (res.reflectDamage > 0 && boss.alive) {
            const int prevHp = boss.hp;
            boss.hp = std::max(0, boss.hp - res.reflectDamage);
            spawnFloatNum({boss.pos.x, boss.pos.y - 16.0f}, res.reflectDamage, false, false, 0.75f, false);
            if (checkMonsterLowHpTrigger(boss, prevHp)) return;
            if (boss.hp == 0) { handleMonsterKilled(tgt, boss); return; }
        }
        if (stun && tgt.hp > res.damage) {
            tgt.stunTimer = std::max(tgt.stunTimer, 1.0f);
        }
        if (applyDamageToPartyMember(boss, tgt, res.damage, res.outcome)) {
            return;
        }
    }
}

void GameApp::drawBossInternalDarkness(IRender2D& r, const Entity& boss, const WorldView& wv) const {
    // 1:1 CHARBOSS_DrawInternalDarkness @ 0x08007c: 3 jittered RGB(64,64,64) energy tether lines
    const Entity* tgt = nullptr;
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i] && party_[i].alive && party_[i].id == boss.bossTetherTargetId) {
            tgt = &party_[i];
            break;
        }
    }
    if (!tgt) return;
    const float x0 = (boss.pos.x - wv.camX) * wv.scale;
    const float y0 = (boss.pos.y - 16.0f - wv.camY) * wv.scale;
    const float x1 = (tgt->pos.x - wv.camX) * wv.scale;
    const float y1 = (tgt->pos.y - 10.0f - wv.camY) * wv.scale;
    const Color col{64, 64, 64, 210};
    for (int line = 0; line < 3; ++line) {
        const float jx = static_cast<float>((line - 1) * 2);
        const float jy = static_cast<float>(((line * 3) % 5) - 2);
        const int segs = 8;
        for (int s = 0; s < segs; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(segs);
            const float px = x0 + (x1 - x0) * t + jx;
            const float py = y0 + (y1 - y0) * t + jy;
            r.drawRect({px - 1.0f, py - 1.0f, 3.0f, 3.0f}, col);
        }
    }
}

void GameApp::killAllMonstersForTest() {
    for (auto& m : monsters_) {
        if (m.alive) {
            m.hp = 0;
            m.alive = false;
            defeatedEventMonsters_.insert(m.refId);
            quests_.onMonsterKilled(m.refId, db_);
        }
    }
}

bool GameApp::debugTriggerNpcTalk(uint16_t npcId) {
    auto cb = makeEventCallbacks();
    const Entity& hero = party_[activePartyIdx_];
    int htx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
    int hty = static_cast<int>(std::floor(hero.pos.y / 16.0f));
    EventTriggerContext ctx{map_.mapId(), htx, hty, false, false, static_cast<int>(npcId)};
    ctx.triggerReason = 1;
    if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
        mode_ = AppMode::Cutscene;
        return true;
    }
    return false;
}

void GameApp::applyWhirlPulse(Entity& pe) {
    std::array<uint32_t, 8> hitIds{};
    int hitCnt = 0;
    for (const auto& m : monsters_) {
        if (!m.alive || hitCnt >= 8 || !pe.isHostileTo(m) ||
            (phoneUi_ && !map_.collision().hasLineOfSight(pe.pos,m.pos))) continue;
        const float dx = m.pos.x - pe.pos.x;
        const float dy = m.pos.y - pe.pos.y;
        if (dx * dx + dy * dy <= 64.0f * 64.0f) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
    }
    for (int hi = 0; hi < hitCnt; ++hi) {
        for (auto& m : monsters_) {
            if (m.id == hitIds[static_cast<size_t>(hi)] && m.alive) {
                executeActUnitsOnTarget(pe, m, pe.activeSkillActId, pe.whirlSkillLv, true, true);
                break;
            }
        }
    }
}

// CHAR_Process (0x7f754) and CHAR_ProcessStormSwhirl (0x7ecec).
// Walk the crossed animation frames once, even when a tick spans multiple frames.
void GameApp::advanceActionEffects(int slot, float dt, bool scripted) {
    Entity& pe = party_[slot];
    if (!pe.alive || dt <= 0.0f) return;
    if (scripted) {
        if (pe.actorActionTimer <= 0.0f) return;
    } else if (!pe.activeSkillActId || (pe.state != CharState::SkillCast &&
               pe.state != CharState::SkillChannel && pe.state != CharState::Attack)) {
        return;
    }
    const int first = pe.animTimer == 0.0f ? 0 : static_cast<int>(pe.animTimer * 14.0f) + 1;
    const int last = static_cast<int>((pe.animTimer + dt) * 14.0f);
    if (first > last) return;
    const uint8_t requested = scripted ? pe.actorActionOverride : static_cast<uint8_t>(pe.activeSkillActId);
    uint8_t act = requested;
    AnimTypeInfo ai{};
    resolvePartyAnimParams(slot, requested, ai, act);
    if (!ai.valid || act != requested) return;
    const int dir = (pe.facing & 3) == 3 ? 1 : (pe.facing & 3);
    const bool spin = act == 20 || act == 149 || act == 183 || act == 187;
    if (spin && !scripted && pe.isImmobilized()) return;
    const int count = static_cast<int>(sprites_.characters().animationFrameCount(
        static_cast<uint16_t>(ai.animBaseChunk + dir), true));
    for (int frame = first; frame <= last && frame < count; ++frame) {
        const bool pulse = spin && frame % 4 == 2 && frame < count - 3;
        for (int track = 0; track < 2; ++track) {
            if (ai.effectBase[track] < 0) continue;
            if (!(pulse && track == 0) && frame != ai.effectFrame[track]) continue;
            const auto fx = EffectInfoData::actionTrack(ai.effectBase[track], pe.facing);
            const bool basic = !scripted && pe.state == CharState::Attack;
            spawnEffect(pe.pos, fx, pe.facing == 1, -1, 0, basic ? rangedVisualScale(act, false) : 1.0f);
        }
        if (pulse && !scripted) applyWhirlPulse(pe);
    }
}

namespace {
struct ReserveRows {
    std::array<int, MercenaryManager::kMaxReserveSlots> indices{};
    int count = 0;

    explicit ReserveRows(const MercenaryManager& manager) {
        const auto& slots = manager.reserveSlots();
        for (size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].occupied) indices[count++] = static_cast<int>(i);
        }
    }
};
} // namespace

std::vector<size_t> GameApp::visibleActiveQuestIndices() const {
    // 1:1 QUESTSYSTEM_GetUserQuestSize @0x9a768: exclude hidden system quests (flags & 0x20).
    std::vector<size_t> out;
    out.reserve(quests_.active.size());
    for (size_t i = 0; i < quests_.active.size(); ++i) {
        const QuestMetaInfo meta = db_.questMeta(quests_.active[i].questId);
        if ((meta.flags & 0x20u) == 0u) out.push_back(i);
    }
    return out;
}

const std::vector<uint16_t>& GameApp::completedJournalIds() const {
    uint64_t h = 14695981039346656037ULL;
    uint64_t xsum = 0;
    for (uint16_t qid : quests_.completed) xsum ^= (static_cast<uint64_t>(qid) * 1099511628211ULL + 0x9e3779b97f4a7c15ULL);
    h ^= xsum;
    h *= 1099511628211ULL;
    h ^= static_cast<uint64_t>(quests_.completed.size());
    if (h != completedQuestHash_) {
        completedQuestHash_ = h;
        completedQuestScratch_.clear();
        for (uint16_t qid : quests_.completed) {
            if ((db_.questMeta(qid).flags & 0x20u) == 0u) completedQuestScratch_.push_back(qid);
        }
        std::sort(completedQuestScratch_.begin(), completedQuestScratch_.end());
    }
    return completedQuestScratch_;
}

void GameApp::selectJournalEntry(bool completed,int index) {
    if(mode_!=AppMode::PauseMenu || pauseTab_!=4 || pauseDetailOpen_) return;
    pauseQuestShowCompleted_=completed;
    int count=int(completed?completedJournalIds().size():visibleActiveQuestIndices().size());
    pauseCursor_=std::clamp(index,0,std::max(0,count-1));
    pauseQuestScroll_=0;
}

void GameApp::cyclePartyAi(int index) {
    if(mode_!=AppMode::PauseMenu || pauseTab_!=3 || pauseMercPickerOpen_ ||
       index<0 || index>=3 || !partyPresent_[index]) return;
    setMenuCharIdx(index);
    party_[index].aiMode=nextPartyAi(party_[index],1);
    playSfxById(0);
}

void GameApp::focusReserveRow(int row) {
    if (mode_ != AppMode::PauseMenu || pauseTab_ != 3 || !pauseMercPickerOpen_) return;
    const int count = static_cast<int>(mercenaries_.occupiedCount());
    pauseMercCursor_ = std::clamp(row, 0, std::max(0, count - 1));
}

void GameApp::tick(float dt, const InputSnapshot& input, float elapsed) {
    // Dialogue input and text readability must not accelerate with fast-forward.
    const float uiDt = std::clamp(elapsed < 0.0f ? dt : elapsed, 0.0f, 0.1f);
    dt = std::clamp(dt, 0.0f, 0.1f);
    unequipErrorTime_ = mode_ == AppMode::PauseMenu && pauseTab_ == 1
        ? std::max(0.0f, unequipErrorTime_ - uiDt) : 0.0f;
    if (phoneUi_ && mode_ == AppMode::PauseMenu) dt = 0.0f;
    animTime_ += dt;
    if (phoneUi_ && climate_ && mode_==AppMode::Gameplay && !events_.active)
        daySeconds_=std::fmod(daySeconds_+uiDt,1200.0);
    if (flashAlpha_ > 0.0f) flashAlpha_ = std::max(0.0f, flashAlpha_ - uiDt * 2.4f);
    if (mode_ != AppMode::Cutscene) {
        dialogActorType_ = 255;
        dialogGuard_ = kDialogTransitionSec;
    }
    fadeAlpha_ += (fadeTarget_ - fadeAlpha_) * std::clamp(dt * 4.0f, 0.0f, 1.0f);
    if (portalCooldownSec_ > 0.0f) portalCooldownSec_ = std::max(0.0f, portalCooldownSec_ - dt);
    if (autoSaveCooldownSec_ > 0.0f) autoSaveCooldownSec_ = std::max(0.0f, autoSaveCooldownSec_ - dt);
    if (pendingAutoSave_ && autoSaveCooldownSec_ <= 0.0f && mode_ == AppMode::Gameplay && !eventCombatActive_) {
        if (phoneUi_) processCheckpoint();
        else autoSave(true);
    }
    inventory_.tickCooldowns(dt);
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        auto& prayerCd=party_[i].allySkillCooldowns[0];
        prayerCd=std::max(0.f,prayerCd-dt);
        if (i == activePartyIdx_) continue;
        for (auto& sc : party_[i].storedShortcuts)
            if (sc.cooldownSec > 0) sc.cooldownSec = std::max(0.0f, sc.cooldownSec - dt);
    }

    // Combat numbers keep fading across dialog, cutscene and menu returns.
    for (auto& pf : floatPool_) {
        if (!pf.active) continue;
        if (mode_ == AppMode::Cutscene) pf.fn.ttl = std::min(pf.fn.ttl, 0.18f);
        pf.fn.pos.y -= 24.0f * dt;
        pf.fn.ttl -= dt;
        if (pf.fn.ttl <= 0.0f) pf.active = false;
    }

    const bool attackJust = input.attack && !prevAttack_;
    const bool backJust = input.back && !prevBack_;
    const bool pauseActionXJust = input.pauseActionX && !prevPauseActionX_;
    const bool menuJust = input.menu && !prevMenu_;
    const bool pageJust = input.pageToggle && !prevPageToggle_;
    const bool prevTabJust = input.prevTab && !prevTab_;
    const bool autoBattleJust = input.autoBattleToggle && !prevAutoBattleToggle_;
    const bool cycleJust = input.cycleParty && !prevCycleParty_;
    if (!input.attack || attackJust) manualPassiveId_=0;
    if (phoneUi_ && !autoBattleEnabled_ && !input.attack) lockedTargetMonsterId_=0;
    prevAttack_ = input.attack;
    prevBack_ = input.back;
    prevPauseActionX_ = input.pauseActionX;
    prevMenu_ = input.menu;
    prevPageToggle_ = input.pageToggle;
    prevTab_ = input.prevTab;
    prevAutoBattleToggle_ = input.autoBattleToggle;
    prevCycleParty_ = input.cycleParty;

    if (mode_ == AppMode::Title) {
        if (!partyPresent_[menuCharIdx_]) setMenuCharIdx(activePartyIdx_);
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        if (titleSavePickerOpen_) {
            if (backJust) { titleSavePickerOpen_ = false; return; }
            if (pauseNavCooldown_ <= 0.0f) {
                if (input.moveY < -0.5f) { titleSaveSlot_ = (titleSaveSlot_ + visibleSaveSlots() - 1) % visibleSaveSlots(); pauseNavCooldown_ = 0.16f; }
                else if (input.moveY > 0.5f) { titleSaveSlot_ = (titleSaveSlot_ + 1) % visibleSaveSlots(); pauseNavCooldown_ = 0.16f; }
            }
            if (attackJust && slotExists(titleSaveSlot_)) {
                if (loadSlot(titleSaveSlot_)) {
                    titleSavePickerOpen_ = false;
                }
            }
            return;
        }
        if (pauseNavCooldown_ <= 0.0f && (input.moveY < -0.5f || input.moveY > 0.5f)) {
            if (anySaveExists()) {
                titleCursor_ = (titleCursor_ == 0) ? 1 : 0;
            } else {
                titleCursor_ = 0;
            }
            pauseNavCooldown_ = 0.18f;
        }
        if (attackJust || input.touchJustPressed) {
            if (titleCursor_ == 1 && anySaveExists()) {
                titleSavePickerOpen_ = true;
                titleSaveSlot_ = 0;
                for (int i = 0; i < 4; ++i) {
                    if (slotExists(i)) { titleSaveSlot_ = i; break; }
                }
            } else {
                classAdvance_.fill(0.0f); classDescElapsed_ = 0.0f;
                selectedClassId_ = 0;
                mode_ = AppMode::ClassSelect;
            }
        }
        return;
    }
    if (mode_ == AppMode::ClassSelect) {
        if (backJust) {
            titleSavePickerOpen_ = false;
            mode_ = AppMode::Title;
            return;
        }
        classDescElapsed_ += uiDt;
        constexpr float classStepSeconds = 0.2f;
        if ((input.moveX < -0.5f && portalCooldownSec_ <= 0.0f) || prevTabJust) {
            selectClass(selectedClassId_ - 1);
            portalCooldownSec_ = classStepSeconds;
        } else if ((input.moveX > 0.5f && portalCooldownSec_ <= 0.0f) || pageJust) {
            selectClass(selectedClassId_ + 1);
            portalCooldownSec_ = classStepSeconds;
        }
        // Keep interrupted steps continuous when the user changes direction.
        // UNVERIFIED timing uses the existing class navigation repeat interval.
        for (int i = 0; i < 6; ++i) {
            const float delta = (i == selectedClassId_ ? uiDt : -uiDt) / classStepSeconds;
            classAdvance_[i] = std::clamp(classAdvance_[i] + delta, 0.0f, 1.0f);
        }
        // Screen taps already pass through handleScreenTouch, including portrait taps.
        if (attackJust) {
            startNewGame(selectedClassId_);
        }
        return;
    }
    if (mode_!=AppMode::PauseMenu || pauseTab_!=4 || !pauseDetailOpen_) journalLayout_.id=-1;
    if (lastNotice_ != eventTipToast_) {
        lastNotice_ = eventTipToast_;
        noticeElapsed_ = 0.0f;
    }
    if (eventTipTimer_ > 0.0f && mode_ != AppMode::Title && mode_ != AppMode::ClassSelect &&
        !(mode_ == AppMode::PauseMenu && pauseConfirmation()) &&
        !(mode_ == AppMode::Cutscene && !events_.dialogText.empty())) {
        noticeElapsed_ += uiDt;
        eventTipTimer_ = std::max(0.0f, eventTipTimer_ - uiDt);
        if (eventTipTimer_ <= 0.0f) eventTipToast_.clear();
    }
    if (mode_ == AppMode::PauseMenu) {
        if (upgrade_.member>=0) {
            if (backJust || menuJust) finishSkillUpgrade(false);
            else if (attackJust) finishSkillUpgrade(true);
            return;
        }
        if (phoneTouch() && pauseTab_==5 && !phoneHome_ && (backJust || menuJust)) {
            phoneSystemBack_=true;
            setMode(AppMode::Gameplay);
            return;
        }
        if (phoneTouch() && !pauseConfirmation() && !pauseMercPickerOpen_) {
            if (phoneHome_ || phoneItem_) {
                if (backJust || menuJust) {
                    if (phoneItem_) { bookDrag_={}; phoneItem_ = false; use_={}; }
                    else setMode(AppMode::Gameplay);
                }
                return;
            }
            if (backJust && pauseSkillAction_ < 0 && !(pauseTab_ == 4 && pauseDetailOpen_)) {
                openPhonePage(-1);
                return;
            }
        }
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - uiDt);
        if (dropCount_ > 0) {
            if (backJust || menuJust) dropCount_ = 0;
            else if (attackJust) confirmDrop();
            else if (pauseNavCooldown_ <= 0 && std::abs(input.moveX) > 0.5f) {
                adjustDropCount(input.moveX > 0 ? 1 : -1);
                pauseNavCooldown_ = 0.12f;
            }
            return;
        }
        if (menuJust) {
            if (pauseConfirmation()) pauseDetailOpen_ = false;
            else setMode(AppMode::Gameplay);
            return;
        }
        if (backJust) {
            if (pauseSkillAction_ >= 0) pauseSkillAction_ = -1;
            else if (pauseMercPickerOpen_) pauseMercPickerOpen_ = false;
            else if (pauseTab_ == 5 && !pauseDetailOpen_ && systemPage_ != SystemPage::Root) {
                leaveSystemPage();
            }
            else if (pauseDetailOpen_) {
                if (pauseTab_ == 1) pauseCursor_ = 0;
                pauseDetailOpen_ = false;
            }
            else setMode(AppMode::Gameplay);
            return;
        }
        if (pauseTab_ == 5 && pauseDetailOpen_) {
            if (attackJust) activateSystemRow();
            return;
        }
        if (cycleJust && !pauseMercPickerOpen_) {
            for (int step = 1; step <= 3; ++step) {
                int next = (menuCharIdx_ + step) % 3;
                if (partyPresent_[next]) { setMenuCharIdx(next); break; }
            }
        }
        if (pauseSkillAction_ >= 0) {
            if (pauseActionXJust) {
                pauseSkillAction_ = -1;
                return;
            }
            const bool canBind = bindingSkillIndex() >= 0;
            if (!canBind) {
                pauseSkillAction_ = -1;
                return;
            }
            if (pageJust || prevTabJust) toggleShortcutPage();
            if (pauseNavCooldown_ <= 0.0f && std::abs(input.moveX) > 0.5f) {
                pauseSkillAction_ = (pauseSkillAction_ + (input.moveX > 0 ? 1 : 5)) % 6;
                pauseNavCooldown_ = 0.14f;
            }
            if (menuCharIdx_ < 0 || menuCharIdx_ >= 3 || !partyPresent_[menuCharIdx_]) {
                pauseSkillAction_ = -1;
                return;
            }
            if (attackJust) {
                const auto cls = static_cast<uint8_t>(party_[menuCharIdx_].classId);
                const auto& list = db_.activeSkillsForClass(cls);
                if (pauseCursor_ < static_cast<int>(list.size())) {
                    assignSkillToShortcut(list[pauseCursor_].actId, pauseSkillAction_);
                }
            }
            return;
        }
        if (pauseTab_ == 2 && pauseActionXJust) {
            openSkillBindMode();
            return;
        }
        if (pageJust || prevTabJust) setPauseTab((pauseTab_ + (pageJust ? 1 : 5)) % 6);
        const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
        if (pauseNavCooldown_ <= 0.0f) {
            if (pauseTab_ == 1) {
                // Equip 4-zone D-Pad navigation matching 07-pause-equip.html columns
                static constexpr int kEquipLeftSlots[4]  = {0, 4, 1, 5}; // Head, Body, Gloves, Boots
                static constexpr int kEquipRightSlots[4] = {6, 7, 2, 3}; // Weapon, Off-Hand, Neck, Ring
                if (!pauseDetailOpen_) {
                    int col = 0, row = 0;
                    for (int r = 0; r < 4; ++r) {
                        if (kEquipLeftSlots[r] == pauseCursor_) { col = 0; row = r; break; }
                        if (kEquipRightSlots[r] == pauseCursor_) { col = 1; row = r; break; }
                    }
                    if (input.moveX < -0.5f || input.moveX > 0.5f) {
                        pauseCursor_ = (col == 0) ? kEquipRightSlots[row] : kEquipLeftSlots[row];
                        pauseNavCooldown_ = 0.16f;
                    } else if (input.moveY < -0.5f) {
                        if (row > 0) pauseCursor_ = (col == 0) ? kEquipLeftSlots[row - 1] : kEquipRightSlots[row - 1];
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY > 0.5f) {
                        if (row < 3) pauseCursor_ = (col == 0) ? kEquipLeftSlots[row + 1] : kEquipRightSlots[row + 1];
                        else {
                            pauseDetailOpen_ = true;
                            pauseCursor_ = pauseBagPage_ * Inventory::kBagPageSize + (col == 0 ? 0 : 7);
                        }
                        pauseNavCooldown_ = 0.15f;
                    }
                } else {
                    const int bagPage = pauseCursor_ / Inventory::kBagPageSize;
                    const int localIdx = pauseCursor_ % Inventory::kBagPageSize;
                    if (input.moveX < -0.5f) {
                        if (localIdx % bagColumns > 0) pauseCursor_ -= 1;
                        else {
                            const int prevPage = bagPage > 0 ? bagPage - 1 : Inventory::kBagPages - 1;
                            pauseCursor_ = prevPage * Inventory::kBagPageSize + (localIdx >= bagColumns ? bagColumns : 0) + (bagColumns - 1);
                        }
                        pauseBagPage_ = pauseCursor_ / Inventory::kBagPageSize;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveX > 0.5f) {
                        if (localIdx % bagColumns < bagColumns - 1) pauseCursor_ += 1;
                        else {
                            const int nextPage = (bagPage + 1) % Inventory::kBagPages;
                            pauseCursor_ = nextPage * Inventory::kBagPageSize + (localIdx >= bagColumns ? bagColumns : 0);
                        }
                        pauseBagPage_ = pauseCursor_ / Inventory::kBagPageSize;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY < -0.5f) {
                        if (localIdx >= bagColumns) pauseCursor_ -= bagColumns;
                        else {
                            pauseDetailOpen_ = false;
                            pauseCursor_ = (localIdx < 4) ? 5 : 3; // Boots or Ring
                        }
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY > 0.5f) {
                        if (localIdx < bagColumns) pauseCursor_ += bagColumns;
                        pauseNavCooldown_ = 0.15f;
                    }
                }
            } else if (pauseTab_ == 2) {
                // 8x1 Active (top row) <-> 8x1 Passive (bottom row) matching 08-pause-skill.html
                const int nActive = std::min(8, static_cast<int>(db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()));
                const int nPassive = std::min(8, static_cast<int>(db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()));
                const int nCur = (pauseSkillPane_ == 0) ? nActive : nPassive;
                if (input.moveX < -0.5f) {
                    if (pauseCursor_ > 0) pauseCursor_ -= 1;
                    pauseNavCooldown_ = 0.14f;
                } else if (input.moveX > 0.5f) {
                    if (pauseCursor_ + 1 < nCur) pauseCursor_ += 1;
                    pauseNavCooldown_ = 0.14f;
                } else if (input.moveY < -0.5f && pauseSkillPane_ == 1 && nActive > 0) {
                    pauseSkillPane_ = 0;
                    pauseCursor_ = std::min(pauseCursor_, nActive - 1);
                    pauseNavCooldown_ = 0.15f;
                } else if (input.moveY > 0.5f && pauseSkillPane_ == 0 && nPassive > 0) {
                    pauseSkillPane_ = 1;
                    pauseCursor_ = std::min(pauseCursor_, nPassive - 1);
                    pauseNavCooldown_ = 0.15f;
                }
            } else if (pauseTab_ == 4 && pauseDetailOpen_) {
                if (input.moveY < -0.5f) {
                    pauseQuestScroll_ = std::max(0, pauseQuestScroll_ - 1);
                    pauseNavCooldown_ = 0.12f;
                } else if (input.moveY > 0.5f) {
                    pauseQuestScroll_ = std::min(pauseQuestMaxScroll_, pauseQuestScroll_ + 1);
                    pauseNavCooldown_ = 0.12f;
                }
            } else if (pauseTab_ == 4 && !pauseDetailOpen_ && (input.moveX < -0.5f || input.moveX > 0.5f)) {
                pauseQuestShowCompleted_ = !pauseQuestShowCompleted_;
                pauseCursor_ = 0;
                pauseNavCooldown_ = 0.18f;
            } else if (pauseTab_ == 3 && pauseMercPickerOpen_) {
                if (mercenaries_.occupiedCount() == 0) {
                    if (attackJust) pauseMercPickerOpen_ = false;
                    return;
                }
                if (input.moveX < -0.5f || input.moveX > 0.5f) {
                    toggleReserveTarget();
                    pauseNavCooldown_ = 0.16f;
                } else if (input.moveY < -0.5f) {
                    pauseMercCursor_ = std::max(0, pauseMercCursor_ - 1);
                    pauseNavCooldown_ = 0.14f;
                } else if (input.moveY > 0.5f) {
                    pauseMercCursor_ += 1;
                    pauseNavCooldown_ = 0.14f;
                }
            } else if (pauseTab_ == 3 && (input.moveX < -0.5f || input.moveX > 0.5f) &&
                       pauseCursor_ >= 0 && pauseCursor_ < 3 && partyPresent_[pauseCursor_]) {
                auto& member=party_[pauseCursor_];
                member.aiMode=nextPartyAi(member,input.moveX>0.5f ? 1 : -1);
                pauseNavCooldown_ = 0.18f;
            } else if (pauseTab_ == 5 && systemPage_ == SystemPage::Slots &&
                       (input.moveX < -0.5f || input.moveX > 0.5f)) {
                pauseSaveSlot_ = (pauseSaveSlot_ + (input.moveX > 0.5f ? 1 : visibleSaveSlots()-1)) % visibleSaveSlots();
                pauseNavCooldown_ = 0.16f;
            } else {
                if (input.moveX < -0.5f) {
                    setPauseTab((pauseTab_ + 5) % 6);
                    pauseNavCooldown_ = 0.18f;
                } else if (input.moveX > 0.5f) {
                    setPauseTab((pauseTab_ + 1) % 6);
                    pauseNavCooldown_ = 0.18f;
                } else if (input.moveY < -0.5f) {
                    pauseCursor_ = std::max(0, pauseCursor_ - 1);
                    pauseNavCooldown_ = 0.15f;
                } else if (input.moveY > 0.5f) {
                    pauseCursor_ += 1;
                    pauseNavCooldown_ = 0.15f;
                }
            }
        }
        if (pauseTab_ == 0) pauseCursor_ = std::clamp(pauseCursor_, 0, 4);
        else if (pauseTab_ == 1) {
            pauseCursor_ = std::clamp(pauseCursor_, 0, pauseDetailOpen_ ? Inventory::kMaxBagSlots - 1 : 7);
            if (pauseDetailOpen_) pauseBagPage_ = pauseCursor_ / Inventory::kBagPageSize;
        }
        else if (pauseTab_ == 2) {
            const auto& skList = (pauseSkillPane_ == 0)
                ? db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId))
                : db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
            pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, std::min(7, static_cast<int>(skList.size()) - 1)));
        }
        else if (pauseTab_ == 3) {
            if (pauseMercPickerOpen_) {
                const int occ = static_cast<int>(mercenaries_.occupiedCount());
                pauseMercCursor_ = std::clamp(pauseMercCursor_, 0, std::max(0, occ - 1));
            } else {
                pauseCursor_ = std::clamp(pauseCursor_, 0, 3);
                if (pauseCursor_ < 3 && partyPresent_[pauseCursor_] && menuCharIdx_ != pauseCursor_)
                    setMenuCharIdx(pauseCursor_);
            }
        }
        else if (pauseTab_ == 4) {
            size_t qCount = pauseQuestShowCompleted_ ? completedJournalIds().size() : visibleActiveQuestIndices().size();
            pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(qCount) - 1));
        }
        else if (pauseTab_ == 5) pauseCursor_ = std::clamp(pauseCursor_, 0, systemRowCount() - 1);

        if (attackJust) {
            if (pauseTab_ == 0) {
                selectPauseStat(pauseCursor_, true);
            } else if (pauseTab_ == 1) {
                if (!pauseDetailOpen_) {
                    if (inventory_.equipped[ci][pauseCursor_] > 0) {
                        unequipFromPause(ci, pauseCursor_);
                    } else {
                        pauseDetailOpen_ = true;
                        pauseCursor_ = pauseBagPage_ * Inventory::kBagPageSize;
                    }
                } else {
                    useOrEquipBagIndexForChar(inventory_.bagIndexForCell(pauseCursor_), ci);
                }
            } else if (pauseTab_ == 2) {
                const auto& skills = (pauseSkillPane_ == 0)
                    ? db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId))
                    : db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
                if (pauseCursor_ < static_cast<int>(skills.size())) {
                    const auto& sk = skills[pauseCursor_];
                    const std::string block = skillUpgradeBlock(ci, sk.actId, sk.maxLevel);
                    if (block.empty()) {
                        requestSkillUpgrade(ci,sk.actId);
                    } else if (bindingSkillIndex() >= 0) {
                        openSkillBindMode();
                    } else {
                        eventTipToast_ = block;
                        eventTipTimer_ = 1.8f;
                        playSfxById(2);
                    }
                }
            } else if (pauseTab_ == 3) {
                if (pauseMercPickerOpen_) {
                    if (mercenaries_.occupiedCount() == 0) {
                        pauseMercPickerOpen_ = false;
                        return;
                    }
                    const ReserveRows reserveRows(mercenaries_);
                    if (pauseMercCursor_ >= 0 && pauseMercCursor_ < reserveRows.count) {
                        const int targetSlot = reserveTargetSlot();
                        if (swapReserveMercenary(reserveRows.indices[static_cast<size_t>(pauseMercCursor_)], targetSlot)) {
                            eventTipToast_ = "Swapped mercenary into Slot " + std::to_string(targetSlot + 1);
                            eventTipTimer_ = 1.8f;
                            pauseMercPickerOpen_ = false;
                        }
                    }
                } else if (pauseCursor_ == 3) {
                    pauseMercPickerOpen_ = true;
                    pauseMercCursor_ = 0;
                } else if (partyPresent_[pauseCursor_] && !switchPartyMember(pauseCursor_)) {
                    eventTipToast_ = party_[pauseCursor_].name + " is fallen";
                    eventTipTimer_ = 1.6f;
                    playSfxById(2);
                }
            } else if (pauseTab_ == 4) {
                size_t qCount = pauseQuestShowCompleted_ ? completedJournalIds().size() : visibleActiveQuestIndices().size();
                if (qCount > 0) {
                    pauseDetailOpen_ = !pauseDetailOpen_;
                    pauseQuestScroll_ = 0;
                }
            } else if (pauseTab_ == 5) {
                activateSystemRow();
            }
        }
        return;
    }
    if (mode_ == AppMode::Cutscene) {
        map_.updateWeather(dt);
        bool anyActorMoving = false;
        auto stepCutsceneWalk = [&](Entity& e) {
            if (!e.hasCutsceneMove) return;
            float dx = e.cutsceneTarget.x - e.pos.x;
            float dy = e.cutsceneTarget.y - e.pos.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            // Discard loading stalls without overriding the selected fast-forward speed.
            const float step = e.cutsceneMoveSpeed * std::min(dt, 0.075f);
            if (dist <= std::max(1.5f, step)) {
                e.prevPos = e.cutsceneTarget;
                e.pos = e.cutsceneTarget;
                e.hasCutsceneMove = false;
                e.isMoving = false;
            } else {
                e.prevPos = e.pos;
                e.pos.x += (dx / dist) * step;
                e.pos.y += (dy / dist) * step;
                if (std::abs(dx) > std::abs(dy)) e.facing = (dx < 0.0f) ? 1 : 3;
                else e.facing = (dy < 0.0f) ? 2 : 0;
                e.isMoving = true;
                anyActorMoving = true;
            }
        };
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            stepCutsceneWalk(party_[i]);
            advanceActionEffects(i, dt, true);
            if (party_[i].actorActionTimer > 0.0f) party_[i].actorActionTimer = std::max(0.0f, party_[i].actorActionTimer - dt);
            party_[i].animTimer += dt;
        }
        for (auto& n : npcs_) {
            stepCutsceneWalk(n);
            if (n.actorActionTimer > 0.0f) n.actorActionTimer = std::max(0.0f, n.actorActionTimer - dt);
            n.animTimer += dt;
        }
        if (events_.activeSpeakerType==1 && !events_.dialogText.empty()) {
            for (auto& m:monsters_) if (m.alive && m.refId==events_.activeSpeakerId) {
                m.sceneParticipant=true;
                break;
            }
        }
        for (auto& m : monsters_) {
            if (!m.alive) continue;
            stepCutsceneWalk(m);
            if (m.actorActionTimer > 0.0f) m.actorActionTimer = std::max(0.0f, m.actorActionTimer - dt);
            m.animTimer += dt;
        }
        for (auto& ef : effectPool_) {
            if (!ef.active) continue;
            ef.age += dt;
            if (ef.age >= ef.duration) ef.active = false;
        }
        if (!events_.active) {
            onCutsceneEnded(0.8f);
            return;
        }
        updateDialogCamera(uiDt);
        if (events_.waitingForMove || events_.waitingForTimer) {
            cutsceneWaitTimer_ = std::max(0.0f, cutsceneWaitTimer_ - dt);
            if (!anyActorMoving && panRemaining_ <= 0.0f && (events_.waitingForMove || cutsceneWaitTimer_ <= 0.0f)) {
                auto cb = makeEventCallbacks();
                if (events_.waitingForMove) events_.resumeAfterMove(db_, cb);
                else events_.resumeAfterWait(db_, cb);
                dialogGuard_ = kDialogTransitionSec;
                if (!events_.active) onCutsceneEnded(0.8f);
            }
            return;
        }
        if (events_.dialogText.empty() && events_.choices.empty()) {
            auto cb = makeEventCallbacks();
            events_.advanceDialog(db_, cb);
            dialogGuard_ = kDialogTransitionSec;
            if (!events_.active) onCutsceneEnded(0.8f);
            return;
        }
        if (events_.isDbEvent() && !events_.dialogText.empty())
            events_.pageSeconds = std::min(30.0f, events_.pageSeconds + uiDt);
        dialogGuard_ = std::max(0.0f, dialogGuard_ - uiDt);
        if (!events_.choices.empty()) {
            if (revivalQuote_ >= 0 && backJust) {
                resolveRevival(false);
                return;
            }
            const int nChoices = static_cast<int>(events_.choices.size());
            if (input.moveY < -0.5f && portalCooldownSec_ <= 0.0f) {
                events_.selectedChoiceIdx = (events_.selectedChoiceIdx + nChoices - 1) % nChoices;
                portalCooldownSec_ = 0.18f;
            } else if (input.moveY > 0.5f && portalCooldownSec_ <= 0.0f) {
                events_.selectedChoiceIdx = (events_.selectedChoiceIdx + 1) % nChoices;
                portalCooldownSec_ = 0.18f;
            }
            if (attackJust) selectDialogChoice(events_.selectedChoiceIdx);
            return;
        }
        // A always advances dialog (never auto-locked to skip); B only cancels non-story NPC chat
        if (attackJust || input.touchJustPressed) {
            advanceCutsceneDialog();
        } else if (backJust) {
            cancelNpcChatIfAllowed();
        }
        return;
    }
    if (mode_ == AppMode::WorldMap) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        const bool mapToggleJust = input.mapToggle && !prevMapToggle_;
        prevMapToggle_ = input.mapToggle;
        if (pauseNavCooldown_ <= 0.0f) {
            int dir = -1;
            if (input.moveY < -0.5f) dir = 0;
            else if (input.moveY > 0.5f) dir = 1;
            else if (input.moveX < -0.5f) dir = 2;
            else if (input.moveX > 0.5f) dir = 3;
            if (dir >= 0) {
                worldMapFocusNode_ = db_.worldMapNextNode(worldMapFocusNode_, dir);
                pauseNavCooldown_ = 0.16f;
            }
        }
        if (attackJust) {
            triggerWorldMapWarp();
        } else if (backJust || menuJust || mapToggleJust) {
            mode_ = AppMode::Gameplay;
        }
        return;
    }
    if (mode_ == AppMode::Shop) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        const int maxCount = shop_.isStorageMode()
            ? (shop_.tabMode() == 0 ? static_cast<int>(inventory_.bag.size()) : static_cast<int>(inventory_.storage.size()))
            : (shop_.tabMode() == 0 ? static_cast<int>(shop_.catalogCount()) : static_cast<int>(inventory_.bag.size()));
        if (prevTabJust) {
            shop_.setTabMode(shop_.tabMode() - 1);
            pauseNavCooldown_ = 0.16f;
        } else if (pageJust) {
            shop_.setTabMode(shop_.tabMode() + 1);
            pauseNavCooldown_ = 0.16f;
        } else if (pauseNavCooldown_ <= 0.0f) {
            if (input.moveX < -0.5f) {
                shop_.setTabMode(shop_.tabMode() - 1);
                pauseNavCooldown_ = 0.18f;
            } else if (input.moveX > 0.5f) {
                shop_.setTabMode(shop_.tabMode() + 1);
                pauseNavCooldown_ = 0.18f;
            } else if (input.moveY < -0.5f) {
                shop_.setCursor(shop_.cursor() - 1, maxCount);
                pauseNavCooldown_ = 0.14f;
            } else if (input.moveY > 0.5f) {
                shop_.setCursor(shop_.cursor() + 1, maxCount);
                pauseNavCooldown_ = 0.14f;
            }
        }
        if (attackJust) {
            if (shop_.isStorageMode()) {
                if (shop_.tabMode() == 0) {
                    if (inventory_.depositToStorage(shop_.cursor())) {
                        eventTipToast_ = "Deposited to storage";
                        shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
                    } else eventTipToast_ = "Storage full";
                } else {
                    if (inventory_.withdrawFromStorage(shop_.cursor())) {
                        eventTipToast_ = "Withdrawn from storage";
                        shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.storage.size()));
                    } else eventTipToast_ = "Bag full";
                }
                eventTipTimer_ = 1.6f;
            } else if (shop_.tabMode() == 0) {
                if (shop_.buySelected(inventory_, db_, rngSeed_)) {
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
                }
            } else if (shop_.tabMode() == 1) {
                if (shop_.sellBagIndex(shop_.cursor(), inventory_, db_)) {
                    shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
                }
            } else {
                investigateItem(shop_.cursor());
            }
            if (!shop_.statusMessage().empty()) {
                eventTipToast_ = shop_.statusMessage();
                eventTipTimer_ = 1.6f;
            }
        } else if (input.castSlot[0] && !shop_.isStorageMode() && shop_.tabMode() == 2) {
            shop_.enchantBagIndex(shop_.cursor(), inventory_, db_, rngSeed_);
            if (!shop_.statusMessage().empty()) {
                eventTipToast_ = shop_.statusMessage();
                eventTipTimer_ = 1.8f;
            }
        } else if (backJust || menuJust) {
            shop_.close();
            mode_ = AppMode::Gameplay;
        }
        return;
    }
    if (mode_ == AppMode::Mixture) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        if (pauseNavCooldown_ <= 0.0f) {
            if (input.moveY < -0.5f) {
                mixture_.selectRecipe(mixture_.cursor() - 1);
                pauseNavCooldown_ = 0.14f;
            } else if (input.moveY > 0.5f) {
                mixture_.selectRecipe(mixture_.cursor() + 1);
                pauseNavCooldown_ = 0.14f;
            }
        }
        if (attackJust) {
            if (mixture_.craft(mixture_.cursor(), inventory_, db_, rngSeed_)) {
                quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
            }
            if (!mixture_.statusMessage().empty()) {
                eventTipToast_ = mixture_.statusMessage();
                eventTipTimer_ = 1.8f;
            }
        } else if (backJust || menuJust) {
            mixture_.close();
            mode_ = AppMode::Gameplay;
        }
        return;
    }
    if (mode_ == AppMode::GameOver) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        if (pauseNavCooldown_ <= 0.0f && (input.moveY < -0.5f || input.moveY > 0.5f)) {
            wipeOutCursor_ = (wipeOutCursor_ == 0) ? 1 : 0;
            pauseNavCooldown_ = 0.16f;
        }
        if (attackJust) {
            handleWipeOutAction(wipeOutCursor_ == 1);
        } else if (backJust) {
            handleWipeOutAction(false);
        }
        return;
    }
    if (mode_ != AppMode::Gameplay) return;

    if (menuJust) {
        setMode(AppMode::PauseMenu);
        return;
    }
    const bool mapToggleEdge = input.mapToggle && !prevMapToggle_;
    prevMapToggle_ = input.mapToggle;
    if (mapToggleEdge) {
        openWorldMap();
        return;
    }
    if (autoBattleJust) {
        autoBattleEnabled_ = !autoBattleEnabled_;
        eventTipToast_ = autoBattleEnabled_ ? "Auto-Battle: ON" : "Auto-Battle: OFF";
        eventTipTimer_ = 1.6f;
    }

    // Tick timed active buffs, states & periodic DoT/HoT on party members
    bool anyPartyBuffExpired = false;
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        auto& buffs = party_[i].buffs;
        const size_t beforeCount = buffs.size();
        for (auto& b : buffs) b.remainingSec -= dt;
        buffs.erase(std::remove_if(buffs.begin(), buffs.end(),
                                   [](const ActiveBuff& b) { return b.remainingSec <= 0.0f; }),
                    buffs.end());
        if (buffs.size() != beforeCount) anyPartyBuffExpired = true;
        tickEntityStatesAndDots(party_[i], dt, false);
        if (mode_ != AppMode::Gameplay) return;
    }
    if (anyPartyBuffExpired) {
        recomputePartyStats();
    }

    // 1:1 CHARSYSTEM_Process @0x8435e + CHARSYSTEM_ProcessAttributeRegen @0x841ac (every 30 frames / ~3.0s)
    regenTimerSec_ += dt;
    if (regenTimerSec_ >= 3.0f) {
        regenTimerSec_ -= 3.0f;
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i] || !party_[i].alive || party_[i].hp <= 0) continue;
            const int hpR = party_[i].getAttr(23);
            const int mpR = party_[i].getAttr(24);
            if (hpR > 0) party_[i].hp = std::min(party_[i].stats.maxHp, party_[i].hp + hpR);
            if (mpR > 0) party_[i].mp = std::min(party_[i].stats.maxMp, party_[i].mp + mpR);
        }
        decayMonsterHate();
    }

    // QoL #1: Out-of-combat smooth HP & MP auto-regen after > 10s outside battle (~4.4%/sec, zero float spam)
    {
        bool anyAggro = eventCombatActive_;
        if (!anyAggro) {
            for (const auto& m : monsters_) {
                if (m.alive && m.aggroed) { anyAggro = true; break; }
            }
        }
        if (anyAggro) {
            resetOutOfCombatTimer();
        } else {
            outOfCombatTimer_ += dt;
            if (outOfCombatTimer_ >= 10.0f) {
                outOfCombatRegenAccum_ += dt;
                while (outOfCombatRegenAccum_ >= 0.5f) {
                    outOfCombatRegenAccum_ -= 0.5f;
                    for (int i = 0; i < 3; ++i) {
                        if (!partyPresent_[i] || !party_[i].alive || party_[i].hp <= 0) continue;
                        Entity& pm = party_[i];
                        if (pm.hp < pm.stats.maxHp) {
                            const int stepHp = std::max(1, (pm.stats.maxHp * 22) / 1000);
                            pm.hp = std::min(pm.stats.maxHp, pm.hp + stepHp);
                        }
                        if (pm.mp < pm.stats.maxMp) {
                            const int stepMp = std::max(1, (pm.stats.maxMp * 22) / 1000);
                            pm.mp = std::min(pm.stats.maxMp, pm.mp + stepMp);
                        }
                    }
                }
            }
        }
    }

    if (cycleJust) {
        for (int step = 1; step <= 3; ++step) {
            int next = (activePartyIdx_ + step) % 3;
            if (switchPartyMember(next)) break;
        }
    }

    Entity& hero = party_[activePartyIdx_];
    hero.prevPos = hero.pos;
    map_.updateWeather(dt);
    if (phoneUi_ && trackedQuest_>=0 && !eventCombatActive_ &&
        (guide_.map!=map_.mapId() || (guide_.refresh-=uiDt)<=0)) refreshQuestGuide();
    groundLoot_.tick(uiDt);
    if (!pendingQuestItems_.empty() && (retryGrantSec_ -= uiDt) <= 0.0f) {
        retryGrantSec_ = 0.5f;
        for (auto it = pendingQuestItems_.begin(); it != pendingQuestItems_.end();) {
            const uint16_t id = *it;
            if (!inventory_.addItem(id, 1, &db_)) { ++it; continue; }
            it = pendingQuestItems_.erase(it);
            quests_.onItemChanged(id, inventory_.itemCount(id), db_, events_.completedEvents);
            groundLoot_.pushPickupMsg("Got " + db_.itemName(id));
        }
    }
    for (auto& pickup : questPickups_) {
        if (pickup.taken) continue;
        const float dx = hero.pos.x - pickup.pos.x, dy = hero.pos.y - pickup.pos.y;
        if (dx * dx + dy * dy > 18.0f * 18.0f) continue;
        if (quests_.questState(pickup.quest) != 1) { pickup.taken = true; continue; }
        if (!inventory_.addItem(pickup.item, 1, &db_)) {
            if (eventTipTimer_ <= 0.0f) {
                eventTipToast_ = "Quest bag full";
                eventTipTimer_ = 1.6f;
                noticeElapsed_ = 0.0f;
            }
            break;
        }
        pickup.taken = true;
        const int count = inventory_.itemCount(pickup.item);
        const bool ready = quests_.onItemChanged(pickup.item, count, db_, events_.completedEvents);
        groundLoot_.pushPickupMsg("Got " + db_.itemName(pickup.item));
        if (count >= pickup.needed) {
            for (auto& other : questPickups_)
                if (other.quest == pickup.quest && other.item == pickup.item) other.taken = true;
        }
        if (ready) {
            eventTipToast_ = "Quest objective complete!";
            noticeElapsed_ = 0.0f;
            eventTipTimer_ = 3.0f;
        }
    }
    {
        GroundDrop picked{};
        while (groundLoot_.tryPickupNearest(hero.pos, 18.0f, picked)) {
            if (picked.isGold) {
                inventory_.gold += picked.goldAmount;
                groundLoot_.pushPickupMsg("Got +" + std::to_string(picked.goldAmount) + " G");
                playSfxById(2);
                continue;
            }
            bool added = false;
            if (picked.original.itemId) {
                added=inventory_.addItemStack(picked.original,&db_);
            } else if (db_.itemEquipSlot(picked.itemId) >= 0) {
                ItemStack inst;
                inst.itemId = picked.itemId;
                inst.count = 1;
                inst.uid = Inventory::nextItemUid(rngSeed_);
                inst.grade = Inventory::rollItemGrade(picked.itemId, 1, db_, rngSeed_);
                Inventory::rollItemOptions(inst, db_, rngSeed_);
                added = inventory_.addItemStack(inst, &db_);
            } else {
                added = inventory_.addItem(picked.itemId, picked.count, &db_);
            }
            if (added) {
                const bool qDone = quests_.onItemChanged(picked.itemId, inventory_.itemCount(picked.itemId), db_, events_.completedEvents);
                std::string nm = db_.itemName(picked.itemId);
                if (nm.empty()) nm = "Item";
                groundLoot_.pushPickupMsg("Got " + nm +
                                          (picked.count > 1 ? (" x" + std::to_string(picked.count)) : "") +
                                          formatQuestCollectProgress(picked.itemId));
                if (qDone) {
                    eventTipToast_ = "Quest objective complete!";
                    eventTipTimer_ = 3.0f;
                }
            } else {
                // Bag full: return drop to ground so nothing is lost (never re-drop backpack items)
                if (!GameDatabase::isBackpackItem(picked.itemId)) {
                    groundLoot_.restorePickup(picked);
                }
                groundLoot_.pushPickupMsg("Bag is full!");
                break;
            }
        }
    }
    if (hero.atkCooldown > 0.0f) hero.atkCooldown = std::max(0.0f, hero.atkCooldown - dt);
    // A change of leader must not freeze the previous caster in a channel.
    for (int slot = 0; slot < 3; ++slot) {
        Entity& member = party_[slot];
        if (!partyPresent_[slot] || member.stateTimer <= 0.0f) continue;
        member.stateTimer = std::max(0.0f, member.stateTimer - dt);
        if (member.stateTimer <= 0.0f &&
            (member.state == CharState::Attack || member.state == CharState::SkillCast ||
             member.state == CharState::SkillChannel || member.state == CharState::Hitstun)) {
            member.state = CharState::Idle;
            member.activeSkillActId = 0;
        }
    }

    // The phone stick scales radially. Keep its activation distance constant while turning.
    const bool manualMove = input.hasMoveInput(phoneUi_);
    // Cancel only the controlled character's wind-up. Shots in flight still land.
    if (manualMove) {
        if (pendingStrike_.active && !pendingStrike_.isSkill && pendingStrike_.attackerPartyIdx == activePartyIdx_) {
            pendingStrike_.active = false;
        }
        if (hero.state == CharState::Attack) {
            hero.state = CharState::Idle;
            hero.attackAnimTimer = 0.0f;
            hero.stateTimer = 0.0f;
            hero.activeSkillActId = 0;
        }
    }
    if (pendingStrike_.active) {
        pendingStrike_.timer -= dt;
        if (pendingStrike_.timer <= 0.0f) {
            PendingStrike ps = pendingStrike_;
            pendingStrike_.active = false;
            const int slot = std::clamp(ps.attackerPartyIdx, 0, 2);
            Entity& atk = party_[slot];
            ActSkillData meta = db_.actSkillMeta(ps.actId, ps.skillLv);
            const bool canStrike=partyPresent_[slot] && atk.alive && atk.hp>0 &&
                (!phoneUi_ || ps.isSkill ||
                std::any_of(monsters_.begin(),monsters_.end(),[&](const Entity& m){
                    if (!m.alive || m.id!=ps.targetMonsterId) return false;
                    const bool ranged=meta.isProjectile || (atk.classId>=3 && atk.classId<=5);
                    return std::hypot(m.pos.x-atk.pos.x,m.pos.y-atk.pos.y)<=basicReach(phoneUi_,ranged) &&
                        clearAttackLine(atk,m.pos,ranged);
                }));
            if (canStrike && meta.isProjectile) {
                int16_t projEff = (meta.castEffectId3 >= 0) ? meta.castEffectId3
                                : ((atk.classId == 4 || atk.classId == 5) ? static_cast<int16_t>(40) : static_cast<int16_t>(47));
                spawnProjectile(atk.pos, ps.targetMonsterId, ps.attackerPartyIdx, ps.actId, ps.skillLv, ps.isSkill, projEff);
            } else if (canStrike) {
                for (auto& m : monsters_) {
                    if (m.id == ps.targetMonsterId && m.alive) {
                        dealDamageToMonster(atk, m, ps.isSkill ? &meta : nullptr, ps.skillLv);
                        if (ps.isDoubleAtk && m.alive) {
                            dealDamageToMonster(atk, m, nullptr, 1);
                        }
                        break;
                    }
                }
            }
        }
    }
    updateProjectiles(dt);
    if (mode_!=AppMode::Gameplay || !hero.alive || hero.hp<=0) return;
    updateSummon(dt);

    const bool moveLocked = (hero.state == CharState::Attack || hero.state == CharState::SkillChannel || hero.state == CharState::SkillCast || hero.state == CharState::Hitstun ||
                             hero.state == CharState::Dead || hero.state == CharState::EventPose ||
                             hero.isImmobilized());
    const float stride = (!phoneUi_ && !moveLocked && manualMove && input.back) ? 1.5f : 1.0f;
    const float heroActualSpd = hero.moveSpeed * computeMoveSpeedPct(hero, db_) * stride;
    if (!moveLocked && manualMove) {
        float mx = input.moveX;
        float my = input.moveY;
        const float mag = std::sqrt(mx * mx + my * my);
        if (mag > 1.0f) { mx /= mag; my /= mag; }
        Vec2 delta{mx * heroActualSpd * dt, my * heroActualSpd * dt};
        const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(delta.x), std::abs(delta.y)) / 6.0f)));
        for (int step = 0; step < steps; ++step) {
            Vec2 next = map_.collision().moveWithSlide(hero.pos, {delta.x / steps, delta.y / steps});
            if (!isBlockedBySolidNpc(hero.pos, next, &hero)) {
                hero.pos = next;
            } else {
                Vec2 tx = map_.collision().moveWithSlide(hero.pos, {delta.x / steps, 0.0f});
                if (!isBlockedBySolidNpc(hero.pos, tx, &hero)) hero.pos = tx;
                Vec2 ty = map_.collision().moveWithSlide(hero.pos, {0.0f, delta.y / steps});
                if (!isBlockedBySolidNpc(hero.pos, ty, &hero)) hero.pos = ty;
            }
        }
        // 1:1 libgame.so facing: 0=DOWN, 1=LEFT, 2=UP, 3=RIGHT
        if (std::abs(mx) > std::abs(my)) hero.facing = (mx < 0.0f) ? 1 : 3;
        else hero.facing = (my < 0.0f) ? 2 : 0;
        hero.state = CharState::Walk;
        if (lockedTargetMonsterId_ != 0) {
            bool keep = false;
            for (const auto& m : monsters_) {
                if (m.id == lockedTargetMonsterId_ && m.alive) {
                    float dx = m.pos.x - hero.pos.x;
                    float dy = m.pos.y - hero.pos.y;
                    if (dx * dx + dy * dy <= 180.0f * 180.0f) keep = true;
                    break;
                }
            }
            if (!keep) lockedTargetMonsterId_ = 0;
        }
    } else if (!moveLocked && !manualMove && lockedTargetMonsterId_ != 0 &&
               (!phoneUi_ || (autoBattleEnabled_ && !input.attack && !input.interact))) {
        Entity* lockTgt = nullptr;
        for (auto& m : monsters_) {
            if (m.id == lockedTargetMonsterId_ && m.alive &&
                (!phoneUi_ || !isUnprovokedPassive(m))) { lockTgt = &m; break; }
        }
        if (lockTgt) {
            float dx = lockTgt->pos.x - hero.pos.x;
            float dy = lockTgt->pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 <= 175.0f * 175.0f) {
                const uint8_t heroAtkAct = db_.basicAttackActId(hero.classId, inventory_.equipped[activePartyIdx_][6]);
                const ActSkillData heroAtkMeta = db_.actSkillMeta(heroAtkAct, 1);
                const bool isRanged = heroAtkMeta.isProjectile || hero.classId == 3 || hero.classId == 4 || hero.classId == 5;
                const float desiredRange = isRanged ? 94.f : (phoneUi_ ? 48.f : 38.f);
                const bool hasLos = clearAttackLine(hero,lockTgt->pos,isRanged);
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (d2 > desiredRange * desiredRange || !hasLos) {
                    const float d = std::sqrt(d2);
                    if (d > 0.001f) {
                        hero.pos = navigate(hero,lockTgt->pos,hero.moveSpeed * dt);
                        if (hero.route.unreachable) lockedTargetMonsterId_=0;
                        hero.state = CharState::Walk;
                    }
                } else if (hero.atkCooldown <= 0.0f) {
                    triggerAttack();
                }
            } else {
                lockedTargetMonsterId_ = 0;
            }
        } else {
            lockedTargetMonsterId_ = 0;
        }
    } else if (!moveLocked && autoBattleEnabled_ && !(phoneUi_ && (input.attack || input.interact))) {
        // Auto-battle must not provoke neutral monsters.
        Entity* autoTgt = nullptr;
        float bestScore = 1e9f;
        for (auto& m : monsters_) {
            if (!m.alive || !hero.isHostileTo(m) || isUnprovokedPassive(m)) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 > 160.0f * 160.0f || (hero.route.unreachable && animTime_<hero.route.retry &&
                std::hypot(hero.route.goal.x-m.pos.x,hero.route.goal.y-m.pos.y)<8)) continue;
            const bool los = map_.collision().hasLineOfSight(hero.pos, m.pos);
            const float score = d2 + (los ? 0.0f : 100000.0f);
            if (score < bestScore) { bestScore = score; autoTgt = &m; }
        }
        if (autoTgt) {
            const uint8_t heroAtkAct = db_.basicAttackActId(hero.classId, inventory_.equipped[activePartyIdx_][6]);
            const ActSkillData heroAtkMeta = db_.actSkillMeta(heroAtkAct, 1);
            const bool isRanged = heroAtkMeta.isProjectile || hero.classId == 3 || hero.classId == 4 || hero.classId == 5;
            const float desiredRange = isRanged ? 94.f : (phoneUi_ ? 48.f : 38.f);
            const bool hasLos = clearAttackLine(hero,autoTgt->pos,isRanged);
            float dx = autoTgt->pos.x - hero.pos.x;
            float dy = autoTgt->pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
            else hero.facing = (dy < 0.0f) ? 2 : 0;
            if (d2 > desiredRange * desiredRange || !hasLos) {
                    float d = std::sqrt(d2);
                    if (d > 0.001f) {
                        hero.pos = navigate(hero,autoTgt->pos,hero.moveSpeed*dt);
                    }
                    hero.state = CharState::Walk;
                } else if (hero.atkCooldown <= 0.0f) {
                bool castOk = false;
                if (hero.mp * 100 >= hero.stats.maxMp * 35) {
                    for (int s = 0; s < 3; ++s) {
                        const auto& sc = inventory_.shortcuts[shortcutPage_ + s];
                        if (sc.kind == 1 && sc.cooldownSec <= 0.0f && hero.skillLevel(sc.id) > 0) {
                            castOk = castShortcutSlot(s,true);
                            break;
                        }
                    }
                }
                if (!castOk) triggerAttack();
            }
        } else if (hero.state == CharState::Walk) {
            hero.state = CharState::Idle;
        }
    } else if (!moveLocked && hero.state == CharState::Walk) {
        hero.state = CharState::Idle;
    }

    // Party ally follow & assist AI
    for (int i = 0; i < 3; ++i) {
        if (i == activePartyIdx_ || !partyPresent_[i]) continue;
        if (!party_[i].alive || party_[i].hp <= 0) continue;
        Entity& ally = party_[i];
        ally.prevPos = ally.pos;
        if (ally.atkCooldown > 0.0f) ally.atkCooldown = std::max(0.0f, ally.atkCooldown - dt);
        if (ally.invulnTimer > 0.0f) ally.invulnTimer = std::max(0.0f, ally.invulnTimer - dt);
        if (ally.hitstunTimer > 0.0f) ally.hitstunTimer = std::max(0.0f, ally.hitstunTimer - dt);

        if (ally.state == CharState::SkillChannel || ally.state == CharState::SkillCast) continue;

        if (tryPartyPrayer(i)) continue;
        bool assisted = false;
        // Assist hero against nearest alive monster (respecting aiMode, LOS & ranged projectiles)
        if (ally.aiMode != PartyAiMode::Hold) {
            const uint8_t allyAct = db_.basicAttackActId(ally.classId, inventory_.equipped[i][6]);
            const ActSkillData allyMeta = db_.actSkillMeta(allyAct, 1);
            const bool isRanged = allyMeta.isProjectile || ally.classId == 3 || ally.classId == 4 || ally.classId == 5;
            Entity* target = nullptr;
            const float detectRadius = (ally.aiMode == PartyAiMode::Aggressive) ? 176.0f : 128.0f;
            const float maxDistSq = detectRadius * detectRadius;
            float bestScore = 1e9f;
            for (auto& m : monsters_) {
                if (!m.alive || !hero.isHostileTo(m) || isUnprovokedPassive(m)) continue;
                if (ally.failedTarget==m.id && animTime_<ally.retryTargetAt) continue;
                if (phoneUi_ && !autoBattleEnabled_ && ally.aiMode!=PartyAiMode::Aggressive &&
                    !m.aggroed && !m.eventCombatant && m.id!=lockedTargetMonsterId_) continue;
                float mdx = m.pos.x - hero.pos.x;
                float mdy = m.pos.y - hero.pos.y;
                float dSq = mdx * mdx + mdy * mdy;
                if (dSq >= maxDistSq) continue;
                const bool los = map_.collision().hasLineOfSight(ally.pos, m.pos);
                const float score = dSq + (los ? 0.0f : 100000.0f);
                if (score < bestScore) { bestScore = score; target = &m; }
            }
            if (target) {
                const float desiredDist = isRanged ? 92.0f : 36.0f;
                float dx = target->pos.x - ally.pos.x;
                float dy = target->pos.y - ally.pos.y;
                float dSq = dx * dx + dy * dy;
                const bool hasLos = clearAttackLine(ally,target->pos,isRanged);
                if (dSq > desiredDist * desiredDist || !hasLos) {
                    Vec2 next = navigate(ally,target->pos,80.f*dt);
                    if (ally.route.unreachable) {
                        ally.failedTarget=target->id;
                        ally.retryTargetAt=ally.route.retry;
                        ally.route={};
                    }
                    if (!isBlockedBySolidNpc(ally.pos, next, &ally)) ally.pos = next;
                    if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                    else ally.facing = (dy < 0.0f) ? 2 : 0;
                } else if (ally.atkCooldown <= 0.0f) {
                    if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                    else ally.facing = (dy < 0.0f) ? 2 : 0;
                    ally.atkCooldown = basicDelay(ally,.95f);
                    ally.attackAnimTimer = 0.25f;
                    ally.state = CharState::Attack;
                    ally.activeSkillActId = allyAct;
                    ally.stateTimer = 0.25f;
                    ally.animTimer = 0.0f;
                    if (isRanged) {
                        const int16_t projEff = (allyMeta.castEffectId3 >= 0) ? allyMeta.castEffectId3
                                              : ((ally.classId == 4 || ally.classId == 5) ? 40 : 47);
                        spawnProjectile(ally.pos, target->id, i, allyAct, 1, false, projEff);
                    } else {
                        dealDamageToMonster(ally, *target, nullptr, 1);
                    }
                }
                assisted = ally.failedTarget!=target->id || animTime_>=ally.retryTargetAt;
            }
        }
        if (!assisted) {
            float dx = hero.pos.x - ally.pos.x;
            float dy = hero.pos.y - ally.pos.y;
            float dSq = dx * dx + dy * dy;
            const float threshold=phoneUi_ && ally.following ? 26.f : 34.f;
            ally.following=dSq>threshold*threshold;
            if (ally.following) {
                const float d = std::sqrt(dSq);
                const float followSpd = std::max(84.0f, heroActualSpd * (d > 64.0f ? 1.18f : 1.05f));
                const float movedSq = (ally.pos.x - ally.lastProgressPos.x) * (ally.pos.x - ally.lastProgressPos.x) +
                                      (ally.pos.y - ally.lastProgressPos.y) * (ally.pos.y - ally.lastProgressPos.y);
                if (movedSq < 4.0f) ally.stuckTimer += dt;
                else { ally.stuckTimer = 0.0f; ally.lastProgressPos = ally.pos; }

                // Phase 13B #7: Hard catch-up leash warp if far behind or stuck on obstacle
                if (d > 176.0f || (!phoneUi_ && ally.stuckTimer > 1.2f && d > 96.0f)) {
                    Vec2 behind = {hero.pos.x - (dx / d) * 24.0f, hero.pos.y - (dy / d) * 24.0f};
                    ally.pos = map_.collision().findNearestWalkable(behind);
                    ally.prevPos = ally.pos;
                    ally.route={};
                    ally.lastProgressPos = ally.pos;
                    ally.stuckTimer = 0.0f;
                } else {
                    const float travel=phoneUi_?std::min(followSpd*dt,std::max(0.f,d-26.f)):followSpd*dt;
                    Vec2 next=(!phoneUi_ && ally.stuckTimer>.5f)
                        ? map_.collision().moveWithSlide(ally.pos,{-dy/d*travel,dx/d*travel})
                        : navigate(ally,hero.pos,travel);
                    if (!isBlockedBySolidNpc(ally.pos, next, &ally)) ally.pos = next;
                }
                if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                else ally.facing = (dy < 0.0f) ? 2 : 0;
            } else {
                ally.stuckTimer = 0.0f;
                ally.lastProgressPos = ally.pos;
            }
        }
    }
    if (hero.invulnTimer > 0.0f) hero.invulnTimer = std::max(0.0f, hero.invulnTimer - dt);
    if (hero.hitstunTimer > 0.0f) hero.hitstunTimer = std::max(0.0f, hero.hitstunTimer - dt);

    const bool canAttackHere = !manualMove && hero.pos.x == hero.prevPos.x && hero.pos.y == hero.prevPos.y;
    bool interacted=false;
    if ((phoneUi_ && input.interact) || (!phoneUi_ && attackJust)) {
        interacted=interactNearestNpc();
        if (mode_!=AppMode::Gameplay) return;
        if (!interacted && phoneUi_) {
            eventTipToast_="Move closer to interact";
            eventTipTimer_=1.1f;
        }
    }
    if (!interacted && input.attack && canAttackHere && hero.atkCooldown<=0.f) triggerAttack(true);
    if (pageJust) toggleShortcutPage();
    for (int i = 0; i < 6; ++i) {
        if (input.castSlot[i]) castShortcutSlot(i);
    }

    // Monster chase, attack, stun, knockback & leash AI
    bool anyEventAlive = false;
    for (size_t mi = 0; mi < monsters_.size(); ++mi) {
        const size_t monCnt = monsters_.size();
        const uint32_t mId = monsters_[mi].id;
        Entity& m = monsters_[mi];
        if (!m.alive) {
            // Phase 13B #9: Area monster auto-respawn
            if (m.canAutoRespawn && !m.eventCombatant && !eventCombatActive_ && m.respawnTimerSec > 0.0f) {
                m.respawnTimerSec -= dt;
                if (m.respawnTimerSec <= 0.0f) {
                    const float hdx = hero.pos.x - m.spawnPos.x;
                    const float hdy = hero.pos.y - m.spawnPos.y;
                    if (hdx * hdx + hdy * hdy > 64.0f * 64.0f) {
                        m.alive = true;
                        m.pos = m.prevPos = m.spawnPos;
                        m.hp = m.stats.maxHp;
                        m.mp = m.stats.maxMp;
                        m.state = CharState::Idle;
                        m.clearHate();
                        m.returningHome = false;
                        m.aggroed = false;
                        m.targetId = 0;
                        m.defeatedAt = -1.0f;
                        m.respawnTimerSec = -1.0f;
                    } else {
                        m.respawnTimerSec = 2.0f;
                    }
                }
            }
            continue;
        }
        anyEventAlive |= m.eventCombatant;
        m.prevPos = m.pos;
        if (m.atkCooldown > 0.0f) m.atkCooldown = std::max(0.0f, m.atkCooldown - dt);
        if (m.attackAnimTimer > 0.0f) m.attackAnimTimer = std::max(0.0f, m.attackAnimTimer - dt);
        if (m.actorActionTimer > 0.0f) m.actorActionTimer = std::max(0.0f, m.actorActionTimer - dt);
        if (m.hitstunTimer > 0.0f) m.hitstunTimer = std::max(0.0f, m.hitstunTimer - dt);
        if (m.stunTimer > 0.0f) m.stunTimer = std::max(0.0f, m.stunTimer - dt);
        tickEntityStatesAndDots(m, dt, true);
        if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt || monsters_[mi].id != mId) return;
        if (!m.alive) continue;
        if (std::abs(m.knockbackVel.x) > 1.0f || std::abs(m.knockbackVel.y) > 1.0f) {
            m.pos = map_.collision().moveWithSlide(m.pos, {m.knockbackVel.x * dt, m.knockbackVel.y * dt});
            m.knockbackVel.x *= std::max(0.0f, 1.0f - dt * 10.0f);
            m.knockbackVel.y *= std::max(0.0f, 1.0f - dt * 10.0f);
        }
        // Keep all spawn records, but avoid distant idle target searches.
        if (!eventCombatActive_ && !m.aggroed && !m.returningHome && !m.targetId &&
            (std::abs(m.pos.x - hero.pos.x) > 480.0f || std::abs(m.pos.y - hero.pos.y) > 480.0f)) {
            m.isMoving = false;
            continue;
        }
        if (!m.isImmobilized() && m.hitstunTimer <= 0.0f) {
            // 1:1 HATESYSTEM_GetMaxHateSlot @0x8b374: highest hate, skip stealthed/diverted, include summon
            float distSq = 1e9f;
            Entity* target = selectMonsterTarget(m, distSq);
            float sdx = m.spawnPos.x - m.pos.x;
            float sdy = m.spawnPos.y - m.pos.y;
            float spawnDistSq = sdx * sdx + sdy * sdy;
            if (!eventCombatActive_ && (m.returningHome || spawnDistSq > 260.0f * 260.0f)) {
                m.returningHome = true;
                m.aggroed = false;
                m.clearHate();
                m.targetId = 0;
                if (spawnDistSq <= 12.0f * 12.0f) {
                    m.returningHome = false;
                } else if ((m.monFlags & 0x02u) == 0u) {
                    m.pos=navigate(m,m.spawnPos,m.moveSpeedPx*1.25f*dt);
                    if (std::abs(sdx) > std::abs(sdy)) m.facing = (sdx < 0.0f) ? 1 : 3;
                    else m.facing = (sdy < 0.0f) ? 2 : 0;
                }
            } else {
                const int effHalfTiles = std::clamp(m.baseSightHalfTiles + (m.level - party_[activePartyIdx_].level),
                                                    4, m.baseSightHalfTiles + 8);
                const float manhattanPx = target ? (std::abs(target->pos.x - m.pos.x) + std::abs(target->pos.y - m.pos.y)) : 1e9f;
                const float maxSightPx = static_cast<float>(effHalfTiles) * 8.0f;
                const bool scripted=!phoneUi_ || m.isBoss || m.eventCombatant;
                const bool canAggro = m.aggroed || (manhattanPx<=maxSightPx && target &&
                    (scripted || clearAttackLine(m,target->pos,true)));
                bool handledByBoss = false;
                if (target && canAggro && distSq < 260.0f * 260.0f && m.isBoss && BossAi::isNamedBoss(m.refId)) {
                    m.aggroed = true;
                    m.targetId = target->id;
                    BossContext bctx;
                    bctx.db = &db_;
                    bctx.target = target;
                    bctx.distToTargetPx = std::sqrt(distSq);
                    bctx.rngSeed = &rngSeed_;
                    bctx.onCastSkill = [this](Entity& b, Entity& tgt, uint16_t actId, float dmgMult,
                                              bool isAoe, float aoeRadiusPx, bool stun) {
                        executeBossSkill(b, tgt, actId, dmgMult, isAoe, aoeRadiusPx, stun);
                    };
                    bctx.onSpawnEffect = [this](Entity&, uint16_t effectId, Vec2 pos) {
                        spawnEffectById(pos, static_cast<int16_t>(effectId), false);
                    };
                    bctx.onSelfHeal = [this](Entity& b, int heal) {
                        b.hp = std::min(b.stats.maxHp, b.hp + heal);
                        spawnFloatNum({b.pos.x, b.pos.y - 24.0f}, heal, false, true, 0.9f, false);
                    };
                    handledByBoss = BossAi::tick(m, dt, bctx);
                    if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt || monsters_[mi].id != mId) return;
                    if (!m.alive) continue;
                }
                if (handledByBoss) {
                    // Boss skill/phase handled this tick.
                } else if (target && distSq <= 28.0f * 28.0f &&
                           (scripted || clearAttackLine(m,target->pos,false))) {
                    m.aggroed = true;
                    m.targetId = target->id;
                    float dx = target->pos.x - m.pos.x;
                    float dy = target->pos.y - m.pos.y;
                    if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                    else m.facing = (dy < 0.0f) ? 2 : 0;
                    if (m.atkCooldown <= 0.0f) {
                        resetOutOfCombatTimer();
                        m.atkCooldown = m.atkDelaySec;
                        float monAnimDur = 0.45f;
                        {
                            auto mIt = monsterInfoCache_.find(m.refId);
                            if (mIt == monsterInfoCache_.end()) {
                                mIt = monsterInfoCache_.emplace(m.refId, db_.monsterStats(m.refId)).first;
                            }
                            const MonsterDataInfo& msi = mIt->second;
                            AnimTypeInfo mai = db_.resolveAnimDefForChar(msi.animTypeId, 2, 0, 0, 0, msi.displayType, msi.displayInfo, 0);
                            static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
                            const RawSpritePack* mapPack = mai.valid ? sprites_.packById(mai.packId) : nullptr;
                            uint32_t mFc = (mai.valid && mapPack) ? mapPack->animationFrameCount(
                                static_cast<uint16_t>(mai.animBaseChunk + kDirFrame[m.facing & 3]), true) : 4u;
                            if (mFc == 0u) mFc = 4u;
                            monAnimDur = std::clamp(static_cast<float>(mFc) / 10.0f, 0.30f, std::max(0.30f, m.atkDelaySec * 0.90f));
                        }
                        m.attackAnimTimer = monAnimDur;
                        m.animTimer = 0.0f;
                        if (target->invulnTimer <= 0.0f) {
                            const int baseRoll = rollAttackBaseDamage(m, false, rngSeed_);
                            const CombatResolveResult res = resolvePhysicalAttack(m, *target, baseRoll, 2, db_, rngSeed_);
                            playCombatHitSound(m, -1, 2, res.outcome);
                            if (res.outcome == CombatOutcome::Miss || res.outcome == CombatOutcome::Evade || res.outcome == CombatOutcome::PerfectEvade) {
                                spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, true, res.outcome);
                                applyCombatSideEffects(m, *target, res, false);
                            } else if (res.outcome == CombatOutcome::WeaponBlock) {
                                spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, false, CombatOutcome::WeaponBlock);
                                applyCombatSideEffects(m, *target, res, false);
                                if (res.counterDamage > 0 && m.alive) {
                                    const int prevHp = m.hp;
                                    m.hp = std::max(0, m.hp - res.counterDamage);
                                    spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, res.counterDamage, false, false, 0.75f, false);
                                    if (checkMonsterLowHpTrigger(m, prevHp)) {
                                        if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt) return;
                                        continue;
                                    }
                                    if (m.hp == 0) {
                                        handleMonsterKilled(*target, m);
                                        if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt) return;
                                        continue;
                                    }
                                }
                            } else {
                                target->invulnTimer = 0.25f;
                                applyCombatSideEffects(m, *target, res, false);
                                if (res.reflectDamage > 0 && m.alive) {
                                    const int prevHp = m.hp;
                                    m.hp = std::max(0, m.hp - res.reflectDamage);
                                    spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, res.reflectDamage, false, false, 0.75f, false);
                                    if (checkMonsterLowHpTrigger(m, prevHp)) {
                                        if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt) return;
                                        continue;
                                    }
                                    if (m.hp == 0) {
                                        handleMonsterKilled(*target, m);
                                        if (mode_ != AppMode::Gameplay || monsters_.size() != monCnt) return;
                                        continue;
                                    }
                                }
                                if (applyDamageToPartyMember(m, *target, res.damage, res.outcome)) {
                                    return;
                                }
                            }
                        }
                    }
                } else if (target && canAggro && distSq < 260.0f * 260.0f) {
                    m.aggroed = true;
                    m.targetId = target->id;
                    if ((m.monFlags & 0x02u) == 0u) {
                        float dx = target->pos.x - m.pos.x;
                        float dy = target->pos.y - m.pos.y;
                        const float mSpd = m.moveSpeedPx * computeMoveSpeedPct(m, db_);
                        m.pos=navigate(m,target->pos,mSpd*dt);
                        if (m.route.unreachable && !scripted) m.returningHome=true;
                        if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                        else m.facing = (dy < 0.0f) ? 2 : 0;
                    }
                } else if ((m.monFlags & 0x02u) == 0u) {
                    // Idle gentle wander near spawnPos
                    m.wanderTimer -= dt;
                    if (m.wanderTimer <= 0.0f) {
                        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                        m.wanderTimer = 1.6f + static_cast<float>(rngSeed_ % 180u) * 0.01f;
                        if ((rngSeed_ & 3u) == 0u) {
                            m.wanderDir = {0.0f, 0.0f};
                        } else {
                            int d = static_cast<int>((rngSeed_ >> 4) & 3u);
                            m.wanderDir = (d == 0) ? Vec2{0, 1} : (d == 1 ? Vec2{-1, 0} : (d == 2 ? Vec2{0, -1} : Vec2{1, 0}));
                        }
                    }
                    if (std::abs(m.wanderDir.x) > 0.1f || std::abs(m.wanderDir.y) > 0.1f) {
                        m.pos = map_.collision().moveWithSlide(m.pos, {m.wanderDir.x * 18.0f * dt, m.wanderDir.y * 18.0f * dt});
                        if (std::abs(m.wanderDir.x) > std::abs(m.wanderDir.y)) m.facing = (m.wanderDir.x < 0.0f) ? 1 : 3;
                        else m.facing = (m.wanderDir.y < 0.0f) ? 2 : 0;
                    }
                }
            }
        }
        float mdx = m.pos.x - m.prevPos.x;
        float mdy = m.pos.y - m.prevPos.y;
        bool mmoved = (mdx * mdx + mdy * mdy) > (0.08f * 0.08f);
        if (mmoved) {
            if (!m.isMoving) { m.isMoving = true; if (m.attackAnimTimer <= 0.0f) m.animTimer = 0.0f; }
            m.moveGraceTimer = 0.06f;
        } else if (m.moveGraceTimer > 0.0f) {
            m.moveGraceTimer -= dt;
            if (m.moveGraceTimer <= 0.0f && m.isMoving) {
                m.isMoving = false;
                if (m.attackAnimTimer <= 0.0f) m.animTimer = 0.0f;
            }
        } else if (m.isMoving) {
            m.isMoving = false;
            if (m.attackAnimTimer <= 0.0f) m.animTimer = 0.0f;
        }
        m.animTimer += dt;
    }

    // Update per-entity animation timers for party members & NPCs (anti-flicker stop/wall)
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        Entity& pe = party_[i];
        if (!pe.alive || pe.hp<=0) continue;
        if (pe.attackAnimTimer > 0.0f) pe.attackAnimTimer = std::max(0.0f, pe.attackAnimTimer - dt);
        if (pe.actorActionTimer > 0.0f) pe.actorActionTimer = std::max(0.0f, pe.actorActionTimer - dt);
        float pdx = pe.pos.x - pe.prevPos.x;
        float pdy = pe.pos.y - pe.prevPos.y;
        // A slow step at 120 Hz can travel less than the old per-frame threshold.
        const float minMotion = phoneUi_ ? .08f * std::min(1.f,dt*60.f) : .08f;
        bool pmoved = (pdx * pdx + pdy * pdy) > minMotion * minMotion;
        const bool inAction = (pe.state == CharState::Attack || pe.state == CharState::SkillCast ||
                               pe.state == CharState::SkillChannel || pe.attackAnimTimer > 0.0f);
        if (i == activePartyIdx_) {
            // Auto-battle and target pursuit also walk without a joystick.
            const bool chasing = pe.state == CharState::Walk && pmoved;
            if (!manualMove && !chasing) {
                if (pe.isMoving) { pe.isMoving = false; if (!inAction) pe.animTimer = 0.0f; }
                pe.stopGraceTimer = 0.0f;
            } else if (pmoved) {
                if (!pe.isMoving) { pe.isMoving = true; if (!inAction) pe.animTimer = 0.0f; }
                pe.stopGraceTimer = 0.05f;
            } else if (pe.stopGraceTimer > 0.0f) {
                pe.stopGraceTimer -= dt;
                if (pe.stopGraceTimer <= 0.0f && pe.isMoving) {
                    pe.isMoving = false;
                    if (!inAction) pe.animTimer = 0.0f;
                }
            } else if (pe.isMoving) {
                pe.isMoving = false;
                if (!inAction) pe.animTimer = 0.0f;
            }
        } else {
            if (phoneUi_) pe.stopGraceTimer=pmoved?.08f:std::max(0.f,pe.stopGraceTimer-dt);
            const bool walking=pmoved || (phoneUi_ && pe.stopGraceTimer>0);
            if (walking != pe.isMoving) { pe.isMoving = walking; if (!inAction) pe.animTimer = 0.0f; }
        }
        advanceActionEffects(i, dt, false);
        pe.animTimer += dt * ((i == activePartyIdx_ && !inAction && pmoved) ? stride : 1.0f);
    }
    for (auto& n : npcs_) {
        if (n.actorActionTimer > 0.0f) n.actorActionTimer = std::max(0.0f, n.actorActionTimer - dt);
        n.animTimer += dt;
    }

    int heroTx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
    int heroTy = static_cast<int>(std::floor(hero.pos.y / 16.0f));
    // Ambient spawns (including the ones beyond slot 16) are not a
    // condition for completing a scripted battle. A new event may start below.
    bool allEventDead = eventCombatActive_ && !anyEventAlive;
    if (allEventDead) eventCombatActive_ = false;
    auto cb = makeEventCallbacks();
    EventTriggerContext ctx{map_.mapId(), heroTx, heroTy, false, allEventDead, -1};
    if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
        if (events_.active) mode_ = AppMode::Cutscene;
        return;
    }

    MapPortal portal{};
    if (map_.enteredPortal(hero.pos, hero.facing, portal) && portalCooldownSec_ <= 0.0f) {
        if (portal.destMapId != map_.mapId()) {
            // 1:1 with GAMEPLAY_CheckMapLinkTile @0x6358c: guard/barrier NPC standing on portal tile blocks warp
            if (!portalBlocked(portal)) {
                // Check story-gate blocker events at hero tile AND portal source tile before warp
                EventTriggerContext gateCtx{map_.mapId(), heroTx, heroTy, false, allEventDead, -1};
                gateCtx.checkingPortal = true;
                if (events_.checkAndTriggerEvents(db_, gateCtx, cb)) {
                    hero.pos = hero.prevPos;
                    if (events_.active) mode_ = AppMode::Cutscene;
                    return;
                }
                if (static_cast<int>(portal.x) != heroTx || static_cast<int>(portal.y) != heroTy) {
                    EventTriggerContext portalCtx{map_.mapId(), static_cast<int>(portal.x), static_cast<int>(portal.y), false, allEventDead, -1};
                    portalCtx.checkingPortal = true;
                    if (events_.checkAndTriggerEvents(db_, portalCtx, cb)) {
                        hero.pos = hero.prevPos;
                        if (events_.active) mode_ = AppMode::Cutscene;
                        return;
                    }
                }
                // Apply the same check as fast travel, except for walking back
                // along the exits recorded in m12..m18 and m182. This
                // lets old saves escape even if they crossed the barrier early.
                const int from = map_.mapId();
                const int to = portal.destMapId;
                if (!canWalkToMap(from,to)) {
                    hero.pos = hero.prevPos;
                    eventTipToast_ = "Continue the main quest to open this route.";
                    eventTipTimer_ = 2.0f;
                    noticeElapsed_ = 0.0f;
                    portalCooldownSec_ = 1.0f;
                    return;
                }
                if (map_.loadMap(resDir_, portal.destMapId, db_, audio_)) {
                    if (portal.destMapId < 256) {
                        worldMapVisited_[static_cast<size_t>(portal.destMapId)] = 1;
                    }
                    portalCooldownSec_ = 1.5f;
                    groundLoot_.clearMapDrops();
                    npcs_.clear();
                    monsters_.clear();
                    clearCombatPools();
                    eventCombatActive_ = false;
                    quests_.onEnterMap(portal.destMapId, db_);
                    Vec2 destPx{portal.destX * 16.0f + 8.0f, portal.destY * 16.0f + 8.0f};
                    if (!map_.collision().isWalkable(destPx.x, destPx.y)) {
                        destPx = map_.collision().findNearestWalkable(destPx);
                    }
                    map_.markPortalArrival(destPx);
                    const int destFace = static_cast<int>(portal.flagsOrDir & 0x03u);
                    for (int i = 0; i < 3; ++i) {
                        if (!partyPresent_[i]) continue;
                        party_[i].pos = destPx;
                        party_[i].prevPos = destPx;
                        party_[i].facing = destFace;
                        party_[i].state = CharState::Idle;
                        party_[i].activeSkillActId = 0;
                        party_[i].stateTimer = 0.0f;
                        party_[i].hitstunTimer = 0.0f;
                    }
                    map_.snapCamera(hero.pos, vp_);
                    populateMapEntities(map_.mapId());
                    int ntx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
                    int nty = static_cast<int>(std::floor(hero.pos.y / 16.0f));
                    EventTriggerContext loadCtx{map_.mapId(), ntx, nty, false, false, -1};
                    loadCtx.triggerReason = 5;
                    EventTriggerContext pctx{map_.mapId(), ntx, nty, false, false, -1};
                    if (events_.checkAndTriggerEvents(db_, loadCtx, cb) ||
                        events_.checkAndTriggerEvents(db_, pctx, cb)) {
                        mode_ = AppMode::Cutscene;
                    } else spaceArrivingParty();
                }
            }
        }
    }

    for (auto& ef : effectPool_) {
        if (!ef.active) continue;
        ef.age += dt;
        if (ef.age >= ef.duration) ef.active = false;
    }
    if (!cameraOverrideActive_) {
        map_.updateCamera(hero.pos, vp_, dt);
    }
}

void GameApp::onRenderContextLost(IRender2D* r) {
    map_.clearGpuCache(r);
    classSelectMap_.clearGpuCache(r);
    if (r) {
        for (auto& kv : spriteTexCache_) {
            if (kv.second.tex) r->destroyTexture(kv.second.tex);
        }
        for (auto& kv : sheetTexCache_) {
            if (kv.second) r->destroyTexture(kv.second);
        }
        for (auto& ds : imgFontDigitCache_) {
            if (ds.tex) r->destroyTexture(ds.tex);
        }
    }
    spriteTexCache_.clear();
    imgFontDigitCache_.fill({});
    sheetTexCache_.clear();
}

TextureHandle GameApp::getSheetTex(IRender2D& r, const RgbaImage& img) const {
    if (!img.valid()) return 0;
    auto it = sheetTexCache_.find(&img);
    if (it != sheetTexCache_.end()) return it->second;
    TextureHandle tex = r.createTexture(img.width, img.height, img.rgba.data(), false);
    sheetTexCache_[&img] = tex;
    return tex;
}

GameApp::CachedSprite GameApp::getEntitySprite(IRender2D& r, uint8_t packKind, uint16_t spriteId, uint32_t stepIdx,
                                               const CostumeSelection* costume,
                                               int16_t externalPalId,
                                               bool entityFlipH,
                                               bool isGlobalChunkIdx) const {
    // Resolve pack & reduce stepIdx modulo real frameCount BEFORE hashing cache key!
    // Prevents 256-frame walk cache thrashing & >512 eviction stalls.
    const RawSpritePack* pack = nullptr;
    int cw = 56, ch = 64, fx = 28, fy = 54;
    if (packKind == 0) {
        pack = &sprites_.characters();
    } else if (packKind >= 2 && packKind <= 5) {
        pack = &sprites_.monsterPack(packKind - 2);
        cw = 128; ch = 128; fx = 64; fy = 108;
    } else if (packKind == 6) {
        pack = &sprites_.monsterPack(4);
        cw = 256; ch = 224; fx = 128; fy = 180;
    } else if (packKind == 7) {
        pack = &sprites_.npcs();
        // Sacred Tree (NPC 51) extends 73 px above its origin and 30 to the right.
        if (isGlobalChunkIdx && spriteId == 344) {
            cw = 64; ch = 88; fx = 32; fy = 76;
        }
    }
    uint32_t normStep = stepIdx & 0xffu;
    if (pack) {
        const uint32_t fc = pack->animationFrameCount(spriteId, isGlobalChunkIdx);
        normStep = (fc > 0u) ? (stepIdx % fc) : 0u;
    } else if (packKind == 1 || (packKind >= 10 && packKind <= 19)) {
        const uint32_t fc = sprites_.effectFrameCount(spriteId, packKind == 1 ? 1u : static_cast<uint8_t>(packKind - 10));
        normStep = (fc > 0u) ? (stepIdx % fc) : 0u;
    }

    uint64_t key = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) { key ^= v; key *= 1099511628211ULL; };
    mix(packKind);
    mix(spriteId);
    mix(normStep);
    mix(static_cast<uint16_t>(externalPalId));
    mix(entityFlipH ? 1u : 0u);
    mix(isGlobalChunkIdx ? 1u : 0u);
    if (costume) {
        for (int i = 0; i < 20; ++i) {
            mix(static_cast<uint16_t>(costume->slotVariant[i]));
            mix(static_cast<uint16_t>(costume->slotPalette[i]));
        }
    }
    auto it = spriteTexCache_.find(key);
    if (it != spriteTexCache_.end()) {
        it->second.lastUsedFrame = frameCounter_;
        return it->second;
    }

    RgbaImage img;
    bool ok = false;
    std::vector<uint16_t> pal;
    if (packKind == 1) {
        ok = sprites_.decodeEffectChunk(spriteId, normStep, img, 1, entityFlipH);
    } else if (packKind >= 10 && packKind <= 19) {
        ok = sprites_.decodeEffectChunk(spriteId, normStep, img, static_cast<uint8_t>(packKind - 10), entityFlipH);
    }

    if (pack) {
        if (externalPalId >= 0) {
            pack->decodePaletteById(externalPalId, pal);
        } else if (packKind >= 2 && packKind <= 6 && pack->counts[5] > 0) {
            pack->decodePackPalette(0, pal);
        }
        ok = pack->decodeAnimationFrame(spriteId, normStep, img, pal.empty() ? nullptr : &pal,
                                        cw, ch, fx, fy, costume, entityFlipH, isGlobalChunkIdx, false,
                                        externalPalId >= 0);
    }

    CachedSprite cs{};
    if (ok && img.valid()) {
        cs.tex = r.createTexture(img.width, img.height, img.rgba.data(), false);
        cs.w = img.width;
        cs.h = img.height;
        cs.ax = img.anchorX;
        cs.ay = img.anchorY;
        cs.additive = img.isAdditive;
        // Monster animation canvases include up to 180 px above the feet.
        if (pack && packKind <= 7) {
            for (size_t a = 3; a < img.rgba.size(); a += 4) {
                if (img.rgba[a] < 32) continue;
                cs.visibleTop = static_cast<int>((a / 4) / img.width);
                break;
            }
        }
    }
    cs.lastUsedFrame = frameCounter_;
    spriteTexCache_[key] = cs;
    return cs;
}

GameApp::CachedSprite GameApp::getAnimSprite(IRender2D& r, uint16_t animTypeId, uint8_t actionKind,
                                             int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                                             int8_t displayType, uint16_t displayInfo,
                                             int facing, uint32_t stepIdx, int16_t paletteId,
                                             const CostumeSelection* costume) const {
    static const uint8_t kDirFrame[4] = {0, 1, 2, 1}; // 1:1 UTIL_GetDirectionFrame @0x0b1e6c
    AnimTypeInfo ai = db_.resolveAnimDefForChar(animTypeId, actionKind, classId, weaponItemId, offhandItemId,
                                                displayType, displayInfo, 0);
    if (!ai.valid) return {};
    const uint32_t dirOff = kDirFrame[facing & 3];
    const uint16_t animChunk = static_cast<uint16_t>(ai.animBaseChunk + dirOff);
    const bool flipH = (facing == 1); // 1:1 CHAR_DrawEx @0x077cf8
    return getEntitySprite(r, ai.packId, animChunk, stepIdx, costume, paletteId, flipH, true);
}

void GameApp::resolvePartyAnimParams(int partyIdx, uint8_t reqActKind,
                                       AnimTypeInfo& outAi, uint8_t& outEffectiveActKind) const {
    outAi = {};
    outEffectiveActKind = reqActKind;
    if (partyIdx < 0 || partyIdx >= 3) return;
    const Entity& p = party_[partyIdx];
    uint16_t animTypeId = 0;
    int cls = p.classId;
    uint16_t wId = inventory_.equipped[partyIdx][6];
    uint16_t oId = inventory_.equipped[partyIdx][7];
    int8_t dispType = 4;
    uint16_t dispInfo = 0;

    if (partyIdx == 0 && prologueBlockActive_ && p.refId == 283) {
        const NpcDataInfo& ni = cachedNpcInfo(283);
        const NpcAbilityData& ab = cachedNpcAbility(283);
        animTypeId = ni.animTypeId;
        cls = ab.classId;
        if (!wId) wId = ab.weaponId;
        if (!oId) oId = ab.offhandId;
        dispType = 4;
        dispInfo = ni.displayInfo;
    } else if (partyIdx > 0) {
        const NpcDataInfo& ni = cachedNpcInfo(p.refId);
        const NpcAbilityData& ab = cachedNpcAbility(p.refId);
        animTypeId = ni.animTypeId;
        if (!wId) wId = ab.weaponId;
        if (!oId) oId = ab.offhandId;
        dispType = ni.displayType;
        dispInfo = ni.displayInfo;
    }

    outAi = db_.resolveAnimDefForChar(animTypeId, reqActKind, cls, wId, oId, dispType, dispInfo, 0);
    if (!outAi.valid && reqActKind > 2) {
        uint8_t fallbackAtk = db_.basicAttackActId(cls, wId);
        if (fallbackAtk != reqActKind) {
            outAi = db_.resolveAnimDefForChar(animTypeId, fallbackAtk, cls, wId, oId, dispType, dispInfo, 0);
            if (outAi.valid) outEffectiveActKind = fallbackAtk;
        }
    }
    if (!outAi.valid && reqActKind != 2) {
        outAi = db_.resolveAnimDefForChar(animTypeId, 2, cls, wId, oId, dispType, dispInfo, 0);
        if (outAi.valid) outEffectiveActKind = 2;
    }
    if (!outAi.valid && reqActKind != 0) {
        outAi = db_.resolveAnimDefForChar(animTypeId, 0, cls, wId, oId, dispType, dispInfo, 0);
        if (outAi.valid) outEffectiveActKind = 0;
    }
}

void GameApp::snapCutsceneActorsToTargets() {
    auto snapEnt = [](Entity& e) {
        if (!e.hasCutsceneMove) return;
        e.prevPos = e.cutsceneTarget;
        e.pos = e.cutsceneTarget;
        e.hasCutsceneMove = false;
        e.isMoving = false;
    };
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i]) snapEnt(party_[i]);
    }
    for (auto& n : npcs_) snapEnt(n);
    for (auto& m : monsters_) snapEnt(m);
    cutsceneWaitTimer_ = 0.0f;
}

GameApp::CachedSprite GameApp::getPartySprite(IRender2D& r, int partyIdx, uint8_t actKind,
                                               int facing, uint32_t step) const {
    if (partyIdx < 0 || partyIdx >= 3) return {};
    const Entity& p = party_[partyIdx];
    CostumeSelection cost;
    uint16_t headId = inventory_.equipped[partyIdx][0];
    uint16_t armorId = inventory_.equipped[partyIdx][4];
    uint16_t weaponId = inventory_.equipped[partyIdx][6];
    uint16_t offhandId = inventory_.equipped[partyIdx][7];

    auto fetchWithFallback = [&](uint16_t animTypeId, int cls, uint16_t wId, uint16_t oId,
                                 int8_t dispType, uint16_t dispInfo, int16_t palId) -> CachedSprite {
        CachedSprite cs = getAnimSprite(r, animTypeId, actKind, cls, wId, oId, dispType, dispInfo, facing, step, palId, &cost);
        if (!cs.tex && actKind > 2) {
            uint8_t fallbackAtk = db_.basicAttackActId(cls, wId);
            if (fallbackAtk != actKind) {
                cs = getAnimSprite(r, animTypeId, fallbackAtk, cls, wId, oId, dispType, dispInfo, facing, step, palId, &cost);
            }
        }
        if (!cs.tex && actKind > 2) {
            cs = getAnimSprite(r, animTypeId, 2, cls, wId, oId, dispType, dispInfo, facing, step, palId, &cost);
        }
        if (!cs.tex && actKind != 0) {
            cs = getAnimSprite(r, animTypeId, 0, cls, wId, oId, dispType, dispInfo, facing, step, palId, &cost);
        }
        return cs;
    };

    if (partyIdx == 0 && prologueBlockActive_ && p.refId == 283) {
        const NpcDataInfo& ni = cachedNpcInfo(283);
        const NpcAbilityData& ab = cachedNpcAbility(283);
        uint16_t h = headId ? headId : ab.headId;
        uint16_t a = armorId ? armorId : ab.armorId;
        uint16_t w = weaponId ? weaponId : ab.weaponId;
        uint16_t o = offhandId ? offhandId : ab.offhandId;
        cost.slotVariant = db_.resolveCharacterCostume(ni.displayInfo, w, a, o, h);
        for (uint8_t g = 0; g < 20; ++g) {
            cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], ab.classId, true, ni.flags);
        }
        return fetchWithFallback(ni.animTypeId, ab.classId, w, o, 4, ni.displayInfo, -1);
    }
    if (partyIdx == 0) {
        cost.slotVariant = db_.resolveCharacterCostume(0, weaponId, armorId, offhandId, headId);
        for (uint8_t g = 0; g < 20; ++g) {
            cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], p.classId, false, 0);
        }
        return fetchWithFallback(0, p.classId, weaponId, offhandId, 4, 0, -1);
    }
    const NpcDataInfo& ni = cachedNpcInfo(p.refId);
    const NpcAbilityData& ab = cachedNpcAbility(p.refId);
    uint16_t h = headId ? headId : ab.headId;
    uint16_t a = armorId ? armorId : ab.armorId;
    uint16_t w = weaponId ? weaponId : ab.weaponId;
    uint16_t o = offhandId ? offhandId : ab.offhandId;
    cost.slotVariant = db_.resolveCharacterCostume(ni.displayInfo, w, a, o, h);
    if (ni.displayType == 4) {
        for (uint8_t g = 0; g < 20; ++g) {
            cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], p.classId, true, ni.flags);
        }
    }
    return fetchWithFallback(ni.animTypeId, p.classId, w, o, ni.displayType, ni.displayInfo, ni.paletteId);
}

namespace {
constexpr Color brass{141,117,86,255}, brightGold{242,194,88,255}, focusTeal{45,212,191,255};
constexpr Color paperInk{31,24,18,255}, bronzeInk{92,52,16,255}, paperEdge{122,99,71,255};
constexpr Color warmText{245,236,216,255}, mutedText{203,185,155,255}, parchment{239,225,196,255};
constexpr Color positiveInk{110,231,183,255}, dangerInk{255,138,122,255};

Rect sourceRect(PngiRecord p) {
    return {float(p.x), float(p.y), float(p.w), float(p.h)};
}

Rect insetRect(Rect b, float n) {
    return {b.x+n, b.y+n, b.w-2*n, b.h-2*n};
}

// All top-panel actions, including the swapped touch panel, use these bounds.
struct FrontLayout {
    float w, h, scale;
    FrontLayout(float width, float height) : w(width), h(height), scale(height / 320) {}
    Rect button(int i) const {
        const float width = std::round(192 * scale);
        return {std::floor((w-width)/2), std::round((166 + 44*i)*scale), width, std::round(36*scale)};
    }
    Rect picker() const {
        const float width = std::min(w-6, std::round(316*scale)), height = std::round(182*scale);
        return {std::floor((w-width)/2), std::floor((h-height)/2), width, height};
    }
    Rect slot(int i) const {
        const Rect b = picker();
        return {b.x+14*scale, b.y+(31+30*i)*scale, b.w-28*scale, 25*scale};
    }
    Rect lore() const {
        return {9*scale,43*scale,std::min(168*scale,w*0.337f),141*scale};
    }
    Rect podium(int i) const {
        const float step = (w-16*scale)/6;
        return {std::round(10*scale+i*step), std::round(239*scale), std::floor(step-4*scale), std::round(72*scale)};
    }
    Rect back() const { return {w-62*scale, 5*scale, 54*scale, 32*scale}; }
    Rect confirm(bool phone) const {
        if (phone) return {w-128*scale,175*scale,112*scale,42*scale};
        return {std::round(w/2-52*scale),192*scale,104*scale,32*scale};
    }
};

void centerLabel(IRender2D& r, Rect box, const std::string& text, Color ink, int size = 1) {
    const int sc = std::max(1, size);
    const int maxChars = std::max(1, static_cast<int>((box.w - 4.0f) / (6.0f * sc)));
    std::string shown = text;
    if (static_cast<int>(shown.size()) > maxChars) {
        shown = (maxChars > 2) ? (shown.substr(0, static_cast<size_t>(maxChars - 2)) + "..")
                               : shown.substr(0, static_cast<size_t>(maxChars));
    }
    r.drawText(std::round(box.x + box.w/2 - 3.0f*sc*shown.size()),
               std::round(box.y + box.h/2 - 4*sc), sc, shown, ink);
}

void ironInset(IRender2D& r, Rect b, bool selected = false) {
    r.drawRect(b, selected ? Color{42,34,27,255} : Color{23,18,14,255});
    r.drawBorder(b, 1, selected ? focusTeal : Color{93,75,56,255});
}

void ironPanel(IRender2D& r, Rect b, bool rivets = true, bool selected = false) {
    constexpr Color bands[] = {{39,32,26,255},{36,30,24,255},{33,27,22,255},{30,24,20,255},
                               {28,22,18,255},{26,21,17,255},{24,19,16,255},{21,17,14,255}};
    for (int i = 0; i < 8; ++i) {
        const float top = std::round(b.h*i/8);
        r.drawRect({b.x,b.y+top,b.w,std::round(b.h*(i+1)/8)-top}, bands[i]);
    }
    r.drawBorder(b, 1, selected ? focusTeal : brass);
    r.drawBorder(insetRect(b,1), 1, {20,16,13,255});
    r.drawRect({b.x+2,b.y+2,b.w-4,1}, {248,226,176,70});
    if (rivets) for (float x : {b.x+4,b.x+b.w-6}) for (float y : {b.y+4,b.y+b.h-6})
        r.drawRect({x,y,2,2}, brightGold);
}

void divider(IRender2D& r, float cx, float y, float half, uint8_t alpha = 255) {
    for (int i = 0; i < 8; ++i) {
        const float a = std::floor(half*i/8), b = std::floor(half*(i+1)/8);
        Color c{229,169,60,static_cast<uint8_t>(alpha*(8-i)/8)};
        r.drawRect({cx+a,y,b-a,1},c);
        r.drawRect({cx-b,y,b-a,1},c);
    }
    for (int i = -2; i <= 2; ++i) {
        const float d = float(2-std::abs(i));
        r.drawRect({cx-d,y+i,2*d+1,1},{242,194,88,alpha});
    }
}

#include "phone_widgets.inl"

void badge(IRender2D& r, Rect b, const std::string& text, bool phone=false) {
    r.drawRect(b,phone?Color{24,45,53,255}:Color{142,27,22,255});
    r.drawBorder(b,1,{217,155,38,255});
    centerLabel(r,b,text,{255,249,236,255});
}

void keycap(IRender2D& r, Rect b, const std::string& label) {
    r.drawRect(b,{42,34,27,255});
    r.drawBorder(b,1,brass);
    centerLabel(r,b,label,brightGold);
}
} // namespace

void GameApp::prepareClassLabels() {
    const FrontLayout front{float(vp_.logicalW),float(vp_.logicalH)};
    const int columns = std::max(8,int((front.lore().w-22)/6));
    const int skillCols = std::max(8,int((front.lore().w-56)/6));
    for (size_t i = 0; i < classPreviews_.size(); ++i) {
        const auto& ci = classPreviews_[i];
        auto& labels = classLabels_[i];
        const auto space = ci.name.find(' ');
        labels.name[0] = ci.name.substr(0,space);
        labels.name[1] = space == std::string::npos ? "" : ci.name.substr(space+1);
        const auto details = ci.weaponTypeLabel.empty() ? ci.desc : ci.weaponTypeLabel + "\n" + ci.desc;
        labels.lore = wrapDialogLines(details,columns,int(details.size())+1);
        const auto skill = wrapDialogLines(db_.actName(ci.starterActId),skillCols,2);
        labels.starter = {};
        for (size_t j = 0; j < skill.size(); ++j) labels.starter[j] = skill[j];
        labels.stats = {std::to_string(ci.str),std::to_string(ci.dex),std::to_string(ci.vit),
                        std::to_string(ci.intel),std::to_string(ci.men)};
    }
}

void GameApp::render(IRender2D& r) const {
    // The fallback shares the sheet cache and is never uploaded on a normal title boot.
    auto fallbackBackground = [&](float w, float h) {
        const auto& bg = sprites_.titleBg();
        if (const auto texture = getSheetTex(r,bg))
            r.drawTexture(texture,{0,0,float(bg.width),float(bg.height)},{0,0,w,h},false,{255,255,255,255});
        else r.drawRect({0,0,w,h},{18,14,11,255});
    };

    ++frameCounter_;

    // Clean full-screen Title & ClassSelect without leaking Ruined Village gameplay behind them
    if (pendingSpriteClear_) {
        for (const auto& kv : spriteTexCache_) {
            if (kv.second.tex) r.destroyTexture(kv.second.tex);
        }
        spriteTexCache_.clear();
        imgFontDigitCache_.fill({});
        pendingSpriteClear_ = false;
    }
    if (spriteTexCache_.size() > 512) {
        for (auto it = spriteTexCache_.begin(); it != spriteTexCache_.end(); ) {
            if (frameCounter_ > it->second.lastUsedFrame + 180) {
                if (it->second.tex) r.destroyTexture(it->second.tex);
                it = spriteTexCache_.erase(it);
            } else {
                ++it;
            }
        }
    }

    if (mode_ == AppMode::Title) {
        // TITLE_Draw @0xbb154 & MAINMENU_DrawMenuButton @0xba488 using MainMenu.png [8] & Title.png [7]
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float sc = vh / 320.0f;
        const float cover = std::max(vh/carnia::tree.h,vw/carnia::tree.w);
        const float bgSrcW = vw / cover;
        const float bgSrcH = vh / cover;
        const float bgSrcX = carnia::tree.x + std::max(0.0f,(carnia::tree.w-bgSrcW)*0.5f);
        const float bgSrcY = carnia::tree.y + std::max(0.0f,(carnia::tree.h-bgSrcH)*0.5f);
        const float oy = 0.0f;
        const int txtSc = std::max(1, static_cast<int>(std::round(sc * 0.85f)));
        const TextureHandle tMain = getSheetTex(r, sprites_.mainMenuSheet());
        const TextureHandle tTitle = getSheetTex(r, sprites_.titleSheet());

        if (tMain) {
            // Gentle forest camera sway clamped inside carnia::tree
            const float sway = std::sin(animTime_ * 0.28f) * std::min(4.0f, std::max(0.0f, (carnia::tree.w - bgSrcW) * 0.4f));
            const float panX = std::clamp<float>(bgSrcX + sway, static_cast<float>(carnia::tree.x),
                                                 static_cast<float>(carnia::tree.x) + std::max(0.0f, static_cast<float>(carnia::tree.w) - bgSrcW));
            r.drawTexture(tMain, {panX, bgSrcY, bgSrcW, bgSrcH}, {0.0f, 0.0f, vw, vh}, false, {255, 255, 255, 255});
        } else fallbackBackground(vw,vh);

        // Ambient forest fireflies/pollen motes & drifting golden leaves (10 + 6 deterministic, zero alloc)
        for (int i = 0; i < 10; ++i) {
            const float seed = static_cast<float>(i) * 1.61803f;
            const float px = std::fmod(vw * (0.08f + 0.84f * std::fmod(seed * 2.37f, 1.0f)) +
                                       std::sin(animTime_ * (0.6f + 0.1f * (i & 3)) + seed * 5.0f) * 14.0f * sc + vw, vw);
            const float py = std::fmod(vh * 1.05f - std::fmod(animTime_ * (9.0f + 2.5f * (i % 4)) + seed * 130.0f, vh * 1.15f), vh);
            const float tw = 0.5f + 0.5f * std::sin(animTime_ * (2.6f + 0.4f * (i % 5)) + seed * 7.0f);
            const auto ha = static_cast<uint8_t>(26.0f + 56.0f * tw);
            const auto ca = static_cast<uint8_t>(90.0f + 135.0f * tw);
            r.drawRect({px - 2.0f * sc, py - 2.0f * sc, 4.0f * sc, 4.0f * sc}, {255, 224, 130, ha});
            r.drawRect({px - 0.7f * sc, py - 0.7f * sc, 1.4f * sc, 1.4f * sc}, {255, 248, 210, ca});
        }
        for (int i = 0; i < 6; ++i) {
            const float seed = static_cast<float>(i) * 2.13f;
            const float prog = std::fmod(animTime_ * (0.045f + 0.01f * (i % 3)) + seed * 0.31f, 1.0f);
            const float lx = std::fmod(vw * (0.05f + 0.75f * std::fmod(seed * 0.67f, 1.0f)) + prog * vw * 0.42f +
                                       std::sin(animTime_ * 1.4f + seed) * 10.0f * sc, vw);
            const float ly = -8.0f * sc + prog * (vh + 16.0f * sc);
            const float lw = (2.6f + (i & 1) * 0.8f) * sc;
            const float lh = 1.6f * sc;
            const Color leafCol = (i & 1) ? Color{226, 174, 72, 175} : Color{198, 136, 56, 155};
            r.drawRect({lx, ly, lw, lh}, leafCol);
        }

        if (tTitle) {
            const float logoCx = vw * 0.5f;
            const float logoCy = oy + 81.0f * sc;
            const float bobY = std::sin(animTime_ * 1.6f) * 2.2f * sc;
            // 1. Rotating pale-yellow 6-pointed magic rune circle behind logo (Title.png [2] {306, 308, 202, 202})
            const float outerSz = std::round(176.0f * sc);
            const auto outerAlpha = static_cast<uint8_t>(68.0f + 28.0f * std::sin(animTime_ * 1.1f));
            r.drawTextureRotated(tTitle, {306.0f, 308.0f, 202.0f, 202.0f},
                                 logoCx, logoCy + bobY * 0.4f, outerSz, outerSz,
                                 animTime_ * 0.22f, {255, 240, 185, outerAlpha}, true);
            // 2. Counter-rotating cyan magic rune circle behind logo (Title.png [7] {308, 206, 76, 76})
            const float innerSz = std::round(108.0f * sc);
            const auto innerAlpha = static_cast<uint8_t>(84.0f + 34.0f * std::cos(animTime_ * 1.5f));
            r.drawTextureRotated(tTitle, {308.0f, 206.0f, 76.0f, 76.0f},
                                 logoCx, logoCy + bobY * 0.4f, innerSz, innerSz,
                                 -animTime_ * 0.55f, {175, 235, 255, innerAlpha}, true);
            // 3. Official Inotia 3 logo: Title.png [7][0] (1, 2, 304, 305) with gentle floating breath
            const float lw = std::round(158.0f * sc);
            const float lh = std::round(158.0f * sc);
            r.drawTexture(tTitle, {1.0f, 2.0f, 304.0f, 305.0f},
                          {std::floor((vw - lw) * 0.5f), oy + 2.0f * sc + bobY, lw, lh},
                          false, {255, 255, 255, 255});
            // 4. Orbiting light glow ON TOP of logo (1:1 TITLE_Draw @0xbb154 -> DrawTitleEffectLighten @0xbb0f4)
            const float phase = animTime_ * 1.4f;
            const float gx = vw * 0.5f + std::cos(phase) * 24.0f * sc;
            const float gy = oy + (72.0f + std::sin(phase) * 16.0f) * sc + bobY;
            const float glowW = 106.0f * sc;
            const float glowH = glowW * (187.0f / 201.0f);
            const auto glowAlpha = static_cast<uint8_t>(92.0f + 36.0f * std::sin(2.0f * phase));
            r.drawTexture(tTitle, {308.0f, 2.0f, 201.0f, 187.0f},
                          {gx - glowW * 0.5f, gy - glowH * 0.5f, glowW, glowH},
                          false, {255, 240, 200, glowAlpha}, true);
        } else {
            r.drawText(vw * 0.5f - 48.0f, oy + 40.0f * sc, txtSc, "INOTIA 3", {229, 169, 60, 255});
        }

        const FrontLayout front(vw,vh);
        const TomeLabel* first = nullptr;
        for (const auto& slot : tomeLabels_) {
            if (!slot.present) continue;
            first = &slot;
            if (!slot.level.empty()) break;
        }
        for (int i = 0; i < 2; ++i) {
            Rect b = front.button(i);
            const bool focused = titleCursor_ == i && !titleSavePickerOpen_;
            const bool enabled = !i || first;
            if (phoneUi_) {
                phoneButton(r,b,"",focused,enabled);
                phoneGlyph(r,i?phone_art::Tome:phone_art::Sword,b.x+9,b.y+4);
                const std::string label=i?"Continue":"New Game";
                centerLabel(r,{b.x+15,b.y,b.w-15,b.h},label,{29,13,7,255},2);
                centerLabel(r,{b.x+15,b.y-2,b.w-15,b.h},label,!enabled?mutedText:focused?brightGold:warmText,2);
                if(enabled) r.drawText(b.x+b.w-22,b.y+9,2,">",brightGold);
                continue;
            }
            if (focused) {
                r.drawBorder(insetRect(b,-3),2,{45,212,191,44});
                r.drawBorder(insetRect(b,-1),1,{45,212,191,126});
            }
            if (tTitle) r.drawTexture(tTitle,sourceRect(i ? carnia::stone : carnia::wood),b,false,
                                      enabled ? Color{255,255,255,255} : Color{192,184,174,255});
            else r.drawRect(b,i ? parchment : Color{58,46,36,255});
            const bool level = i && first && !first->level.empty();
            const float sealW = level ? 10 + 6.0f*first->level.size() : 0;
            const int size = b.w >= 140 + sealW ? 2 : 1;
            const float x = std::floor(b.x + (b.w - 48*size - (level ? sealW+6 : 0))/2);
            const float y = std::floor(b.y + b.h/2 - 4*size);
            if (!i) r.drawText(x+1,y+1,size,"NEW GAME",{22,13,8,255});
            r.drawText(x,y,size,i ? "CONTINUE" : "NEW GAME",
                       i ? Color{43,26,16,255} : Color{255,247,228,255});
            if (level) badge(r,{x+48*size+6,std::floor(b.y+b.h/2)-7,sealW,14},first->level);
        }
        const Rect rail{12,vh-28,vw-24,21};
        if (phoneUi_) phoneInset(r,rail); else ironPanel(r,rail,false);
        if (phoneUi_) phoneTrim(r,rail);
        if (vp_.showControllerHints) {
            keycap(r,{20,rail.y+4,37,13},"D-Pad");
            r.drawText(62,rail.y+7,1,"Navigate",warmText);
            keycap(r,{121,rail.y+4,14,13},"A");
            r.drawText(140,rail.y+7,1,"Select",warmText);
        } else {
            r.drawText(22,rail.y+7,1,"Tap button to begin",warmText);
        }
        static const std::string subtitle = "Children of Carnia";
        if (vw >= 320) r.drawText(vw-130,rail.y+7,1,subtitle,brightGold);

        if (titleSavePickerOpen_) {
            r.drawRect({0,0,vw,vh},{8,6,5,165});
            const Rect picker = front.picker();
            if (phoneUi_) phonePanel(r,picker,true); else ironPanel(r,picker,true);
            centerLabel(r,{picker.x,picker.y,picker.w,30*sc},"CONTINUE SAVE",brightGold);
            for (int i = 0; i < visibleSaveSlots(); ++i) {
                const auto& label = tomeLabels_[i];
                const Rect row = front.slot(i);
                if (phoneUi_) {
                    phoneButton(r,row,"",i==titleSaveSlot_,label.present);
                    if(label.present) {
                        phoneGlyph(r,phone_art::Tome,row.x+7,row.y+5,1);
                        r.drawText(row.x+row.w-15,row.y+7,1,">",brightGold);
                    }
                    const float x=row.x+24;
                    const size_t available=static_cast<size_t>((row.w-44)/6);
                    r.drawText(x,row.y+(label.second.empty()?8:3),1,label.first.substr(0,available),
                               !label.present?mutedText:i==titleSaveSlot_?brightGold:warmText);
                    if(!label.second.empty()) r.drawText(x,row.y+13,1,label.second.substr(0,available),warmText);
                    continue;
                }
                ironInset(r,row,i == titleSaveSlot_);
                if (i == titleSaveSlot_) r.drawRect({row.x+1,row.y+1,3,row.h-2},brightGold);
                const float y = std::floor(row.y+row.h/2);
                r.setClip(row);
                r.drawText(row.x+8,y-(label.second.empty()?4:9),1,label.first,i == titleSaveSlot_ ? brightGold : warmText);
                if (!label.second.empty()) r.drawText(row.x+8,y+1,1,label.second,mutedText);
                r.clearClip();
            }
            if (visibleSaveSlots() == 3)
                centerLabel(r,front.slot(3),"Auto-save after quests and bosses",brightGold);
            centerLabel(r,{picker.x,picker.y+154*sc,picker.w,26*sc},
                        vp_.showControllerHints ? "A Load   B Back" : "Tap Save to Load   Tap Outside to Close",mutedText);
        }
        return;
    }

    if (mode_ == AppMode::ClassSelect) {
        // STATEMAINMENU_ProcessSelectClass @0xbca7c & SELECTCLASS_DrawGRP @0xbc438.
        // UNVERIFIED stage spacing, easing and glow timing for dynamic viewports.
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float uiSc = vh / 320.0f;
        const float logW = vw / uiSc; // ~426.67 on 4:3, 480 on 3:2, ~568.89 on 16:9
        const float cxMid = logW * 0.5f;
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {x * uiSc, y * uiSc, w * uiSc, h * uiSc};
        };
        WorldView cwv{};
        if (phoneUi_ && classSelectMap_.mapId()==134) {
            r.drawRect(R(0,0,logW,320),{36,25,19,255});
            const auto side=std::min(226.f,logW-2*std::min(168.f,logW*.337f)-24);
            classSelectMap_.renderFullGround(r,sprites_,R(cxMid-side/2,(227-side)/2,side,side));
            cwv.scale=1.45f;
        } else if (classSelectMap_.mapId() == 134) {
            classSelectMap_.snapCamera({160.0f, 160.0f}, vp_);
            classSelectMap_.renderGroundLayers(r, sprites_, vp_);
            cwv = classSelectMap_.computeWorldView(vp_);
        } else {
            fallbackBackground(vw,vh);
            cwv.scale = uiSc;
        }

        const TextureHandle tUi = getSheetTex(r, sprites_.ui0Sheet());
        const TextureHandle shadowTex = getSheetTex(r, sprites_.shadowSprite());
        const FrontLayout front(vw,vh);
        const ClassStarterInfo& ci = classPreviews_[selectedClassId_];
        const auto& classText = classLabels_[selectedClassId_];
        const float rightW = std::min(136.0f,logW*0.278f);
        if (!phoneUi_) {
            r.drawRect(R(0,0,cxMid-64,320),{18,14,11,240});
            r.drawRect(R(cxMid+64,0,cxMid-64,320),{18,14,11,240});
        }
        r.drawRect(R(0,227,logW,93),{18,14,11,255});
        auto costumeFor = [&](int i) {
            const ClassStarterInfo& preview = classPreviews_[i];
            CostumeSelection scost;
            scost.slotVariant = preview.defaultCostume;
            for (uint8_t g = 0; g < 20; ++g) {
                scost.slotPalette[g] = db_.costumePaletteId(g, scost.slotVariant[g], i, false, 0);
            }
            return scost;
        };
        {
            const int i = selectedClassId_;
            const auto& preview = classPreviews_[i];
            auto scost = costumeFor(i);
            const float t = classAdvance_[i];
            const float advance = t * t * (3.0f - 2.0f * t);
            const float x = cxMid;
            const float y = (phoneUi_ ? 133.f : 156.f) + 10.f * advance;
            if (shadowTex) {
                const float w = 16.0f + 4.0f * advance;
                r.drawTexture(shadowTex, {0.0f, 0.0f, 16.0f, 12.0f},
                              R(x - w * 0.5f, y - 8.0f, w, 14.0f), false, {255, 255, 255, 130});
            }
            // Same walk and idle actions and rates as the party renderer.
            const bool walking = t > 0.0f && t < 1.0f;
            const uint32_t step = static_cast<uint32_t>(animTime_ * (walking ? 9.0f : 4.0f)) + i;
            const CachedSprite scs = getAnimSprite(r, 0, walking ? 1 : 0, i,
                preview.showcaseWeaponId, preview.showcaseOffhandId, 4, 0, 0, step, -1, &scost);
            if (scs.tex && scs.w > 0 && scs.h > 0) {
                const float sc = (0.85f + 0.10f * advance) * cwv.scale;
                const auto brighten = [advance](int base) {
                    return static_cast<uint8_t>(base + (255 - base) * advance);
                };
                r.drawTexture(scs.tex, {0.0f, 0.0f, static_cast<float>(scs.w), static_cast<float>(scs.h)},
                              {std::round(x * uiSc - scs.ax * sc), std::round(y * uiSc - scs.ay * sc),
                               std::round(scs.w * sc), std::round(scs.h * sc)}, false,
                              {brighten(205), brighten(200), brighten(192), brighten(225)});
            }
        }

        const Rect header = R(8,5,phoneUi_ ? std::min(168.f,logW*.337f) : logW-16,32);
        if (phoneUi_) phoneInset(r,header); else ironPanel(r,header);
        static const std::string heading = "Create a New Character";
        if (phoneUi_) centerLabel(r,header,heading,brightGold);
        else r.drawText(header.x+10,std::round(header.y+header.h/2-4),1,heading,brightGold);
        const Rect back = front.back();
        if(phoneUi_) phoneButton(r,back,"< Back");
        else keycap(r,insetRect(back,4),(vp_.showControllerHints && back.w >= 50) ? "B Back" : "Back");
        if (vp_.showControllerHints && back.x > header.x+248) keycap(r,{back.x-92,back.y+back.h/2-8,88,16},"L/R Switch");
        auto socket = [&](int act, Rect box, bool light) {
            if (tUi) r.drawTexture(tUi,sourceRect(light ? carnia::light : carnia::dark),
                                   box,false,{255,255,255,255});
            const int idx = db_.skillAtlasIndexForAct(act);
            if (idx >= 0) drawSkillIconScaled(r,idx,insetRect(box,std::round(box.w*0.18f)));
        };

        const Rect lore = front.lore();
        if (phoneUi_) phoneInset(r,lore); else ironPanel(r,lore,true);
        const int titleSize = 12*ci.name.size()+32 <= lore.w ? 2 : 1;
        centerLabel(r,{lore.x,lore.y+5,lore.w,21},ci.name,brightGold,titleSize);
        const Rect tray{lore.x+10,lore.y+lore.h-42,lore.w-20,33};
        const float lineHeight = 11;
        const float visibleHeight = std::floor((tray.y-lore.y-28)/lineHeight)*lineHeight;
        const float overflow = std::max(0.0f,classText.lore.size()*lineHeight-visibleHeight);
        const float phase = std::fmod(classDescElapsed_,4.0f+overflow/lineHeight);
        const float scroll = std::clamp((phase-2)*lineHeight,0.0f,overflow);
        const float textY = std::round(lore.y+26);
        r.setClip({lore.x+10,textY,lore.w-20,visibleHeight});
        for (size_t i = size_t(scroll/lineHeight); i < classText.lore.size(); ++i) {
            const float y = std::round(textY+i*lineHeight-scroll);
            if (y >= textY+visibleHeight) break;
            r.drawText(lore.x+11,y,1,classText.lore[i],i==0 ? mutedText : warmText);
        }
        r.clearClip();
        if (phoneUi_) phoneInset(r,tray); else ironPanel(r,tray,false);
        socket(ci.starterActId,{tray.x+3,tray.y+3,27,27},true);
        r.drawText(tray.x+32,tray.y+4,1,tray.w >= 114 ? "Starter Skill" : "Starter",{203,185,155,255});
        for (int i = 0; i < 2; ++i)
            r.drawText(tray.x+32,tray.y+14+i*9,1,classText.starter[i],brightGold);

        const Rect stats = R(logW-rightW-9,43,rightW,120);
        if (phoneUi_) phoneInset(r,stats); else ironPanel(r,stats);
        centerLabel(r,{stats.x,stats.y+3,stats.w,18},stats.w >= 105 ? "Base Attributes" : "Attributes",brightGold);
        divider(r,std::floor(stats.x+stats.w/2),stats.y+22,stats.w/2-7);
        static const char* labels[] = {"STR","DEX","VIT","INT","MEN","LUK"};
        const int values[] = {ci.str,ci.dex,ci.vit,ci.intel,ci.men};
        static const std::string hidden = "??";
        for (int i = 0; i < 6; ++i) {
            const float y = std::round(stats.y+29+i*(stats.h-43)/5);
            r.drawText(stats.x+8,y,1,labels[i],warmText);
            r.drawText(stats.x+stats.w-22,y,1,i==5 ? hidden : classText.stats[i],brightGold);
            if (i==5) continue;
            const Rect bar{stats.x+30,y,stats.w-57,7};
            r.drawRect(bar,{18,14,11,255});
            r.drawBorder(bar,1,brass);
            // Mockup 02 shows a full bar at 30. This scale is presentation only.
            const float fill = std::round((bar.w-2)*std::clamp(values[i]/30.0f,0.0f,1.0f));
            if (fill > 0) {
                r.drawRect({bar.x+1,y+1,fill,5},{229,169,60,255});
                r.drawRect({bar.x+1,y+1,fill,1},brightGold);
            }
        }

        const Rect start = front.confirm(phoneUi_);
        if(phoneUi_) phoneButton(r,start,"",true);
        else ironPanel(r,start,false);
        centerLabel(r,start,vp_.showControllerHints ? (start.w >= 90 ? "A Start Story" : "A Start") : "Start Story",brightGold);
        for (int i = 0; i < 6; ++i) {
            const Rect card = front.podium(i);
            const bool active = i == selectedClassId_;
            if(phoneUi_) phoneButton(r,card,"",active);
            else ironPanel(r,card,false,active);
            const float cx = std::round(card.x+card.w/2);
            const float side = std::round(std::min(card.w-6,card.h-31));
            if (phoneUi_) {
                const auto& p=classPreviews_[i];
                auto outfit=costumeFor(i);
                const auto sprite=getAnimSprite(r,0,0,i,p.showcaseWeaponId,p.showcaseOffhandId,4,0,0,0,-1,&outfit);
                if (sprite.tex && sprite.w>0 && sprite.h>0) {
                    const float scale=std::min((card.w-8)/sprite.w,side/sprite.h);
                    r.drawTexture(sprite.tex,{0,0,float(sprite.w),float(sprite.h)},
                        {std::round(cx-sprite.w*scale/2),card.y+4+side-sprite.h*scale,
                         sprite.w*scale,sprite.h*scale},false,{255,255,255,255});
                }
            } else socket(classPreviews_[i].starterActId,{cx-std::floor(side/2),card.y+4,side,side},active);
            const auto& name = classPreviews_[i].name;
            const Color ink = active ? brightGold : warmText;
            const bool split = name.size()*6+4 > card.w && !classLabels_[i].name[1].empty();
            const float base = card.y+card.h-25;
            if (split) {
                for (int j = 0; j < 2; ++j)
                    centerLabel(r,{card.x,base+1+j*10,card.w,10},classLabels_[i].name[j],ink);
            } else {
                if (name.size()*6 > card.w && name.size()*5 <= card.w) {
                    // Drop tracking on narrow viewports, preserving every 5px glyph.
                    const float left = std::round(cx-2.5f*name.size());
                    for (size_t j = 0; j < name.size(); ++j)
                        r.drawText(left+5*j,base+1,1,std::string(1,name[j]),ink);
                } else centerLabel(r,{card.x,base,card.w,10},name,ink);
                if (active) badge(r,{cx-21,base+10,42,10},"Active",phoneUi_);
            }
        }
        return;
    }

    if (map_.pixelScale()) r.setUniformWorldScale(true);
    map_.renderGroundLayers(r, sprites_, vp_);
    const WorldView wv = map_.computeWorldView(vp_);

    // Subtle enterable doorway / road exit markers (clustered per destMapId, fixed-size stack array)
    if (mode_ == AppMode::Gameplay && !map_.data().portals.empty()) {
        struct PortalCluster { uint16_t dest; float sumX, sumY; int count; int minTx, maxTx, minTy, maxTy; };
        PortalCluster clusters[16]{};
        int clusterCount = 0;
        for (const auto& pt : map_.data().portals) {
            if (pt.destMapId == map_.mapId()) continue;
            bool blocked = false;
            for (const auto& n : npcs_) {
                if (!n.alive) continue;
                const int ntx = static_cast<int>(std::floor(n.pos.x / 16.0f));
                const int nty = static_cast<int>(std::floor(n.pos.y / 16.0f));
                if (ntx == static_cast<int>(pt.x) && nty == static_cast<int>(pt.y)) { blocked = true; break; }
            }
            if (blocked) continue;
            int found = -1;
            for (int c = 0; c < clusterCount; ++c) {
                if (clusters[c].dest != pt.destMapId) continue;
                const float avgX = clusters[c].sumX / clusters[c].count;
                const float avgY = clusters[c].sumY / clusters[c].count;
                if (std::abs(static_cast<float>(pt.x) - avgX) <= 3.0f &&
                    std::abs(static_cast<float>(pt.y) - avgY) <= 3.0f) { found = c; break; }
            }
            if (found < 0 && clusterCount < 16) {
                found = clusterCount++;
                clusters[found] = {pt.destMapId, 0, 0, 0, pt.x, pt.x, pt.y, pt.y};
            }
            if (found >= 0) {
                auto& cl = clusters[found];
                cl.sumX += static_cast<float>(pt.x);
                cl.sumY += static_cast<float>(pt.y);
                cl.count += 1;
                cl.minTx = std::min(cl.minTx, static_cast<int>(pt.x));
                cl.maxTx = std::max(cl.maxTx, static_cast<int>(pt.x));
                cl.minTy = std::min(cl.minTy, static_cast<int>(pt.y));
                cl.maxTy = std::max(cl.maxTy, static_cast<int>(pt.y));
            }
        }
        const int mw = map_.data().width, mh = map_.data().height;
        const float pulse = 0.5f + 0.5f * std::sin(animTime_ * 3.0f);
        const float bob = std::sin(animTime_ * 4.2f) * 2.0f * wv.scale;
        const uint8_t padAlpha = static_cast<uint8_t>(38.0f + 32.0f * pulse);
        const uint8_t arrowAlpha = static_cast<uint8_t>(115.0f + 75.0f * pulse);
        const Color padCol{245, 224, 158, padAlpha};
        const Color arrCol{245, 224, 158, arrowAlpha};
        const Color outCol{20, 16, 12, static_cast<uint8_t>(arrowAlpha * 0.7f)};
        for (int c = 0; c < clusterCount; ++c) {
            const auto& cl = clusters[c];
            const float wx = (cl.sumX / cl.count) * 16.0f + 8.0f;
            const float wy = (cl.sumY / cl.count) * 16.0f + 8.0f;
            const float sx = wv.snapX((wx - wv.camX) * wv.scale);
            const float sy = wv.snapY((wy - wv.camY) * wv.scale);
            if (sx < -24.0f || sy < -24.0f || sx > vp_.logicalW + 24.0f || sy > vp_.logicalH + 24.0f) continue;
            // Subtle floor pad glow
            const float pr = 6.5f * wv.scale;
            r.drawRect({sx - pr, sy - pr * 0.45f, pr * 2.0f, pr * 0.9f}, padCol);
            // Direction: edge exits point outward; interior doorways point up
            int dir = 2; // 0=down, 1=left, 2=up, 3=right
            if (cl.minTx <= 1) dir = 1;
            else if (cl.maxTx >= mw - 2) dir = 3;
            else if (cl.maxTy >= mh - 2) dir = 0;
            else if (cl.minTy <= 1) dir = 2;
            const float s = std::max(1.0f, wv.scale);
            const float ax = sx + (dir == 3 ? bob : (dir == 1 ? -bob : 0.0f));
            const float ay = sy + (dir == 0 ? bob : (dir == 2 ? -bob : 0.0f));
            for (int k = 0; k < 3; ++k) {
                const float off = static_cast<float>(k) * 2.0f * s;
                const float span = static_cast<float>(k) * 2.2f * s + 1.5f * s;
                if (dir == 2 || dir == 0) {
                    const float dy = (dir == 2) ? (-4.0f * s + off) : (4.0f * s - off);
                    r.drawRect({ax - span * 0.5f - 1.0f, ay + dy - 1.0f, span + 2.0f, 3.0f}, outCol);
                    r.drawRect({ax - span * 0.5f, ay + dy, span, 1.5f}, arrCol);
                } else {
                    const float dx = (dir == 1) ? (-4.0f * s + off) : (4.0f * s - off);
                    r.drawRect({ax + dx - 1.0f, ay - span * 0.5f - 1.0f, 3.0f, span + 2.0f}, outCol);
                    r.drawRect({ax + dx, ay - span * 0.5f, 1.5f, span}, arrCol);
                }
            }
        }
    }

    // GAMEPLAY_DrawFocus @ 0x063964 uses Screen (filter 5) for i_ui[69].
    // Approximate it with additive blending so opaque black leaves the floor unchanged.
    if (lockedTargetMonsterId_ != 0) {
        for (const auto& m : monsters_) {
            if (!m.alive || !visibleMonster(m) || m.id != lockedTargetMonsterId_) continue;
            float mx = wv.snapX((m.pos.x - wv.camX) * wv.scale);
            float my = wv.snapY((m.pos.y - wv.camY) * wv.scale);
            CachedSprite fcs = getEntitySprite(r, 19, 69, 0, nullptr, -1, false, false);
            if (fcs.tex && fcs.w > 0 && fcs.h > 0) {
                r.drawTexture(fcs.tex, {0.0f, 0.0f, static_cast<float>(fcs.w), static_cast<float>(fcs.h)},
                              {wv.snapX(mx - fcs.ax * wv.scale), wv.snapY(my - fcs.ay * wv.scale),
                               wv.snapX(fcs.w * wv.scale), wv.snapY(fcs.h * wv.scale)},
                              false, {255, 255, 255, 235}, true);
            } else {
                r.drawBorder({mx - 10.0f * wv.scale, my - 5.0f * wv.scale, 20.0f * wv.scale, 10.0f * wv.scale},
                             1.5f, {229, 169, 60, 230});
            }
            break;
        }
    }

    auto drawEffects = [&](uint8_t layer) {
        for (const auto& ef : effectPool_) {
            if (!ef.active || ef.layer != layer) continue;
            Vec2 pos = ef.pos;
            bool flip = ef.flipH;
            if (ef.ownerSlot >= 0 && ef.ownerSlot < 3 && partyPresent_[ef.ownerSlot]) {
                const auto& owner = party_[ef.ownerSlot];
                if (!owner.alive || owner.hp<=0) continue;
                pos = owner.pos;
                flip = owner.facing == 1;
            } else if (ef.ownerMonsterId != 0) {
                bool hidden=false;
                for (const auto& owner : monsters_) {
                    if (owner.id == ef.ownerMonsterId) { hidden=!visibleMonster(owner); pos = owner.pos; break; }
                }
                if (hidden) continue;
            }
            const auto step = std::min(ef.frameCount - 1u,
                static_cast<uint32_t>(ef.age * ef.frameCount / ef.duration));
            const auto cs = getEntitySprite(r, static_cast<uint8_t>(10u + ef.packId),
                                            ef.animChunkIdx, step, nullptr, -1, flip, true);
            if (!cs.tex || cs.w <= 0 || cs.h <= 0) continue;
            const Rect src{0, 0, static_cast<float>(cs.w), static_cast<float>(cs.h)};
            const float scale = wv.scale * ef.visualScale;
            const Rect dst{wv.snapX((pos.x - wv.camX - cs.ax * ef.visualScale) * wv.scale),
                           wv.snapY((pos.y - wv.camY - cs.ay * ef.visualScale) * wv.scale),
                           cs.w * scale, cs.h * scale};
            if (layer == 1) {
                const int key = static_cast<int>(std::lround(pos.y)) * 256 + 3;
                drawList_.push_back({key, cs.tex, src, dst, false, false, 0, 0, -1,
                                     {255, 255, 255, 255}, cs.additive});
            } else {
                r.drawTexture(cs.tex, src, dst, false, {255, 255, 255, 255}, cs.additive);
            }
        }
    };
    drawEffects(0);
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i]) drawEntityOngoingAuras(r, party_[i], wv, true);
    }
    if (summonActive_ && summon_.alive) drawEntityOngoingAuras(r, summon_, wv, true);
    for (const auto& m : monsters_) {
        if (m.alive && visibleMonster(m)) drawEntityOngoingAuras(r, m, wv, true);
    }

    renderProps_.clear();
    map_.collectYProps(r, sprites_, vp_, renderProps_);
    auto& props = renderProps_;

    drawList_.clear();
    auto& drawList = drawList_;
    drawList.reserve(props.size() + npcs_.size() + monsters_.size() + 4 + kMaxActiveEffects + groundLoot_.drops().size());

    for (const auto& pr : props) {
        int sk = pr.sortKey != 0 ? pr.sortKey : ((static_cast<int>(std::lround(pr.sortY)) << 8) | 1);
        drawList.push_back({sk, pr.tex, {0.0f, 0.0f, pr.srcW, pr.srcH},
                            {pr.dstX, pr.dstY, pr.dstW, pr.dstH}, pr.flipH, false, 0.0f, 0.0f, -1.0f, {255, 255, 255, 255}});
    }

    for (const auto& n : npcs_) {
        if (!n.alive || n.refId == 45) continue; // anonymous dialogue anchor
        const NpcDataInfo& ni = cachedNpcInfo(n.refId);
        // 1:1 CHAR_DrawEx @0x077be0: negative displayType is invisible trigger/blocker (draw nothing)
        if (ni.displayType < 0) continue;
        const bool holdPose = (n.persistentActionPose == 4 || n.persistentActionPose == 5);
        uint8_t actKind = holdPose ? static_cast<uint8_t>(n.persistentActionPose)
                                   : ((n.actorActionTimer > 0.0f) ? n.actorActionOverride : (n.isMoving ? 1 : 0));
        uint32_t step = holdPose ? 31u : static_cast<uint32_t>(n.animTimer * (n.isMoving ? 8.0f : 3.0f));
        CachedSprite cs{};
        if (ni.displayType == 0) {
            const auto& np = sprites_.npcs();
            const uint32_t base2 = static_cast<uint32_t>(np.counts[0]) + np.counts[1];
            const uint32_t end3 = base2 + np.counts[2] + np.counts[3];
            if (ni.animTypeId != 0xFFFFu && ni.animTypeId >= base2 && ni.animTypeId < end3) {
                cs = getEntitySprite(r, 7, ni.animTypeId, step, nullptr, ni.paletteId, false, true);
            }
        } else {
            const NpcAbilityData& ab = cachedNpcAbility(n.refId);
            CostumeSelection cost;
            cost.slotVariant = ni.costume;
            if (ni.displayType == 4) {
                for (uint8_t g = 0; g < 20; ++g) {
                    cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], ab.classId, true, ni.flags);
                }
            }
            cs = getAnimSprite(r, ni.animTypeId, actKind, ab.classId, ab.weaponId, ab.offhandId,
                               ni.displayType, ni.displayInfo, n.facing, step, ni.paletteId,
                               (ni.displayType == 4 || ni.displayType == 3 || ni.displayType == 1) ? &cost : nullptr);
        }
        float cx = (n.pos.x - wv.camX) * wv.scale;
        float cy = (n.pos.y - wv.camY) * wv.scale;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(n.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {wv.spriteX(cx, cs.ax), wv.spriteY(cy, cs.ay), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, wv.snapX(cx), wv.snapY(cy), -1.0f, {255, 255, 255, 255}});
        }
    }

    for (const auto& m : monsters_) {
        if (!visibleMonster(m)) continue;
        const float duration = m.isBoss ? .62f : .42f;
        const float age = animTime_ - m.defeatedAt;
        if (!m.alive && (m.defeatedAt < 0 || age >= duration)) continue;
        auto mIt = monsterInfoCache_.find(m.refId);
        if (mIt == monsterInfoCache_.end()) {
            mIt = monsterInfoCache_.emplace(m.refId, db_.monsterStats(m.refId)).first;
        }
        const MonsterDataInfo& ms = mIt->second;
        CostumeSelection cost;
        cost.slotVariant = ms.costume;
        if (ms.displayType == 4) {
            for (uint8_t g = 0; g < 20; ++g) {
                cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], 0, true, 0);
            }
        }
        uint8_t actKind = (m.attackAnimTimer > 0.0f) ? 2 : (m.isMoving ? 1 : 0);
        uint32_t step = static_cast<uint32_t>(m.animTimer * (m.attackAnimTimer > 0.0f ? 10.0f : 6.0f));
        CachedSprite cs{};
        if (ms.displayType == 0 && ms.packIdx == 7) {
            cs = getEntitySprite(r, 7, ms.animIdx, step, nullptr, ms.paletteId, false, true);
        } else {
            cs = getAnimSprite(r, ms.animTypeId, actKind, 0, 0, 0,
                               ms.displayType, ms.displayInfo, m.facing, step, ms.paletteId,
                               (ms.displayType == 3 || ms.displayType == 4) ? &cost : nullptr);
            if (!cs.tex && actKind != 0) {
                cs = getAnimSprite(r, ms.animTypeId, 0, 0, 0, 0,
                                   ms.displayType, ms.displayInfo, m.facing, step, ms.paletteId,
                                   (ms.displayType == 3 || ms.displayType == 4) ? &cost : nullptr);
            }
            if (!cs.tex && (ms.displayType == 5 || m.isBoss)) {
                cs = getEntitySprite(r, ms.packIdx, ms.animIdx, step, nullptr, ms.paletteId, false, false);
            }
        }
        float cx = (m.pos.x - wv.camX) * wv.scale;
        float cy = (m.pos.y - wv.camY) * wv.scale;
        const float hpFrac = m.alive && m.stats.maxHp > 0
            ? std::clamp(static_cast<float>(m.hp) / m.stats.maxHp, 0.0f, 1.0f) : -1.0f;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(m.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {wv.spriteX(cx, cs.ax), wv.spriteY(cy, cs.ay), cs.w * wv.scale, cs.h * wv.scale},
                                false, m.alive, wv.snapX(cx), wv.snapY(cy), hpFrac, computeEntityColorFilter(m), false, cs.visibleTop, static_cast<int>(m.level)});
            if (!m.alive) drawList.back().dissolve = age / duration;
        } else if (m.alive) {
            r.drawRect({cx - 8.0f * wv.scale, cy - 16.0f * wv.scale, 16.0f * wv.scale, 16.0f * wv.scale}, {198, 56, 48, 255});
        }
    }

    for (int i = 0; i < 3; ++i) {
        // Fallen companions already have a tombstone. Their idle/attack
        // loops would otherwise continue underneath it.
        if (!partyPresent_[i] || (i>0 && (!party_[i].alive || party_[i].hp<=0))) continue;
        const Entity& p = party_[i];
        uint8_t actKind = 0;
        if (p.actorActionTimer > 0.0f) {
            actKind = p.actorActionOverride;
        } else if (p.state == CharState::Dead) {
            actKind = 4;
        } else if (p.state == CharState::SkillCast || p.state == CharState::SkillChannel) {
            actKind = p.activeSkillActId ? static_cast<uint8_t>(p.activeSkillActId) : 2;
        } else if (p.state == CharState::Attack || p.attackAnimTimer > 0.0f) {
            actKind = p.activeSkillActId ? static_cast<uint8_t>(p.activeSkillActId) : 2;
        } else if (p.isMoving) {
            actKind = 1;
        }
        const bool inAtkOrSkill = (p.actorActionTimer > 0.0f || p.state == CharState::Attack || p.state == CharState::SkillCast ||
                                   p.state == CharState::SkillChannel || p.attackAnimTimer > 0.0f);
        uint32_t step = static_cast<uint32_t>(p.animTimer * (inAtkOrSkill ? 14.0f : (p.isMoving ? 9.0f : 4.0f)));
        if (inAtkOrSkill) {
            AnimTypeInfo ai{};
            uint8_t effAct = actKind;
            resolvePartyAnimParams(i, actKind, ai, effAct);
            static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
            const RawSpritePack* ap = sprites_.packById(ai.packId);
            uint32_t fc = (ai.valid && ap) ? ap->animationFrameCount(
                static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[p.facing & 3]), true) : 1u;
            if (fc > 0 && step >= fc) {
                // 1:1 CHAR_Draw @0x7bc8c: return to idle frame when attack/skill completes
                actKind = 0;
                step = 0;
            } else {
                actKind = effAct;
            }
        }
        CachedSprite cs = getPartySprite(r, i, actKind, p.facing, step);
        float cx = (p.pos.x - wv.camX) * wv.scale;
        float cy = (p.pos.y - wv.camY) * wv.scale;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(p.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {wv.spriteX(cx, cs.ax), wv.spriteY(cy, cs.ay), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, wv.snapX(cx), wv.snapY(cy), -1.0f, computeEntityColorFilter(p)});
        } else {
            r.drawRect({cx - 9.0f * wv.scale, cy - 20.0f * wv.scale, 18.0f * wv.scale, 20.0f * wv.scale}, {229, 169, 60, 255});
        }
    }

    if (summonActive_ && summon_.alive) {
        auto sIt = monsterInfoCache_.find(summon_.refId);
        if (sIt == monsterInfoCache_.end()) {
            sIt = monsterInfoCache_.emplace(summon_.refId, db_.monsterStats(summon_.refId)).first;
        }
        const MonsterDataInfo& ms = sIt->second;
        uint8_t actKind = (summon_.attackAnimTimer > 0.0f) ? 2 : (summon_.isMoving ? 1 : 0);
        uint32_t step = static_cast<uint32_t>(summon_.animTimer * (summon_.attackAnimTimer > 0.0f ? 10.0f : 6.0f));
        CachedSprite cs = (ms.displayType == 0 && ms.packIdx == 7)
            ? getEntitySprite(r, 7, ms.animIdx, step, nullptr, ms.paletteId, false, true)
            : getAnimSprite(r, ms.animTypeId, actKind, 0, 0, 0,
                            ms.displayType, ms.displayInfo, summon_.facing, step, ms.paletteId, nullptr);
        float cx = (summon_.pos.x - wv.camX) * wv.scale;
        float cy = (summon_.pos.y - wv.camY) * wv.scale;
        float hpFrac = summon_.stats.maxHp > 0 ? static_cast<float>(summon_.hp) / summon_.stats.maxHp : 0.0f;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(summon_.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {wv.spriteX(cx, cs.ax), wv.spriteY(cy, cs.ay), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, wv.snapX(cx), wv.snapY(cy), hpFrac, computeEntityColorFilter(summon_), false, cs.visibleTop, 0, 0, true});
        } else {
            r.drawRect({cx - 10.0f * wv.scale, cy - 22.0f * wv.scale, 20.0f * wv.scale, 22.0f * wv.scale}, {110, 145, 195, 255});
        }
    }

    // Sort by contact point, behind actors standing on the same row.
    const TextureHandle tUi1Drop = getSheetTex(r, sprites_.ui1Sheet());
    auto drawGroundItem = [&](Vec2 pos, uint16_t item, bool isGold) {
        const float x = wv.snapX((pos.x - wv.camX) * wv.scale);
        const float y = wv.snapY((pos.y - wv.camY) * wv.scale);
        const float size = std::round(16.0f * wv.scale);
        YDrawable drop{};
        drop.sortKey = static_cast<int>(std::lround(pos.y)) * 256 + 1;
        drop.dst = {wv.snapX(x - size * 0.5f), y - size + std::round(2.0f * wv.scale), size, size};
        drop.hasShadow = true;
        drop.shadowCx = x;
        drop.shadowCy = y;
        if (isGold && tUi1Drop) {
            drop.tex = tUi1Drop;
            drop.src = {static_cast<float>(carnia::pile.x), static_cast<float>(carnia::pile.y),
                        static_cast<float>(carnia::pile.w), static_cast<float>(carnia::pile.h)};
            drop.dst = {wv.snapX(x - 8.5f * wv.scale), wv.snapY(y - 10.0f * wv.scale),
                        std::round(17.0f * wv.scale), std::round(11.0f * wv.scale)};
            drop.tint = {255, 255, 255, 255};
        } else {
            drop.lootItemId = item;
        }
        drawList.push_back(drop);
    };
    for (const auto& gd : groundLoot_.drops()) if (gd.active) drawGroundItem(gd.pos, gd.itemId, gd.isGold);
    for (const auto& pickup : questPickups_) if (!pickup.taken) drawGroundItem(pickup.pos, pickup.item, false);
    drawEffects(1);
    const TextureHandle shadowTex = getSheetTex(r, sprites_.shadowSprite());
    std::stable_sort(drawList.begin(), drawList.end(),
                     [](const YDrawable& a, const YDrawable& b) { return a.sortKey < b.sortKey; });
    for (const auto& d : drawList) {
        if (d.hasShadow) {
            if (shadowTex) {
                // 1:1 MAP_DrawLayer @0x09090a: i_ui chunk 154 (16x12, ax=7, ay=6)
                r.drawTexture(shadowTex, {0.0f, 0.0f, 16.0f, 12.0f},
                              {wv.snapX(d.shadowCx - 7.0f * wv.scale), wv.snapY(d.shadowCy - 6.0f * wv.scale),
                               std::round(16.0f * wv.scale), std::round(12.0f * wv.scale)},
                              false, {255, 255, 255, 128});
            } else {
                r.drawRect({d.shadowCx - 7.0f * wv.scale, d.shadowCy + 1.0f * wv.scale, 14.0f * wv.scale, 5.0f * wv.scale}, {0, 0, 0, 100});
            }
        }
        if (d.dissolve >= 0) {
            // Hold the last pose for the impact, then lift fragments of that
            // exact frame. At most 6x6 quads, all sampling the same texture.
            if (d.dissolve < .16f) {
                r.drawTexture(d.tex,d.src,d.dst,false,{255,185,137,255});
                continue;
            }
            const int w=int(d.src.w), h=int(d.src.h);
            const int block=std::max(4,(std::max(w,h)+5)/6);
            const float phase=(d.dissolve-.16f)/.84f;
            for(int y=0;y<h;y+=block) for(int x=0;x<w;x+=block) {
                const unsigned noise=(unsigned(x)*73856093u ^ unsigned(y)*19349663u)*2654435761u;
                const float delay=.25f*y/h+.17f*((noise>>8)&15)/15;
                const float t=std::max(0.f,(phase-delay)/(1.f-delay));
                const float dx=std::round((int((noise>>16)%13)-6)*t);
                const float dy=std::round((7+int((noise>>24)%12))*t*t);
                const float bw=float(std::min(block,w-x)),bh=float(std::min(block,h-y));
                const Rect dst{d.dst.x+(x+dx)*wv.scale,d.dst.y+(y-dy)*wv.scale,
                               bw*wv.scale,bh*wv.scale};
                r.drawTexture(d.tex,{d.src.x+x,d.src.y+y,bw,bh},dst,false,
                              {255,224,173,static_cast<uint8_t>(255*(1-t)*(1-t))});
            }
            continue;
        }
        if (d.lootItemId) drawItemIconScaled(r, d.lootItemId, d.dst);
        else r.drawTexture(d.tex, d.src, d.dst, d.flipH, d.tint, d.additive);
    }
    for (const auto& m : monsters_) {
        if (m.alive && visibleMonster(m) && m.isBoss && BossAi::classify(m.refId) == BossArchetype::DarkDevil && m.bossTetherTargetId != 0) {
            drawBossInternalDarkness(r, m, wv);
        }
    }
    // Draw bars after the depth-sorted sprites so nearby props cannot hide them.
    for (const auto& d : drawList) {
        if (d.hpFrac >= 0.0f) {
            const float barY = wv.snapY(d.dst.y + d.visibleTop * wv.scale) - 5.0f;
            r.drawRect({d.shadowCx - 9.0f * wv.scale, barY, 18.0f * wv.scale, 3.0f}, {20, 17, 15, 200});
            r.drawRect({d.shadowCx - 9.0f * wv.scale, barY, 18.0f * wv.scale * d.hpFrac, 3.0f},
                       d.isFriendly ? Color{80, 220, 150, 255} : Color{255, 90, 80, 255});
        }
    }

    // Only monster draw records carry a level. Stack nearby labels above
    // one another without moving the HP bars or labelling summons in combat.
    if (mode_ == AppMode::Gameplay) {
        auto& labels = monsterLabelScratch_;
        labels.clear();
        char lvlBuf[16];
        for (const auto& d : drawList) {
            if (d.mobLevel <= 0 || d.hpFrac <= 0 || d.shadowCx < 0 || d.shadowCx >= vp_.logicalW) continue;
            const float bar = wv.snapY(d.dst.y + d.visibleTop * wv.scale) - 5;
            if (bar < 13 || bar >= vp_.logicalH) continue;
            const int len = std::snprintf(lvlBuf, sizeof(lvlBuf), "Lv.%d", d.mobLevel);
            const float w = 6.0f * static_cast<float>(len) + 6.0f;
            Rect box{std::clamp(d.shadowCx - w/2, 0.0f, std::max(0.0f, vp_.logicalW - w)), bar - 13, w, 12};
            for (int lane = 0; lane < 3 && box.y >= 0; ++lane, box.y -= 13) {
                if (std::any_of(labels.begin(), labels.end(), [&](const Rect& other) {
                    return std::abs(box.y - other.y) < 13 && box.x < other.x + other.w && other.x < box.x + w;
                })) continue;
                labels.push_back(box);
                r.drawRect(box, {27,18,17,222});
                r.drawText(box.x+3, box.y+2, 1, lvlBuf, {255,230,163,255});
                break;
            }
        }
    }

    // Dead mercenary tombstones
    for (const auto& tb : groundLoot_.tombstones()) {
        if (!tb.active || tb.mapId != map_.mapId()) continue;
        const float tx = wv.snapX((tb.pos.x - wv.camX) * wv.scale);
        const float ty = wv.snapY((tb.pos.y - wv.camY) * wv.scale);
        r.drawRect({tx - 6.0f * wv.scale, ty - 10.0f * wv.scale, 12.0f * wv.scale, 12.0f * wv.scale}, {90, 86, 82, 230});
        r.drawBorder({tx - 6.0f * wv.scale, ty - 10.0f * wv.scale, 12.0f * wv.scale, 12.0f * wv.scale}, 1.0f, {210, 200, 185, 255});
    }

    map_.renderOverlayLayers(r, sprites_, vp_);
    map_.renderWeather(r, sprites_, vp_);
    drawClimate(r,wv);
    if (map_.pixelScale()) r.setUniformWorldScale(false);

    if (mapEffectMode_ == 1) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {18, 22, 38, 42});
    }

    // Overhead NPC quest indicators (1:1 CHAR_UpdateInfoState @ 0x7ae30 + infoState 4 i_ui[73])
    // Cached per map/quest/event state hash; skipped entirely during Cutscene.
    if (mode_ != AppMode::Cutscene) {
        uint64_t badgeHash = 14695981039346656037ULL;
        auto hmix = [&](uint64_t v) { badgeHash ^= v; badgeHash *= 1099511628211ULL; };
        hmix(static_cast<uint64_t>(map_.mapId()));
        hmix(static_cast<uint64_t>(npcs_.size()));
        hmix(static_cast<uint64_t>(quests_.active.size()));
        hmix(static_cast<uint64_t>(quests_.completed.size()));
        hmix(static_cast<uint64_t>(events_.completedEvents.size()));
        for (const auto& aq : quests_.active) {
            hmix(aq.questId);
            hmix(aq.complete);
            hmix(aq.progress);
            for (int k = 0; k < 4; ++k) hmix(aq.objProgress[k]);
        }
        if (badgeHash != cachedNpcBadgeStateHash_) {
            cachedNpcBadgeStateHash_ = badgeHash;
            cachedNpcQuestBadge_.clear();
            auto getQs = [this](uint16_t q) { return quests_.questState(q); };
            for (const auto& n : npcs_) {
                if (!n.alive || cachedNpcQuestBadge_.count(n.refId) > 0) continue;
                bool hasTurnIn = false;
                bool hasInProgress = false;
                bool isObjChangeTarget = (quests_.objectChange(n.refId, false, db_) != nullptr);
                for (const auto& aq : quests_.active) {
                    QuestMetaInfo meta = db_.questMeta(aq.questId);
                    if (meta.endNpcId == static_cast<int16_t>(n.refId)) {
                        if (quests_.canTurnIn(aq.questId) || meta.completeType == 0) {
                            hasTurnIn = true;
                            break;
                        }
                        hasInProgress = true;
                    }
                }
                uint8_t code = 0;
                if (hasTurnIn) code = 2;                                // infoState 5 (gold ?)
                else if (db_.hasQuestOfferedByNpc(n.refId, getQs)) code = 1; // infoState 3 (gold !)
                else if (isObjChangeTarget) code = 4;                   // infoState 4 (i_ui[73] interact/capture)
                else if (hasInProgress) code = 3;                       // infoState 2 (silver ?)
                cachedNpcQuestBadge_[n.refId] = code;
            }
        }
        for (const auto& n : npcs_) {
            if (!n.alive) continue;
            auto bit = cachedNpcQuestBadge_.find(n.refId);
            uint8_t code = (bit != cachedNpcQuestBadge_.end()) ? bit->second : 0;
            if (code == 0) continue;
            // 1:1 CHARSYSTEM_GetInfoStateFromQuest @ 0x0849cc + UI_GetInfoStateSpriteID @ 0x0a76c8
            const uint8_t infoState = (code == 1) ? 3u : ((code == 2) ? 5u : ((code == 4) ? 4u : 2u));
            const int sprId = SpritePack::infoStateSpriteId(infoState);
            float nx = wv.snapX((n.pos.x - wv.camX) * wv.scale);
            CachedSprite bcs = (sprId >= 0) ? getEntitySprite(r, 19, static_cast<uint16_t>(sprId), 0, nullptr, -1, false, false) : CachedSprite{};
            const int headH = std::max(db_.faceOffsetForChar(2, n.refId, 0) + 20,
                                       static_cast<int>(n.lastSpriteAnchorY) + 14);
            float ny = wv.snapY((n.pos.y - wv.camY) * wv.scale - headH * wv.scale +
                                  std::sin(animTime_ * 4.5f) * 2.0f * wv.scale);
            if (bcs.tex && bcs.w > 0 && bcs.h > 0) {
                r.drawTexture(bcs.tex, {0.0f, 0.0f, static_cast<float>(bcs.w), static_cast<float>(bcs.h)},
                              {wv.snapX(nx - bcs.ax * wv.scale), wv.snapY(ny - bcs.ay * wv.scale),
                               wv.snapX(bcs.w * wv.scale), wv.snapY(bcs.h * wv.scale)},
                              false, {255, 255, 255, 255}, bcs.additive);
            } else {
                const char* glyph = (code == 1) ? "!" : "?";
                Color glyphCol = (code == 3) ? Color{195, 205, 215, 255} : Color{255, 215, 64, 255};
                r.drawRect({nx - 5.0f * wv.scale, ny - 1.0f * wv.scale, 10.0f * wv.scale, 12.0f * wv.scale}, {18, 14, 12, 210});
                const int gScale = std::max(1, static_cast<int>(std::lround(wv.scale)));
                r.drawText(nx - 3.0f * static_cast<float>(gScale), ny, gScale, glyph, glyphCol);
            }
        }
    }

    if (phoneUi_ && mode_==AppMode::Gameplay && !events_.active && !eventCombatActive_)
        drawQuestGuide(r,wv);

    // Active projectiles (1:1 ACTTRANSSYSTEM_Draw @0x70ed4: rotated i_ui sprites + animated effects)
    for (const auto& pr : projectilePool_) {
        if (!pr.active || (phoneUi_ && mode_==AppMode::Cutscene)) continue;
        const float px = wv.snapX((pr.pos.x - wv.camX) * wv.scale);
        const float py = wv.snapY((pr.pos.y - wv.camY) * wv.scale);
        const float scale = wv.scale * rangedVisualScale(pr.actId, pr.isSkill);
        bool drew = false;
        if ((pr.transmitFlags & 0x01u) != 0u && pr.transmitVisualId > 0) {
            const CachedSprite cs = getEntitySprite(r, 19, pr.transmitVisualId, 0, nullptr, -1, false, false);
            if (cs.tex && cs.w > 0 && cs.h > 0) {
                const float angle = std::atan2(pr.vel.y, pr.vel.x);
                const bool glow = ((pr.transmitFlags & 0x04u) != 0u) || cs.additive;
                r.drawTextureRotated(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                     px, py, cs.w * scale, cs.h * scale, angle, {255, 255, 255, 245}, glow);
                drew = true;
            }
        } else {
            const int16_t visFx = (pr.transmitVisualId > 0) ? static_cast<int16_t>(pr.transmitVisualId) : pr.effectId;
            if (visFx >= 0) {
                const EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(visFx));
                if (ei.valid) {
                    const uint8_t pk = static_cast<uint8_t>(std::max<int8_t>(0, ei.packId));
                    const uint32_t fc = std::max(1u, sprites_.effectFrameCount(ei.animChunkIdx, pk));
                    const uint32_t step = static_cast<uint32_t>(pr.age * 14.0f) % fc;
                    const CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + pk), ei.animChunkIdx, step, nullptr, -1, pr.flipH, true);
                    if (cs.tex && cs.w > 0 && cs.h > 0) {
                        const bool add = cs.additive;
                        r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                      {wv.snapX(px - cs.ax * scale), wv.snapY(py - cs.ay * scale),
                                       cs.w * scale, cs.h * scale}, false, {255, 255, 255, 240}, add);
                        drew = true;
                    }
                }
            }
        }
        if (!drew) {
            r.drawRect({px - 3.0f * scale, py - 2.0f * scale, 6.0f * scale, 4.0f * scale},
                       pr.isSkill ? Color{140, 220, 255, 255} : Color{255, 225, 120, 255});
        }
    }

    // Top-layer VFX (EFFECTINFOBASE layer 3) + ongoing buff/state auras
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i]) drawEntityOngoingAuras(r, party_[i], wv, false);
    }
    if (summonActive_ && summon_.alive) drawEntityOngoingAuras(r, summon_, wv, false);
    for (const auto& m : monsters_) {
        if (m.alive && visibleMonster(m)) drawEntityOngoingAuras(r, m, wv, false);
    }
    drawEffects(2);
    drawEffects(3);

    // 1:1 EFFECTDAMAGE_Draw @0x8608c + i_imgfont.dat.jpg (SY=104, BY=84, SR=94)
    for (const auto& pf : floatPool_) {
        if (!pf.active) continue;
        const auto& fn = pf.fn;
        const float fx = wv.snapX((fn.pos.x - wv.camX) * wv.scale);
        const float fy = wv.snapY((fn.pos.y - wv.camY) * wv.scale);
        const float frac = (fn.maxTtl > 0.01f) ? (fn.ttl / fn.maxTtl) : 1.0f;
        const uint8_t alpha = (frac < 0.30f) ? static_cast<uint8_t>(std::clamp(255.0f * (frac / 0.30f), 0.0f, 255.0f)) : 255u;

        if (fn.outcome == CombatOutcome::WeaponBlock || fn.evade ||
            (fn.outcome == CombatOutcome::ShieldBlock && fn.value <= 0)) {
            const char* txt = (fn.outcome == CombatOutcome::WeaponBlock) ? "BLOCK"
                            : (fn.outcome == CombatOutcome::ShieldBlock) ? "GUARD"
                            : (fn.outcome == CombatOutcome::Evade || fn.outcome == CombatOutcome::PerfectEvade) ? "EVADE"
                            : "MISS";
            const Color col = (fn.outcome == CombatOutcome::WeaponBlock || fn.outcome == CombatOutcome::ShieldBlock)
                ? Color{220, 210, 145, alpha} : Color{150, 225, 255, alpha};
            r.drawText(std::round(fx - 3.0f * static_cast<float>(std::strlen(txt))), fy, 1, txt, col);
            continue;
        }

        const int style = fn.isPartyHit ? 2 : (fn.crit ? 1 : 0);
        int digits[10]{};
        int dCnt = 0;
        int v = std::abs(fn.value);
        if (v == 0) {
            digits[dCnt++] = 0;
        } else {
            while (v > 0 && dCnt < 10) { digits[dCnt++] = v % 10; v /= 10; }
        }
        bool canUseImgFont = true;
        const float dScale = std::max(0.85f, wv.scale * (fn.crit ? 1.0f : 0.9f));
        float totalW = 0.0f;
        CachedSprite ds[10]{};
        for (int i = dCnt - 1; i >= 0; --i) {
            ds[i] = getCombatDigitSprite(r, digits[i], style);
            if (!ds[i].tex || ds[i].w <= 0) { canUseImgFont = false; break; }
            totalW += static_cast<float>(ds[i].w) * dScale;
        }
        if (canUseImgFont) {
            const Color tint = fn.heal ? Color{110, 255, 130, alpha} : Color{255, 255, 255, alpha};
            float cx = std::round(fx - totalW * 0.5f);
            for (int i = dCnt - 1; i >= 0; --i) {
                const float dw = static_cast<float>(ds[i].w) * dScale;
                const float dh = static_cast<float>(ds[i].h) * dScale;
                r.drawTexture(ds[i].tex, {0.0f, 0.0f, static_cast<float>(ds[i].w), static_cast<float>(ds[i].h)},
                              {cx, fy, dw, dh}, false, tint, false);
                cx += dw;
            }
        } else {
            const Color col = fn.heal ? Color{110, 240, 130, alpha}
                            : (fn.crit ? Color{255, 215, 70, alpha} : Color{255, 255, 255, alpha});
            const std::string vs = std::to_string(fn.value);
            r.drawText(std::round(fx - 3.0f * static_cast<float>(vs.size())), fy, 1, vs, col);
        }
    }

    if (mode_ == AppMode::Gameplay || (mode_ == AppMode::Cutscene && events_.dialogText.empty()))
        drawNotifications(r);
    if (fadeAlpha_ > 0.02f) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)},
                   {10, 8, 7, static_cast<uint8_t>(std::clamp(fadeAlpha_ * 255.0f, 0.0f, 255.0f))});
    }
    if (flashAlpha_ > 0.02f) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)},
                   {flashColor_.r, flashColor_.g, flashColor_.b,
                    static_cast<uint8_t>(std::clamp(flashAlpha_ * 255.0f, 0.0f, 255.0f))});
    }

    if (mode_ == AppMode::WorldMap) {
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        r.drawRect({0.0f, 0.0f, vw, vh}, {14, 11, 9, 238});
        const TextureHandle wmTex = getSheetTex(r, sprites_.worldMap());
        const TextureHandle wmFocusTex = getSheetTex(r, sprites_.worldMapFocusSheet());
        const int curMapId = map_.mapId();
        if (wmTex && sprites_.worldMap().valid()) {
            const float mw = static_cast<float>(sprites_.worldMap().width);
            const float mh = static_cast<float>(sprites_.worldMap().height);
            const float sc = std::min((vw - 24.0f) / std::max(1.0f, mw), (vh - (phoneUi_ ? 70.0f : 54.0f)) / std::max(1.0f, mh));
            const float dw = std::round(mw * sc);
            const float dh = std::round(mh * sc);
            const float dx = std::floor((vw - dw) * 0.5f);
            const float dy = std::floor(24.0f + (vh - (phoneUi_ ? 64.0f : 50.0f) - dh) * 0.5f);
            r.drawBorder({dx - 2.0f, dy - 2.0f, dw + 4.0f, dh + 4.0f}, 1.5f, {212, 168, 76, 255});
            r.drawTexture(wmTex, {0.0f, 0.0f, mw, mh}, {dx, dy, dw, dh}, false, {255, 255, 255, 255});

            // 1:1 GAMESTATE_DrawWorldMap @0x66d99: pulsing region highlight from worldmap_focus.png (neutral tint, no yellow glare)
            const PngiRecord* focRect = sprites_.worldMapFocusRect(static_cast<size_t>(worldMapFocusNode_));
            if (wmFocusTex && focRect && focRect->w > 0 && focRect->h > 0) {
                const uint8_t alpha = static_cast<uint8_t>(175 + static_cast<int>(40.0f * (0.5f + 0.5f * std::sin(animTime_ * 5.0f))));
                r.drawTexture(wmFocusTex,
                              {static_cast<float>(focRect->x), static_cast<float>(focRect->y),
                               static_cast<float>(focRect->w), static_cast<float>(focRect->h)},
                              {std::round(dx + static_cast<float>(focRect->anchorX) * sc),
                               std::round(dy + static_cast<float>(focRect->anchorY) * sc),
                               std::round(static_cast<float>(focRect->w) * sc),
                               std::round(static_cast<float>(focRect->h) * sc)},
                              false, {255, 255, 255, alpha}, false);
            }

            const size_t nCnt = db_.worldMapNodeCount();
            for (size_t i = 0; i < nCnt; ++i) {
                const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(i));
                const PngiRecord* nr = sprites_.worldMapFocusRect(i);
                const float rawX = (nr && nr->w > 0) ? (static_cast<float>(nr->anchorX) + static_cast<float>(nr->w) * 0.5f)
                                                     : static_cast<float>(node.x);
                const float rawY = (nr && nr->h > 0) ? (static_cast<float>(nr->anchorY) + static_cast<float>(nr->h) * 0.5f)
                                                     : static_cast<float>(node.y);
                const float nx = std::round(dx + std::clamp(rawX, 8.0f, mw - 8.0f) * sc);
                const float ny = std::round(dy + std::clamp(rawY, 8.0f, mh - 8.0f) * sc);
                const bool sel = (static_cast<int>(i) == worldMapFocusNode_);
                const bool vis = isMapVisited(node.targetMapId) && storyAllowsTravel(node.targetMapId);
                const bool isHere = (node.targetMapId == curMapId);
                if (isHere) {
                    r.drawBorder({nx - 5.0f, ny - 5.0f, 10.0f, 10.0f}, 1.5f, {110, 245, 160, 255});
                } else if (sel) {
                    r.drawBorder({nx - 6.0f, ny - 6.0f, 12.0f, 12.0f}, 1.5f, {255, 224, 96, 255});
                }
                const float ds = sel ? 6.0f : (vis ? 4.0f : 3.0f);
                const Color col = sel ? Color{255, 215, 70, 255}
                                : (isHere ? Color{80, 240, 140, 255}
                                : (vis ? Color{110, 210, 130, 235} : Color{118, 98, 82, 190}));
                r.drawRect({nx - ds * 0.5f, ny - ds * 0.5f, ds, ds}, col);
            }
        }
        r.drawRect({0.0f, 0.0f, vw, 22.0f}, {28, 22, 18, 242});
        r.drawBorder({0.0f, 0.0f, vw, 22.0f}, 1.0f, {212, 168, 76, 220});
        r.drawText(12.0f, 6.0f, 1, "WORLD MAP", {229, 169, 60, 255});
        const char* wmLegend = (vw < 340.0f) ? "Grn:Open Gry:Lock" : "Green:Open  Gray:Lock";
        const float wmLegX = std::max(80.0f, vw - 6.0f * static_cast<float>(std::strlen(wmLegend)) - 8.0f);
        r.drawText(wmLegX, 6.0f, 1, wmLegend, {196, 181, 155, 255});
        const WorldMapNodeInfo foc = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
        const std::string title = foc.name.empty() ? ("Region " + std::to_string(worldMapFocusNode_)) : foc.name;
        const bool isHere = (foc.targetMapId == curMapId);
        const bool canWarp = canWorldMapWarp(foc.targetMapId);
        if (phoneUi_) {
            phoneInset(r,{0,vh-38,vw,38});
            r.drawText(14,vh-23,1,title.substr(0,size_t(std::max(1.f,(vw-218)/6))),warmText);
            phoneButton(r,{vw-188,vh-32,87,27},isHere?"Here":canWarp?"Travel":"Locked",canWarp,canWarp);
            phoneButton(r,{vw-94,vh-32,82,27},"Close");
        } else {
            r.drawRect({0.0f, vh - 24.0f, vw, 24.0f}, {28, 22, 18, 242});
            r.drawBorder({0.0f, vh - 24.0f, vw, 24.0f}, 1.0f, {212, 168, 76, 220});
            r.drawText(12.0f, vh - 17.0f, 1, title.substr(0, static_cast<size_t>(std::max(0, static_cast<int>(vw) - 166) / 6)), {245, 236, 216, 255});
            r.drawRect({vw - 148.0f, vh - 21.0f, 70.0f, 18.0f}, canWarp ? Color{78, 58, 34, 255} : Color{36, 30, 26, 255});
            r.drawBorder({vw - 148.0f, vh - 21.0f, 70.0f, 18.0f}, 1.0f, canWarp ? Color{229, 169, 60, 255} : Color{96, 84, 72, 255});
            r.drawText(vw - 138.0f, vh - 16.0f, 1, isHere ? "HERE" : (canWarp ? (vp_.showControllerHints ? "A: WARP" : "WARP") : "LOCKED"), canWarp ? Color{255, 228, 136, 255} : Color{160, 146, 130, 255});
            r.drawRect({vw - 72.0f, vh - 21.0f, 64.0f, 18.0f}, {56, 38, 34, 255});
            r.drawBorder({vw - 72.0f, vh - 21.0f, 64.0f, 18.0f}, 1.0f, {168, 140, 108, 255});
            r.drawText(vw - 64.0f, vh - 16.0f, 1, vp_.showControllerHints ? "B: CLOSE" : "CLOSE", {245, 236, 216, 255});
        }
        drawNotifications(r);
        return;
    }
    if (mode_ == AppMode::Shop) {
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * sc, oy + y * sc, w * sc, h * sc};
        };
        r.drawRect({0.0f, 0.0f, vw, vh}, {8, 6, 5, 165});
        const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
        const auto shopFrame=getSheetTex(r,sprites_.ui2Sheet());
        if (phoneUi_) phonePanel(r,R(36,16,408,286));
        else ironPanel(r,R(36,16,408,286),true);
        const bool isStor = shop_.isStorageMode();
        const int tab = shop_.tabMode();
        const std::string hdr = isStor
            ? ("STORAGE  Bag:" + std::to_string(inventory_.bag.size()) + "/80  Box:" + std::to_string(inventory_.storage.size()) + "/40")
            : db_.npcName(shop_.npcId()).substr(0, 24);
        auto frame = [&](Rect b,bool active) {
            if(phoneUi_) phoneButton(r,b,"",active);
            else ironPanel(r,b,false,active);
        };
        const auto sign=getSheetTex(r,sprites_.questSheet());
        if(sign) r.drawTexture(sign,{142,428,39,39},R(48,22,22,22),false,{255,255,255,255});
        auto plank=R(71,20,isStor?353:231,25);
        if(phoneUi_) phoneInset(r,plank);
        else if(shopFrame) r.drawTexture(shopFrame,{155,79,147,26},plank,false,{255,255,255,255});
        else ironPanel(r,plank,false);
        centerLabel(r,plank,hdr,warmText);
        if(!isStor) {
            if (phoneUi_) phoneInset(r,R(305,22,125,22)); else ironPanel(r,R(305,22,125,22),false);
            if(tUi1) r.drawTexture(tUi1,{3,36,17,11},R(310,27,17,11),false,{255,255,255,255});
            centerLabel(r,R(329,22,98,22),std::to_string(inventory_.gold)+" G",brightGold);
        }

        // Visual Tab Strip
        const int tabCount = isStor ? 2 : 3;
        static const char* kShopTabs[3] = {"BUY", "SELL", "INVESTIGATE"};
        static const char* kStorTabs[2] = {"DEPOSIT", "WITHDRAW"};
        const float tabW = isStor ? 184.0f : 122.0f;
        for (int t = 0; t < tabCount; ++t) {
            const float tx = 50.0f + static_cast<float>(t) * (tabW + 6.0f);
            const bool active = (tab == t);
            frame(R(tx, 46, tabW, 19), active);
            const std::string caption = isStor ? kStorTabs[t] : kShopTabs[t];
            r.drawText(std::round(ox + (tx + tabW / 2) * sc - 3 * caption.size()),
                       std::round(oy + 55 * sc - 4), 1, caption,
                       active ? Color{255,231,154,255} : Color{246,229,202,255});
        }

        const int total = isStor
            ? (tab == 0 ? static_cast<int>(inventory_.bag.size()) : static_cast<int>(inventory_.storage.size()))
            : (tab == 0 ? static_cast<int>(shop_.catalogCount()) : static_cast<int>(inventory_.bag.size()));
        const int start = std::max(0, shop_.cursor() - 4);
        const int end = std::min(total, start + 6);

        ItemStack selStack{};
        bool hasSel = false;
        if (total == 0) {
            const char* emptyMsg = isStor
                ? (tab == 0 ? "Your bag is empty." : "Storage box is empty.")
                : (tab == 0 ? "No goods available." : "No items in bag.");
            r.drawText(ox + 168.0f * sc, oy + 128.0f * sc, 1, emptyMsg, mutedText);
        } else {
            for (int i = start; i < end; ++i) {
                const float iy = 72.0f + static_cast<float>(i - start) * 26.0f;
                const bool sel = (i == shop_.cursor());
                if (phoneUi_ || sel) frame(R(50, iy - 2, 380, 24), sel);
                else {
                    ironInset(r, R(50, iy - 2, 380, 24), false);
                }
                ItemStack st{};
                std::string rightTxt;
                Color rightCol = sel ? brightGold : mutedText;
                if (isStor) {
                    st = (tab == 0) ? inventory_.bag[static_cast<size_t>(i)] : inventory_.storage[static_cast<size_t>(i)];
                    rightTxt = "x" + std::to_string(st.count);
                } else if (tab == 0) {
                    const auto& cs = shop_.catalogSlot(static_cast<size_t>(i));
                    st.itemId = cs.itemId;
                    st.count = 1;
                    rightTxt = std::to_string(cs.buyPrice) + "G";
                } else if (tab == 1) {
                    st = inventory_.bag[static_cast<size_t>(i)];
                    rightTxt = std::to_string(db_.itemSellPrice(st.itemId, st.optionCount, st.enchantLevel,
                                                                st.hasCustomRoll() ? st.grade : 2u)) + "G";
                } else {
                    st = inventory_.bag[static_cast<size_t>(i)];
                    if (st.itemId == 34u) {
                        rightTxt = std::to_string(ShopSession::kRepairFlatPrice) + "G APPRAISE";
                    } else if (db_.isQuestItem(st.itemId)) rightTxt="Quest Item";
                    else if(db_.isMercenarySoulItem(st.itemId)) rightTxt="Seal";
                    else if(db_.isRecipeBookItem(st.itemId) || db_.isSkillBookItem(st.itemId)) rightTxt="Book";
                    else if(db_.itemEquipSlot(st.itemId)>=0 && db_.itemEquipSlot(st.itemId)<8)
                        rightTxt="Enchant +"+std::to_string(st.enchantLevel);
                    else if(db_.itemRecoverInfo(st.itemId).type) rightTxt="Consumable";
                    else if(st.itemId==kResurrectionScrollItemId) rightTxt="Scroll";
                    else rightTxt="Item";
                }
                if (sel) { selStack = st; hasSel = true; }
                if (tUi1) {
                    r.drawTexture(tUi1, {sel?464.f:101.f,2,37,34}, R(52,iy-1,24,22), false, {255, 255, 255, 255});
                }
                drawItemIconScaled(r, st.itemId, R(55, iy+1, 18, 18));
                std::string dispNm = !isStor && tab==2 ? db_.itemName(st.itemId) : formatItemDisplayName(st, db_);
                if (!isStor && tab != 0 && st.count > 1) dispNm += " x" + std::to_string(st.count);
                Color nameCol = sel ? Color{255,249,222,255} : itemGradeColor(st.grade);
                r.drawText(ox + 80.0f * sc, oy + (iy + 5.0f) * sc, 1, dispNm.substr(0, std::min<size_t>(28, static_cast<size_t>(245 * sc / 6))), nameCol);
                r.drawText(ox + 423 * sc - 6 * rightTxt.size(), oy + (iy + 5.0f) * sc, 1, rightTxt, rightCol);
            }
        }

        // Inspection & Stat Compare Strip (UI_DrawValueCompareEx @0x64da9)
        r.drawRect(R(50.0f, 232.0f, 380.0f, 30.0f), {42, 32, 24, 235});
        drawMenuFrame(r, shopFrame, R(50.0f, 232.0f, 380.0f, 30.0f), {168, 136, 92, 220});
        if (hasSel && selStack.itemId > 0) {
            const int eqSlot = db_.itemEquipSlot(selStack.itemId);
            std::string insp = formatItemDisplayName(selStack, db_);
            if (db_.isMercenarySoulItem(selStack.itemId)) {
                // A shop catalogue row does not carry a rolled class. Never roll RNG for a preview.
                const int role = selStack.metaBits & 0x7f;
                insp = (db_.isBlessedMercenarySeal(selStack.itemId) ? "Blessed seal" : "Mercenary seal");
                if ((isStor || tab != 0) && role < 6) insp += " / " + db_.className(role);
                insp += "   Wait Room " + std::to_string(mercenaries_.occupiedCount()) +
                        "/" + std::to_string(MercenaryManager::kMaxReserveSlots);
                if (mercenaries_.isWaitRoomFull()) insp += " FULL";
            } else if (eqSlot >= 0 && eqSlot < 8) {
                int nMin = 0, nMax = 0, nd = 0, nmd = 0, oMin = 0, oMax = 0, od = 0, omd = 0;
                const uint8_t ng = selStack.hasCustomRoll() ? selStack.grade : 2u;
                const uint8_t ne = selStack.hasCustomRoll() ? selStack.enchantLevel : 0u;
                db_.itemComputedStats(selStack.itemId, ng, ne, nMin, nMax, nd, nmd);
                uint16_t oid = inventory_.equipped[activePartyIdx_][eqSlot];
                if (oid > 0) {
                    const auto& ost = inventory_.equippedItems[activePartyIdx_][eqSlot];
                    db_.itemComputedStats(oid, ost.hasCustomRoll() ? ost.grade : 2u,
                                          ost.hasCustomRoll() ? ost.enchantLevel : 0u, oMin, oMax, od, omd);
                }
                insp += "  Lv." + std::to_string(db_.itemReqLevel(selStack.itemId));
                if (nMax - oMax != 0) insp += " DMG" + std::string(nMax >= oMax ? "+" : "") + std::to_string(nMax - oMax);
                if (nd - od != 0) insp += " DEF" + std::string(nd >= od ? "+" : "") + std::to_string(nd - od);
                if (nmd - omd != 0) insp += " MDF" + std::string(nmd >= omd ? "+" : "") + std::to_string(nmd - omd);
            }
            if (selStack.optionCount > 0) insp += " [Opt:" + std::to_string(selStack.optionCount) + "]";
            r.drawText(ox + 58.0f * sc, oy + 242.0f * sc, 1, insp.substr(0, static_cast<size_t>(364 * sc / 6)), {245, 236, 216, 255});
        } else {
            r.drawText(ox + 58.0f * sc, oy + 242.0f * sc, 1, "Select an item to inspect.", {196, 181, 155, 255});
        }

        if (vp_.showControllerHints) {
            auto hint=[&](float x,float w,const char* key,const char* action) {
                keycap(r,R(x,267,w,19),key);
                r.drawText(ox+(x+w+3)*sc,oy+272*sc,1,action,mutedText);
            };
            hint(50,44,"L1/R1","Switch Tab");
            hint(167,20,"A",isStor?"Move":tab==2?"Investigate":tab?"Sell":"Buy");
            if(!isStor && tab==2) hint(265,20,"X","Enchant");
            hint(365,20,"B","Close");
        } else {
            if (!isStor && tab == 0) {
                if (hasSel) {
                    const auto& item = shop_.catalogSlot(shop_.cursor());
                    const auto label = "Buy " + std::to_string(item.buyPrice) + "G";
                    const Rect buy = shopBuyButton(ox, oy, sc);
                    if (phoneUi_) phoneButton(r, buy, label, true);
                    else keycap(r, buy, label);
                }
            } else {
                const char* touchHint = isStor ? "Tap item twice to move"
                                      : (tab == 2 ? "Tap item twice to investigate" : "Tap item twice to sell");
                r.drawText(ox + 50.0f * sc, oy + 272.0f * sc, 1, touchHint, mutedText);
            }
            if (!isStor && tab == 2 && hasSel && (db_.itemClassFlags(selStack.itemId) & 0x06u) != 0u) {
                if (phoneUi_) phoneButton(r,R(278,267,80,19),"Enchant",true);
                else keycap(r, R(278, 267, 80, 19), "Enchant");
            }
            if(phoneUi_) phoneButton(r,R(365,267,65,19),"Close");
            else keycap(r, R(365, 267, 65, 19), "Close");
        }
        drawNotifications(r);
        return;
    }
    if (mode_ == AppMode::Mixture) {
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * sc, oy + y * sc, w * sc, h * sc};
        };
        r.drawRect({0.0f, 0.0f, vw, vh}, {8, 6, 5, 165});
        const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
        if (phoneUi_) phonePanel(r,R(36,20,408,280));
        else ironPanel(r, R(36.0f, 20.0f, 408.0f, 280.0f), true);
        r.drawText(ox + 52.0f * sc, oy + 32.0f * sc, 1, "FUSION MACHINE", brightGold);

        const int total = static_cast<int>(mixture_.recipeCount());
        if (total == 0) {
            r.drawText(ox + 150.0f * sc, oy + 126.0f * sc, 1, "No fusion recipes unlocked.", mutedText);
        } else {
            const int start = std::max(0, mixture_.cursor() - 4);
            const int end = std::min(total, start + 6);
            for (int i = start; i < end; ++i) {
                const float iy = 52.0f + static_cast<float>(i - start) * 24.0f;
                const bool sel = (i == mixture_.cursor());
                if (sel) {
                    r.drawRect(R(50.0f, iy - 2.0f, 380.0f, 22.0f), {78, 58, 36, 220});
                    r.drawBorder(R(50.0f, iy - 2.0f, 380.0f, 22.0f), 1.0f, {229, 169, 60, 255});
                }
                if(phoneUi_) phoneButton(r,R(50,iy-2,380,22),"",sel);
                const MixtureRecipeInfo rec = db_.mixtureRecipe(mixture_.recipeIdAt(static_cast<size_t>(i)));
                const bool ok = mixture_.canCraft(i, inventory_, db_);
                if (tUi1) {
                    r.drawTexture(tUi1, {101.0f, 2.0f, 37.0f, 34.0f}, R(54.0f, iy, 18.0f, 18.0f), false, {255, 255, 255, 255});
                }
                drawItemIconScaled(r, rec.resultItemId, R(55.0f, iy + 1.0f, 16.0f, 16.0f));
                r.drawText(ox + 78.0f * sc, oy + (iy + 4.0f) * sc, 1,
                           db_.itemName(rec.resultItemId).substr(0, 26) + (rec.isSpecial ? " [SP]" : ""),
                           sel ? Color{245, 236, 216, 255} : warmText);
                r.drawText(ox + 372.0f * sc, oy + (iy + 4.0f) * sc, 1,
                           ok ? "READY" : "NEED",
                           ok ? (sel ? Color{130, 240, 155, 255} : positiveInk)
                              : (sel ? Color{255, 160, 148, 255} : dangerInk));
            }

            // Bottom 5 Ingredient Sockets
            r.drawRect(R(50.0f, 200.0f, 380.0f, 62.0f), {42, 32, 24, 235});
            r.drawBorder(R(50.0f, 200.0f, 380.0f, 62.0f), 1.0f, {168, 136, 92, 220});
            const MixtureRecipeInfo rec = db_.mixtureRecipe(mixture_.recipeIdAt(static_cast<size_t>(mixture_.cursor())));
            for (int s = 0; s < 5; ++s) {
                const float sx = 58.0f + static_cast<float>(s) * 74.0f;
                const auto& ing = rec.ingredients[static_cast<size_t>(s)];
                r.drawRect(R(sx, 208.0f, 68.0f, 46.0f), {24, 18, 14, 230});
                r.drawBorder(R(sx, 208.0f, 68.0f, 46.0f), 1.0f, {118, 96, 72, 200});
                if (ing.itemId <= 0 || ing.count == 0) {
                    r.drawText(ox + (sx + 20.0f) * sc, oy + 226.0f * sc, 1, "Empty", {162, 146, 124, 255});
                    continue;
                }
                const int have = inventory_.itemCount(static_cast<uint16_t>(ing.itemId));
                const bool enough = (have >= static_cast<int>(ing.count));
                drawItemIconScaled(r, static_cast<uint16_t>(ing.itemId), R(sx + 6.0f, 214.0f, 18.0f, 18.0f),
                                   enough ? Color{255, 255, 255, 255} : Color{165, 145, 135, 195});
                r.drawText(ox + (sx + 28.0f) * sc, oy + 216.0f * sc, 1,
                           std::to_string(have) + "/" + std::to_string(ing.count),
                           enough ? Color{130, 240, 155, 255} : Color{255, 142, 130, 255});
                std::string ingName = db_.itemName(static_cast<uint16_t>(ing.itemId));
                const size_t ingMax = std::max<size_t>(5, static_cast<size_t>(60.0f * sc / 6.0f));
                if (ingName.size() > ingMax) ingName = ingName.substr(0, ingMax);
                r.drawText(ox + (sx + 4.0f) * sc, oy + 238.0f * sc, 1,
                           ingName,
                           {220, 210, 195, 255});
            }
        }
        r.drawRect(R(52.0f, 268.0f, 82.0f, 19.0f), {42, 82, 48, 255});
        r.drawBorder(R(52.0f, 268.0f, 82.0f, 19.0f), 1.0f, {130, 225, 150, 255});
        if(phoneUi_) phoneButton(r,R(52,268,82,19),"",true,mixture_.canCraft(mixture_.cursor(),inventory_,db_));
        centerLabel(r, R(52.0f, 268.0f, 82.0f, 19.0f), vp_.showControllerHints ? "A: CRAFT" : "CRAFT", {245, 236, 216, 255});
        r.drawRect(R(366.0f, 268.0f, 64.0f, 19.0f), {56, 38, 34, 255});
        r.drawBorder(R(366.0f, 268.0f, 64.0f, 19.0f), 1.0f, {168, 140, 108, 255});
        if(phoneUi_) phoneButton(r,R(366,268,64,19),"");
        centerLabel(r, R(366.0f, 268.0f, 64.0f, 19.0f), vp_.showControllerHints ? "B: CLOSE" : "CLOSE", {245, 236, 216, 255});
        drawNotifications(r);
        return;
    }
    if (mode_ == AppMode::GameOver) {
        // 1:1 DrawWipeOutPopupGameOver @ 0x0663b0 / DrawWipeOutPopupResurrection @ 0x066480
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        r.drawRect({0.0f, 0.0f, vw, vh}, {8, 6, 5, 175});
        const float pw = std::round(280.0f * sc);
        const float ph = std::round(136.0f * sc);
        const float px = std::floor((vw - pw) * 0.5f);
        const float py = std::floor((vh - ph) * 0.5f);
        if (phoneUi_) phonePanel(r,{px,py,pw,ph},true);
        else ironPanel(r, {px, py, pw, ph}, true);
        const int scrolls = inventory_.itemCount(kResurrectionScrollItemId);
        const int txtSc = std::max(1, static_cast<int>(std::round(sc * 0.85f)));
        r.drawText(px + 24.0f * sc, py + 16.0f * sc, txtSc, "PARTY WIPED OUT", dangerInk);
        for (int o = 0; o < 2; ++o) {
            const float oy = py + (48.0f + static_cast<float>(o) * 30.0f) * sc;
            const bool sel = (wipeOutCursor_ == o);
            if (phoneUi_) phoneButton(r,{px+18*sc,oy-6*sc,pw-36*sc,22*sc},"",sel,o==0||scrolls>0);
            else if (sel) r.drawRect({px + 18.0f * sc, oy - 4.0f, pw - 36.0f * sc, 22.0f * sc}, {229, 169, 60, 90});
            const std::string lbl = (o == 0) ? "Game Over (Title)" : ("Resurrect (Scroll x" + std::to_string(scrolls) + ")");
            const Color col = (o == 1 && scrolls <= 0) ? Color{140, 130, 120, 200}
                            : (sel ? brightGold : warmText);
            r.drawText(px + 26.0f * sc, oy, txtSc, lbl, col);
        }
        r.drawText(px + 24.0f * sc, py + ph - 20.0f * sc, txtSc, vp_.showControllerHints ? "A: SELECT   B: TITLE" : "Tap option to continue", mutedText);
        drawNotifications(r);
        return;
    }
    if (mode_ == AppMode::Cutscene) {
        if (!events_.choices.empty()) {
            if (!events_.waitingForTimer && !events_.dialogText.empty()) {
                drawStoryDialog(r, wv);
            }
            const auto& popup = dialogChoiceLayout();
            const auto& box = popup.frame;
            drawBubbleFrame(r, box.x, box.y, box.w, box.h, false, 0.0f);
            for (size_t i = 0; i < popup.rows.size(); ++i) {
                const auto& row = popup.rows[i];
                const bool selected = static_cast<int>(i) == events_.selectedChoiceIdx;
                if (phoneUi_) phoneButton(r,row.bounds,"",selected);
                else if (selected) {
                    r.drawRect(row.bounds, {229,169,60,88});
                    r.drawBorder(row.bounds, 1, {176,98,22,255});
                    r.drawText(row.bounds.x + 5, row.bounds.y + row.bounds.h / 2 - 4, 1, ">", {110,69,24,255});
                }
                float y = row.bounds.y + 6;
                for (const auto& line : row.lines) {
                    r.drawText(row.bounds.x + 18, y, 1, line, phoneUi_?warmText:Color{38,24,14,255});
                    y += 12;
                }
            }
            return;
        }
        if (!events_.waitingForTimer && !events_.dialogText.empty()) {
            drawStoryDialog(r, wv);
        }
        return;
    }

    if (mode_ == AppMode::PauseMenu) {
        const float vw = float(vp_.logicalW), vh = float(vp_.logicalH);
        if (phoneTouch()) {
            r.drawRect({0,0,vw,vh},{5,10,17,140});
            r.setMenuScale(phonePauseScale,vw*.5f,vh*.5f);
        }
        renderPauseMenu(r);
        if (phoneTouch()) r.setMenuScale(1.f,vw*.5f,vh*.5f);
        if (upgrade_.member<0 && !pauseMercPickerOpen_ && !pauseConfirmation() && eventTipTimer_ > 0 && !eventTipToast_.empty()) drawNotifications(r);
    }
}

bool GameApp::isOffscreenCall() const {
    if (events_.isDbEvent() && events_.activeSpeakerType == 2 &&
        events_.activeSpeakerId == 45 && !events_.waitingForMove && !events_.dialogText.empty()) return true;
    // m10 command 170 is heard at Lasiel's location. The attack is revealed
    // by the scripted pan at 174. Event 4 uses the normal on-screen Parker.
    return map_.mapId() == 10 && events_.isDbEvent() && events_.activeEventId == 3 &&
           events_.activeSpeakerType == 2 && events_.activeSpeakerId == 62 &&
           !events_.waitingForMove && !events_.dialogText.empty();
}

void GameApp::updateDialogCamera(float dt) {
    if (panRemaining_ > 0.0f) {
        panRemaining_ = std::max(0.0f, panRemaining_ - dt);
        const float p = 1.0f - panRemaining_ / panDuration_;
        const float t = p * p * (3.0f - 2.0f * p);
        map_.updateCamera({panOrigin_.x + (cameraOverridePos_.x - panOrigin_.x) * t,
                           panOrigin_.y + (cameraOverridePos_.y - panOrigin_.y) * t}, vp_, dt);
        return;
    }
    if (isOffscreenCall()) {
        dialogActorType_ = 255;
        return;
    }
    const uint8_t type = events_.waitingForMove ? walkingActorType_ : events_.activeSpeakerType;
    const uint16_t id = events_.waitingForMove ? walkingActorId_ : events_.activeSpeakerId;
    Vec2 target{};
    if ((!events_.waitingForMove && events_.dialogText.empty()) || !findSpeakerWorldPos(type, id, target)) {
        dialogActorType_ = 255;
        map_.updateCamera(cameraOverrideActive_ ? cameraOverridePos_ : party_[activePartyIdx_].pos, vp_, dt);
        return;
    }
    if (events_.isDbEvent() && !events_.waitingForMove &&
        (type == 0 || (type == 2 && id == 283 && prologueBlockActive_))) {
        target = party_[0].pos;
    }
    if (dialogActorType_ != type || dialogActorId_ != id) {
        const WorldView view = map_.computeWorldView(vp_);
        dialogFrom_ = dialogActorType_ == 255
            ? Vec2{view.camX + view.viewW * 0.5f, view.camY + view.viewH * 0.5f}
            : dialogAnchor_;
        dialogActorType_ = type;
        dialogActorId_ = id;
        dialogPan_ = 0.0f;
    }
    dialogPan_ = std::min(1.0f, dialogPan_ + dt / kDialogTransitionSec);
    const float t = dialogPan_ * dialogPan_ * (3.0f - 2.0f * dialogPan_);
    dialogAnchor_ = {dialogFrom_.x + (target.x - dialogFrom_.x) * t,
                     dialogFrom_.y + (target.y - dialogFrom_.y) * t};
    map_.updateCamera(dialogAnchor_, vp_, dt);
}

bool GameApp::findSpeakerWorldPos(uint8_t spkType, uint16_t spkId, Vec2& outPos) const {
    if (spkType == 0 || (spkType == 2 && spkId == 283 && prologueBlockActive_)) {
        outPos = party_[activePartyIdx_].pos;
        return true;
    }
    if (spkType == 2) {
        // One NPC template may have multiple instances. Follow the one
        // near the player instead of the first instance in map order.
        const auto& hero = party_[activePartyIdx_];
        const Entity* nearest = nullptr;
        float best = 0.0f;
        for (const auto& n : npcs_) {
            if (!n.alive || n.refId != spkId) continue;
            if (events_.waitingForMove && n.hasCutsceneMove) { outPos = n.pos; return true; }
            const float dx = n.pos.x - hero.pos.x, dy = n.pos.y - hero.pos.y;
            const float dist = dx * dx + dy * dy;
            if (!nearest || dist < best) { best = dist; nearest = &n; }
        }
        if (nearest) { outPos = nearest->pos; return true; }
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == spkId) { outPos = party_[i].pos; return true; }
        }
    } else if (spkType == 1) {
        for (const auto& m : monsters_) {
            if (m.alive && m.refId == spkId) { outPos = m.pos; return true; }
        }
    }
    return false;
}

// Use identical row geometry for drawing, physical focus and touch.
const GameApp::ChoiceLayout& GameApp::dialogChoiceLayout() const {
    if (choiceWidth_ == vp_.logicalW && choiceHeight_ == vp_.logicalH && choiceLabels_ == events_.choices)
        return choiceLayout_;
    choiceWidth_ = vp_.logicalW;
    choiceHeight_ = vp_.logicalH;
    choiceLabels_ = events_.choices;
    auto& layout = choiceLayout_;
    layout.rows.clear();
    const int columns = std::max(8, (vp_.logicalW - 72) / 6);
    float w = 160, h = 16;
    for (const auto& label : events_.choices) {
        ChoiceRow row;
        row.lines = wrapDialogLines(label, columns, static_cast<int>(label.size()) + 1);
        for (const auto& line : row.lines) w = std::max(w, 40.0f + 6.0f * line.size());
        row.bounds.h = 8 + 12 * std::max<size_t>(1, row.lines.size());
        h += row.bounds.h + 2;
        layout.rows.push_back(std::move(row));
    }
    layout.frame = {std::floor((vp_.logicalW - w) / 2), std::floor((vp_.logicalH - h) * 0.45f), w, h};
    float y = layout.frame.y + 8;
    for (auto& row : layout.rows) {
        row.bounds.x = layout.frame.x + 6;
        row.bounds.w = w - 12;
        row.bounds.y = y;
        y += row.bounds.h + 2;
    }
    return layout;
}

std::vector<std::string> GameApp::wrapDialogLines(const std::string& text, int maxCols, int maxLines) {
    std::vector<std::string> lines;
    if (maxCols < 8) maxCols = 8;
    size_t pos = 0;
    while (pos < text.size() && static_cast<int>(lines.size()) < maxLines) {
        size_t nl = text.find('\n', pos);
        size_t end = (nl != std::string::npos && nl - pos <= static_cast<size_t>(maxCols))
                         ? nl
                         : std::min(text.size(), pos + static_cast<size_t>(maxCols));
        if (end < text.size() && end != nl) {
            size_t sp = text.rfind(' ', end);
            if (sp != std::string::npos && sp > pos) end = sp;
        }
        lines.push_back(text.substr(pos, end - pos));
        pos = end;
        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\n')) ++pos;
    }
    return lines;
}

void GameApp::drawNotifications(IRender2D& r) const {
    const bool hasTip = eventTipTimer_ > 0.0f && !eventTipToast_.empty();
    const LootPickupMsg* latest = nullptr;
    int pickups = 0;
    for (const auto& msg : groundLoot_.messages()) {
        if (!msg.active || msg.ttl <= 0.0f) continue;
        ++pickups;
        if (!latest || latest->ttl <= msg.ttl) latest = &msg;
    }
    if (!hasTip && !latest) return;

    const bool inset = noticeRight_ - noticeLeft_ >= 140.0f;
    const int width = inset ? static_cast<int>(noticeRight_ - noticeLeft_) : vp_.logicalW;
    const float center = inset ? (noticeRight_ + noticeLeft_) * 0.5f : width * 0.5f;
    const int scale = 1;
    const int advance = 6 * scale;
    const int columns = std::clamp((width - 56) / advance, 8, 42);
    auto lines = wrapDialogLines(hasTip ? eventTipToast_ : latest->text, columns, 32);
    if (lines.empty()) return;
    // Long story tips page in place instead of running off the right edge.
    const size_t pages = (lines.size() + 1) / 2;
    const float age = hasTip ? noticeElapsed_ : std::max(0.0f, 2.0f - latest->ttl);
    const float ttl = hasTip ? eventTipTimer_ : latest->ttl;
    const size_t page = std::min(pages - 1, static_cast<size_t>(pages * age / (age + ttl)));
    const size_t first = 2 * page;
    const size_t count = std::min<size_t>(2, lines.size() - first);
    if (!hasTip && pickups > 1) {
        const auto suffix = " +" + std::to_string(pickups - 1);
        auto& lastLine = lines[first + count - 1];
        lastLine = lastLine.substr(0, columns - suffix.size()) + suffix;
    }
    size_t longest = 0;
    for (size_t i = 0; i < count; ++i) longest = std::max(longest, lines[first + i].size());
    const float alpha = std::clamp(std::min((age + 0.03f) / 0.16f, ttl / 0.24f), 0.0f, 1.0f);
    const float w = std::min(width - 24.0f, std::max(150.0f, longest * advance + 32.0f));
    const float h = 16.0f + (count * 10 - 2) * scale;
    const float x = std::floor(center - w * 0.5f);
    const float y = mode_ == AppMode::PauseMenu ? 0.0f : std::round(std::max({22.0f, noticeTop_, vp_.logicalH * 0.085f}) - (1.0f - alpha) * 6.0f);
    const auto opacity = [alpha](int a) { return static_cast<uint8_t>(a * alpha); };
    r.drawRect({x + 2, y + 3, w - 4, h}, {0, 0, 0, opacity(95)});
    r.drawRect({x + 2, y + 2, w - 4, h - 4}, {27, 19, 18, opacity(238)});
    drawMenuFrame(r, getSheetTex(r, sprites_.ui2Sheet()), {x, y, w, h},
                  hasTip ? Color{237, 193, 115, opacity(240)} : Color{164, 211, 193, opacity(220)});
    for (size_t i = 0; i < count; ++i) {
        const auto& line = lines[first + i];
        const float tx = std::floor(center - line.size() * advance * 0.5f);
        r.drawText(tx, y + 8 + i * 10 * scale, scale, line, {255, 241, 210, opacity(255)});
    }
}

void GameApp::drawBubbleFrame(IRender2D& r, float bx, float by, float bw, float bh,
                              bool showTail, float tailX, bool tailOnTop) const {
    const Rect b{std::floor(bx),std::floor(by),std::floor(bw),std::floor(bh)};
    r.drawRect(b,parchment);
    r.drawBorder(b,1,paperEdge);
    r.drawBorder(insetRect(b,2),1,{210,190,155,200});
    // Join tail cleanly to top or bottom edge depending on speaker position.
    if (showTail) {
        const float x = std::floor(tailX);
        if (!tailOnTop) {
            const float y = b.y + b.h;
            for (int row = 0; row < 6; ++row) {
                const float hw = static_cast<float>(6 - row);
                r.drawRect({x + 5.0f - hw - 1.0f, y + row, hw * 2.0f + 2.0f, 1.0f}, paperEdge);
                r.drawRect({x + 5.0f - hw, y + row - 1.0f, hw * 2.0f, 1.0f}, parchment);
            }
            r.drawRect({x + 1.0f, y - 3.0f, 8.0f, 3.0f}, parchment);
        } else {
            for (int row = 0; row < 6; ++row) {
                const float hw = static_cast<float>(row + 1);
                r.drawRect({x + 5.0f - hw - 1.0f, b.y - 6.0f + row, hw * 2.0f + 2.0f, 1.0f}, paperEdge);
                r.drawRect({x + 5.0f - hw, b.y - 5.0f + row, hw * 2.0f, 1.0f}, parchment);
            }
            r.drawRect({x + 1.0f, b.y, 8.0f, 3.0f}, parchment);
        }
    }
}

void GameApp::drawStoryDialog(IRender2D& r, const WorldView& wv) const {
    const float width = float(vp_.logicalW), height = float(vp_.logicalH);
    const auto& text = events_.dialogText;
    const bool story = events_.isDbEvent();
    const size_t visible = story ? events_.visibleDialogBytes() : text.size();
    const auto markedAt = [&](size_t i) {
        return story && i < events_.dialogHighlight.size() && events_.dialogHighlight[i] != 0;
    };
    const bool narration = events_.isCenterNarration;
    const float top = std::max(19.0f, std::ceil(dialogTopInset_) + 4);
    const int portrait = events_.activePortraitIdx;
    const RgbaImage* sheet = nullptr;
    PngiRecord piece{};
    const auto texture = !narration && portrait >= 0 && width >= 320 &&
        sprites_.getMiniPortraitSlice(portrait, sheet, piece) && sheet
        ? getSheetTex(r, *sheet) : TextureHandle{};
    const float portraitSide = width >= 400 ? (text.size() > 36 ? 44.0f : 34.0f) : 26.0f;
    const float inset = texture ? portraitSide + 8 : 0;
    const float maxBubbleW = std::min(width - 24.0f, 340.0f);
    const int maxColumns = std::max(1,int((maxBubbleW - (narration ? 24 : 28+inset))/6));
    // Keep short exchanges compact and long pages capped at a tidy 340px width on ultrawide Android.
    const size_t cols = size_t(!narration && text.size() <= 72 ? std::min(38,maxColumns) : maxColumns);
    // Ranges refer to the VM's original bytes. A narrower viewport must not
    // advance the VM, restart the reveal timer or displace highlight flags.
    auto& layout = speechLayout_;
    if (layout.columns != cols || layout.text != text || layout.speaker != events_.speaker) {
        layout.columns = cols;
        layout.text = text;
        layout.speaker = events_.speaker;
        layout.name = foldLatin1Utf8ToAscii(layout.speaker);
        layout.longest = std::min(cols, layout.name.size());
        layout.run.reserve(cols);
        layout.lines.clear();
        for (size_t first = 0; first < text.size();) {
            const size_t nl = std::min(text.size(), text.find('\n', first));
            size_t end = std::min(nl, first + cols);
            if (end < nl) {
                const size_t space = text.rfind(' ', end);
                if (space != std::string::npos && space > first) {
                    end = space;
                    // Balance the last pair of lines without moving an explicit break.
                    if (nl-end <= cols && nl-end < (end-first)/2) {
                        const size_t middle = first + (nl-first)/2;
                        const size_t left = text.rfind(' ',middle);
                        const size_t right = text.find(' ',middle);
                        if (right < end) end = right;
                        if (left != std::string::npos && left > first && nl-left-1 <= cols &&
                            end >= middle && middle-left <= end-middle) end = left;
                    }
                }
            }
            layout.lines.push_back({first, end});
            layout.longest = std::max(layout.longest, end - first);
            first = end;
            if (first < text.size() && (text[first] == '\n' || text[first] == ' ')) ++first;
        }
    }
    const auto& name = layout.name;
    const size_t nameRows = (name.size() + cols - 1) / cols;
    const float rows = static_cast<float>(layout.lines.size());
    float lineStep = 13;
    float x = 0, y = 0;
    float nextX = std::floor(width / 2), nextY = 0;
    const float fade = story ? std::clamp(events_.pageSeconds / 0.22f,0.0f,1.0f) : 1.0f;
    const auto alpha = static_cast<uint8_t>(narration ? fade*255 : 255);
    const int size = 1; // Consistent dialog typography across narration and speech bubbles.
    if (narration) {
        lineStep = 13.0f;
        const float panelH = rows*lineStep+62;
        const float panelY = std::clamp(std::floor(height*0.44f-panelH/2),top,std::max(top,height-panelH-6));
        const float edge = std::floor(width/8);
        r.drawRect({edge,panelY,width-2*edge,panelH},{18,14,11,uint8_t(fade*240)});
        for (int i = 0; i < 12; ++i) {
            const float a = std::floor(edge*i/12), b = std::floor(edge*(i+1)/12);
            const Color shade{18,14,11,uint8_t(fade*(i+1)*20)};
            r.drawRect({a,panelY,b-a,panelH},shade);
            r.drawRect({width-b,panelY,b-a,panelH},shade);
        }
        divider(r,nextX,panelY+13,std::floor(width*0.41f),alpha);
        divider(r,nextX,panelY+panelH-13,std::floor(width*0.41f),alpha);
        y = panelY+26;
        nextY = panelY+panelH-28;
    } else {
        const float bw = std::min(maxBubbleW,std::max(112.0f,28+inset+6.0f*layout.longest));
        const float head = std::ceil(40*wv.scale);
        const float tabH = nameRows ? 4+10*nameRows : 0;
        const float pad = std::max(8.0f,tabH-2);
        lineStep = 13.0f;
        const float content = std::max(texture ? portraitSide : 0.0f,rows*lineStep);
        const float bh = pad+content+10;
        Vec2 speaker{};
        const bool found = !isOffscreenCall() &&
            findSpeakerWorldPos(events_.activeSpeakerType, events_.activeSpeakerId, speaker);
        if (story && (events_.activeSpeakerType == 0 ||
            (events_.activeSpeakerType == 2 && events_.activeSpeakerId == 283 && prologueBlockActive_)))
            speaker = party_[0].pos;
        if (!story && dialogActorType_ == events_.activeSpeakerType && dialogActorId_ == events_.activeSpeakerId)
            speaker = dialogAnchor_;
        const float sx = std::round((speaker.x - wv.camX) * wv.scale);
        const float sy = std::round((speaker.y - wv.camY) * wv.scale);
        const bool onScreen = found && sx >= 0 && sx < width && sy >= 0 && sy < height;
        const float above = sy - head - bh - 10.0f;
        const float below = sy + 14.0f;
        const bool fitsAbove = onScreen && above >= top + 4.0f;
        const bool fitsBelow = onScreen && !fitsAbove && (below + bh <= height - 8.0f);
        const bool tail = (fitsAbove || fitsBelow) && sx >= 24.0f && sx <= width - 24.0f;
        const bool tailOnTop = fitsBelow && !fitsAbove;
        const float bx = std::clamp((onScreen ? sx : std::floor(width * 0.5f)) - std::floor(bw * 0.5f),
                                    12.0f, std::max(12.0f, width - bw - 12.0f));
        const float by = fitsAbove ? above : (fitsBelow ? below : std::clamp(height - bh - 10.0f, top + 4.0f, std::max(top + 4.0f, height - bh - 8.0f)));
        drawBubbleFrame(r, bx, by, bw, bh, tail, std::clamp(sx - 5.0f, bx + 12.0f, bx + bw - 22.0f), tailOnTop);
        if (texture && piece.w && piece.h) {
            const float fit = std::min(portraitSide/piece.w,portraitSide/piece.h);
            const float pw = std::round(piece.w*fit), ph = std::round(piece.h*fit);
            const Rect face{bx+10,std::floor(by+(bh-portraitSide)/2),portraitSide,portraitSide};
            r.drawRect(face,parchment);
            r.drawTexture(texture,sourceRect(piece),
                          {face.x+std::floor((face.w-pw)/2),face.y+face.h-ph,pw,ph},false,{255,255,255,255});
            r.drawBorder(insetRect(face,-1),1,brass);
        }
        x = bx+10+inset;
        if (!name.empty()) {
            const Rect tab{x-3,by-5,10+6.0f*std::min(cols,name.size()),tabH};
            r.drawRect(tab,{107,62,18,255});
            r.drawBorder(tab,1,{217,155,38,255});
            for (size_t i = 0; i < name.size(); i += cols) {
                layout.run.assign(name,i,cols);
                r.drawText(tab.x+5,tab.y+3+10*(i/cols),1,layout.run,{255,249,236,255});
            }
        }
        y = std::floor(by+pad+(content-lineStep*rows)/2+2);
        nextX = bx+bw-11;
        nextY = by+bh-11;
    }

    for (const auto& line : layout.lines) {
        const size_t pos = line.begin;
        if (pos >= visible) break;
        const size_t end = line.end;
        const float startX = narration ? std::floor((width - 6.0f * size * (end - pos)) / 2) : x;
        for (size_t j = pos; j < std::min(end, visible); ) {
            const bool marked = markedAt(j);
            size_t k = j + 1;
            while (k < std::min(end, visible) && markedAt(k) == marked) ++k;
            const Color ink = narration
                ? (marked ? Color{255,206,112,alpha} : Color{255,245,218,alpha})
                : (marked ? Color{142,27,22,255} : paperInk);
            layout.run.assign(text,j,k-j);
            r.drawText(startX + 6.0f*size*(j-pos),y,size,layout.run,ink);
            j = k;
        }
        y += lineStep;
    }
    if (visible == text.size()) {
        const Color arrow = narration ? Color{242,194,88,alpha} : bronzeInk;
        for (int row = 0; row < 4; ++row)
            r.drawRect({nextX - 3 + row, nextY + row, 7.0f - 2 * row, 1}, arrow);
    }
}

void GameApp::leaveSystemPage() {
    pauseCursor_ = systemPage_ == SystemPage::Settings ? 2 : 0;
    systemPage_ = SystemPage::Root;
    pauseDetailOpen_ = false;
    playSfxById(0);
}

void GameApp::savePhoneOptions() const {
    if (phoneUi_) std::ofstream(saveDir_+"/phone-options.txt")
        << isAudioMuted() << ' ' << climate_ << ' ' << bgmVolume_ << ' ' << sfxVolume_ << ' ' << hudOpacity_;
}

void GameApp::setHudOpacity(int percent) {
    percent=std::clamp(percent,0,100);
    if (hudOpacity_==percent) return;
    hudOpacity_=percent;
    savePhoneOptions();
}

void GameApp::setSoundLevels(int bgm, int sfx) {
    bgm = std::clamp(bgm, 0, 100);
    sfx = std::clamp(sfx, 0, 100);
    if (bgm == bgmVolume_ && sfx == sfxVolume_) return;
    bgmVolume_ = bgm;
    sfxVolume_ = sfx;
    if (audio_) audio_->setVolume(bgm, sfx);
    soundDirty_ = phoneUi_;
}

void GameApp::commitSoundLevels() {
    if (!soundDirty_) return;
    savePhoneOptions();
    soundDirty_ = false;
}

void GameApp::activateSystemRow() {
    if (pauseCursor_ < 0 || pauseCursor_ >= systemRowCount()) return;
    if (systemPage_ == SystemPage::Slots) {
        executeSystemMenuAction(pauseCursor_);          // Save / Load
    } else if (systemPage_ == SystemPage::Settings) {
        if (phoneTouch() && pauseCursor_==4) {
            setPhonePixelScale(phonePixelScale()==4 ? 5 : 4);
            playSfxById(1);
            return;
        }
        executeSystemMenuAction(2 + pauseCursor_);      // Speed / Display / Language / Audio
    } else if (pauseCursor_ == 1 || pauseCursor_ == 3) {
        executeSystemMenuAction(pauseCursor_ == 1 ? 6 : 7);
    } else {
        systemPage_ = pauseCursor_ == 0 ? SystemPage::Slots : SystemPage::Settings;
        pauseCursor_ = 0;
        playSfxById(0);
    }
}

void GameApp::executeSystemMenuAction(int idx) {
    if(idx==1 && !slotExists(pauseSaveSlot_)) {
        pauseDetailOpen_=false;
        return;
    }
    if (idx == 0 && !canManualSaveSlot(pauseSaveSlot_)) {
        pauseDetailOpen_ = false;
        eventTipToast_ = "Slot 4 is reserved for Auto-Save";
        eventTipTimer_ = 2.0f;
        playSfxById(2);
        return;
    }
    // Keep the selected slot fixed while confirming a destructive transition.
    if (idx == 7 || (idx <= 1 && slotExists(pauseSaveSlot_))) {
        if (!pauseDetailOpen_) {
            pauseDetailOpen_ = true;
            playSfxById(0);
            return;
        }
    }
    pauseDetailOpen_ = false;
    if (idx == 0) {
        if (!canManualSaveSlot(pauseSaveSlot_)) {
            eventTipToast_ = "Slot 4 is reserved for Auto-Save";
            eventTipTimer_ = 2.0f;
            playSfxById(2);
            return;
        }
        bool ok = saveSlot(pauseSaveSlot_);
        eventTipToast_ = legacyExportFailed_ ? "Saved locally. Legacy export failed" : ok ? ("Saved Slot " + std::to_string(pauseSaveSlot_ + 1)) : "Save failed";
        eventTipTimer_ = 2.0f;
        playSfxById(ok && !legacyExportFailed_ ? 1 : 2);
    } else if (idx == 1) {
        bool ok = loadSlot(pauseSaveSlot_);
        const std::string slotLabel = (pauseSaveSlot_ == kAutoSaveSlot) ? "AUTO" : ("Slot " + std::to_string(pauseSaveSlot_ + 1));
        eventTipToast_ = ok ? ("Loaded " + slotLabel) : ("Load failed: " + slotLabel);
        eventTipTimer_ = 2.0f;
        playSfxById(ok ? 1 : 2);
    } else if (idx == 2) {
        setGameSpeed(gameSpeed_ % 3 + 1);
        eventTipToast_ = "Speed " + std::to_string(gameSpeed_) + "x";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 3) {
        pauseDisplayCycleRequested_ = true;
        eventTipToast_ = phoneUi_ ? "" : "Display preset cycled";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 4) {
        setLanguage((languageId_ + 1) % 2);
        eventTipToast_ = (languageId_ == 0) ? "Language: English" : "Language: Francais";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 5) {
        if (phoneUi_) soundRequested_ = true;
        else {
            const int level = isAudioMuted() ? 100 : 0;
            setSoundLevels(level, level);
            eventTipToast_ = level ? "Audio: ON" : "Audio: OFF";
            eventTipTimer_ = 1.5f;
        }
    } else if (idx == 6) {
        pauseHelpRequested_ = true;
        playSfxById(1);
    } else if (idx == 7) {
        pauseDetailOpen_ = false;
        titleSavePickerOpen_ = false;
        titleCursor_ = 0;
        setMode(AppMode::Title);
        if (audio_) { audio_->stopAmbient(); audio_->playBgm("Title.ogg", true); }
    }
}

namespace {
// Single Source of Truth 480x320 layout constants for Pause Menu (render, cursor overlay, and touch)
struct PauseUiRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
constexpr PauseUiRect dropLess{108, 122, 50, 32}, dropMore{282, 122, 50, 32};
constexpr PauseUiRect systemCancel{78, 150, 128, 32}, systemConfirm{230, 150, 128, 32};
constexpr PauseUiRect reserveClose{380, 44, 52, 18};
constexpr PauseUiRect dropCancel{78, 172, 128, 34}, dropConfirm{230, 172, 128, 34};
// Keep suffixes such as skill requirements visible and avoid cutting UTF-8 sequences.
std::string pauseLabel(const std::string& text, size_t limit) {
    if (text.size() <= limit) return text;
    if (limit < 3) return {};
    size_t end = limit - 3;
    while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
    return text.substr(0, end) + "...";
}

inline PauseUiRect pauseFooterBackRect() { return {406.0f, 300.0f, 66.0f, 18.0f}; }
inline PauseUiRect pauseCharSwitchRect(int tab, bool next) {
    if (tab == 1) return {next ? 312.0f : 152.0f, 36.0f, 16.0f, 16.0f};
    if (tab == 2) return {next ? 332.0f : 314.0f, 34.0f, 16.0f, 14.0f};
    return {next ? 154.0f : 16.0f, 129.0f, 16.0f, 16.0f};
}
inline PauseUiRect pauseTabHitRect(int t) {
    return {8.0f + t * 57.0f, 3.0f, 55.0f, 24.0f};
}
inline PauseUiRect pauseStatRowRect(int s) {
    return {194.0f, 56.0f + s * 22.0f, 266.0f, 20.0f};
}
constexpr PauseUiRect statCancel{197,238,119,37},statApply{334,238,119,37};
inline PauseUiRect statAdjust(int row,bool plus) {
    return {plus?403.f:342.f, pauseStatRowRect(row).y,56,20};
}
inline PauseUiRect pauseStatPlusRect(int s) {
    return {440.0f, pauseStatRowRect(s).y + 2.0f, 16.0f, 16.0f};
}
inline PauseUiRect pauseEquipSlotRect(int s) {
    switch (s) {
        case 0: return {10.0f, 33.0f, 132.0f, 31.0f};
        case 4: return {10.0f, 67.0f, 132.0f, 31.0f};
        case 1: return {10.0f, 101.0f, 132.0f, 31.0f};
        case 5: return {10.0f, 135.0f, 132.0f, 31.0f};
        case 6: return {338.0f, 33.0f, 132.0f, 31.0f};
        case 7: return {338.0f, 67.0f, 132.0f, 31.0f};
        case 2: return {338.0f, 101.0f, 132.0f, 31.0f};
        default: return {338.0f, 135.0f, 132.0f, 31.0f};
    }
}
inline PauseUiRect pauseBagPageRect(int page) { return {18.0f + page * 68.0f, 177.0f, 64.0f, 20.0f}; }
inline bool pauseShowUse(uint16_t id) { return id && id != 34 && id != 35; }
inline PauseUiRect pauseBagCellRect(int cell) {
    return {18.0f + (cell % bagColumns) * 56.0f, 203.0f + (cell / bagColumns) * 42.0f, 52.0f, 38.0f};
}
inline PauseUiRect equipUseRect() { return {304.0f, 299.0f, 64.0f, 20.0f}; }
inline PauseUiRect equipDropRect() { return {370.0f, 299.0f, 34.0f, 20.0f}; }
inline PauseUiRect pauseSkillSlotRect(int pane0or1, int i0to7) {
    return {16.0f + i0to7 * 56.0f, pane0or1 == 0 ? 50.0f : 140.0f, 53.0f, pane0or1 == 0 ? 64.0f : 60.0f};
}
inline PauseUiRect pauseSkillLearnRect() { return {362.0f, 266.0f, 98.0f, 20.0f}; }
inline PauseUiRect pauseSkillBindBtnRect() { return {276.0f, 266.0f, 80.0f, 20.0f}; }
inline PauseUiRect pauseShortcutPageRect() { return {18.0f, 232.0f, 64.0f, 48.0f}; }
inline PauseUiRect pauseSkillActionRect(int action) {
    return {90.0f + std::clamp(action, 0, 5) * 52.0f, 232.0f, 48.0f, 48.0f};
}
inline PauseUiRect pauseSkillBindCancelRect() { return {406.0f, 232.0f, 56.0f, 48.0f}; }
inline PauseUiRect pausePartyRow(int i) { return {10.0f, 34.0f + i * 86.0f, 258.0f, 82.0f}; }
inline PauseUiRect pausePartyAiPill(int i, int mode0to3) {
    return {60.0f + mode0to3 * 49.0f, pausePartyRow(i).y + 58.0f, 46.0f, 16.0f};
}
inline PauseUiRect reserveCell(int index) {
    return {48.0f + (index % 3) * 128.0f, 74.0f + (index / 3) * 34.0f, 122.0f, 30.0f};
}
constexpr PauseUiRect pauseReserveRow{286.0f, 212.0f, 174.0f, 70.0f};
constexpr PauseUiRect questDetailOk{352.0f, 258.0f, 72.0f, 24.0f};
constexpr PauseUiRect questTrack{62,252,112,34};
constexpr PauseUiRect pauseQuestListUp{440.0f, 68.0f, 24.0f, 34.0f};
constexpr PauseUiRect pauseQuestListDown{440.0f, 244.0f, 24.0f, 34.0f};
constexpr int kPauseQuestRows = 5;
inline int pauseQuestFirst(int cursor) { return std::max(0, cursor - kPauseQuestRows + 1); }
inline PauseUiRect pauseQuestRow(int row) { return {18.0f, 68.0f + row * 43.0f, 444.0f, 38.0f}; }
constexpr PauseUiRect systemBack{179.0f, 252.0f, 122.0f, 26.0f};
inline PauseUiRect pauseSysRowRect(int s,bool root=false) {
    if(root) return {24.0f, 52.0f + s * 56.0f, 244.0f, 48.0f};
    return {86.0f, 64.0f + s * 46.0f, 308.0f, 36.0f};
}
inline PauseUiRect pauseSlotArrow(int row, int direction) {
    const auto rect = pauseSysRowRect(row, false);
    return {direction < 0 ? rect.x + rect.w - 64.0f : rect.x + rect.w - 32.0f, rect.y + 4.0f, 28.0f, 28.0f};
}
} // namespace

#include "phone_pause.inl"

void GameApp::renderPauseMenu(IRender2D& r) const {
    if (upgrade_.member>=0) { drawSkillUpgrade(r); return; }
    if (phoneTouch()) {
        if (renderPhonePause(r)) return;
        const PhoneLayout layout(vp_);
        phonePanel(r,layout.frame(true));
    }
    // TouchUIView reference coordinates. Keep hit tests and focus in this same space.
    const float uiScale = std::min(static_cast<float>(vp_.logicalW) / 480.0f,
                                   static_cast<float>(vp_.logicalH) / 320.0f);
    const float ox = std::floor((static_cast<float>(vp_.logicalW) - 480.0f * uiScale) * 0.5f);
    const float oy = std::floor((static_cast<float>(vp_.logicalH) - 320.0f * uiScale) * 0.5f);
    auto R = [&](float x, float y, float w, float h) -> Rect {
        return {ox + x * uiScale, oy + y * uiScale, w * uiScale, h * uiScale};
    };
    auto RP = [&](const PauseUiRect& pr) -> Rect {
        return R(pr.x, pr.y, pr.w, pr.h);
    };
    const Color kInkLight{245, 236, 216, 255};
    const Color kInkGold{255, 218, 132, 255};

    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    const TextureHandle tUi2 = getSheetTex(r, sprites_.ui2Sheet());
    const TextureHandle tSkill = getSheetTex(r, sprites_.skillIcons());
    // Shared inset, focus and button treatment, drawn at the final pixel size.
    auto panel = [&](Rect box, bool focus = false) {
        if(phoneTouch()) { phoneButton(r,box,"",focus); return; }
        const Color edge = focus ? kInkGold : Color{164,121,76,255};
        r.drawRect(box, focus ? Color{31,61,64,255} : Color{52,35,28,246});
        r.drawBorder(box, 1, edge);
        r.drawRect({box.x+2,box.y+2,box.w-4,1}, focus ? Color{103,163,153,255} : Color{104,71,46,255});
        if (focus) r.drawRect({box.x+1,box.y+1,2,box.h-2}, edge);
    };
    auto drawSelection = [&](Rect dst) {
        panel(dst, true);
    };
    auto drawRoundRect = [&](float x, float y, float w, float h) {
        r.drawRect(R(x + 2, y + 2, w - 4, h - 4), {26, 20, 18, 238});
        drawMenuFrame(r, tUi2, R(x, y, w, h), {197, 228, 238, 216});
    };
    auto drawButton = [&](Rect dst, bool destructive = false) {
        if(phoneTouch()) { phoneButton(r,dst,"",false,true,destructive); return; }
        r.drawRect(dst, destructive ? Color{102, 26, 20, 240} : Color{62, 41, 27, 244});
        drawMenuFrame(r, tUi2, dst, destructive ? Color{246, 144, 105, 255} : kInkGold);
    };

    auto drawListRow = [&](PauseUiRect row, bool selected) {
        panel(RP(row), selected);
        if (selected) {
            r.drawBorder(RP(row), 1, kInkGold);
            r.drawText(ox + (row.x - 9) * uiScale, oy + (row.y + (row.h - 8) / 2) * uiScale, 1, ">", brightGold);
        }
    };
    const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
    const Entity& m = party_[ci];
    int partyCount = 0;
    for (int i = 0; i < 3; ++i) if (partyPresent_[i]) ++partyCount;

    // Full 480x320 forged-iron backdrop (legacy parchment paper sprite, side paper tabs, and left X removed)
    if (!phoneTouch()) r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {8, 6, 5, 194});

    if (phoneTouch()) divider(r,ox+240*uiScale,oy+28*uiScale,230*uiScale);
    else ironPanel(r,R(0,0,480,27),false);
    static const char* tabs[] = {"STATUS","EQUIP","SKILL","PARTY","QUEST","SYSTEM"};
    if (phoneTouch()) {
        drawPhoneHeader(r, PhoneLayout(vp_), tabs[pauseTab_]);
    } else for (int i=0;i<6;++i) {
        Rect b=RP(pauseTabHitRect(i));
        const bool active=i==pauseTab_;
        const float lift=active ? 1 : 5*uiScale;
        b.y+=lift;
        b.h-=lift;
        if (active) {
            r.drawRect(b,{217,155,38,255});
            for (int j=0;j<6;++j)
                r.drawRect({b.x,b.y+b.h*j/6,b.w,b.h/6+0.5f},
                           {uint8_t(242-5*j),uint8_t(194-8*j),uint8_t(88-10*j),255});
            r.drawBorder(b,1,{248,226,176,255});
            for (int j=-2;j<=2;++j) {
                float half=float(2-std::abs(j));
                r.drawRect({b.x+b.w/2-half,b.y+3+j,2*half+1,1},bronzeInk);
            }
        } else ironPanel(r,b,false);
        centerLabel(r,{b.x,b.y+(active?4:0),b.w,b.h-(active?4:0)},tabs[i],active?Color{20,17,15,255}:warmText);
    }
    const auto visActive = pauseTab_==4 ? visibleActiveQuestIndices() : std::vector<size_t>{};
    std::string headerPill;
    bool showGoldIcon = false;
    if (pauseTab_ == 2) headerPill = "SP " + std::to_string(m.skillPoints);
    else if (pauseTab_ == 3) headerPill = "RESERVE " + std::to_string(mercenaries_.occupiedCount()) + "/15";
    else if (pauseTab_ == 4) headerPill = pauseDetailOpen_ ? "DETAIL VIEW" : (pauseQuestShowCompleted_ ? "DONE " + std::to_string(completedJournalIds().size()) : "ACTIVE " + std::to_string(visActive.size()));
    else if (pauseTab_ == 5) headerPill = pauseSaveSlot_ == kAutoSaveSlot ? "SLOT AUTO" : "SLOT S" + std::to_string(pauseSaveSlot_ + 1);
    else { headerPill = "  " + std::to_string(inventory_.gold) + " G"; showGoldIcon = true; }
    if (phoneTouch()) centerLabel(r,R(356,4,116,19),headerPill,brightGold);
    else keycap(r,R(356,4,116,19),headerPill);
    if (showGoldIcon && tUi1) r.drawTexture(tUi1,sourceRect(carnia::pile),R(362,8,17,11),false,{255,255,255,255});

    // Full-width 480x22 footer rail with clickable Resume / Back button
    if (phoneTouch()) divider(r,ox+240*uiScale,oy+296*uiScale,230*uiScale);
    else {
        r.drawRect(R(0,298,480,22),{20,17,15,250});
        r.drawRect(R(0,298,480,1),brass);
    }
    const bool subOpen = (dropCount_ > 0) || (pauseTab_ == 2 && pauseSkillAction_ >= 0) || pauseMercPickerOpen_ ||
                         (pauseTab_ == 4 && pauseDetailOpen_) || (pauseTab_ == 5 && (pauseDetailOpen_ || systemPage_ != SystemPage::Root));
    if(phoneTouch()) phoneButton(r,RP(pauseFooterBackRect()),subOpen?"Back":"Resume");
    else keycap(r,RP(pauseFooterBackRect()),
           vp_.showControllerHints ? (subOpen ? "[B] Back" : "[B] Resume") : (subOpen ? "Back" : "Resume"));
    if (pauseTab_ != 1) {
        if (vp_.showControllerHints) {
            keycap(r,R(10,300,36,18),"L/R");
            r.drawText(ox+50*uiScale,oy+305*uiScale,1,pauseTab_==2 && pauseSkillAction_>=0 ? "Page" : "Tab",warmText);
            keycap(r,R(92,300,22,18),"A");
            r.drawText(ox+118*uiScale,oy+305*uiScale,1,
                pauseTab_==0?"Spend +1":
                pauseTab_==2?(pauseSkillAction_>=0?"Bind":"Learn/Up"):
                pauseTab_==3?"Lead":
                pauseTab_==4?(pauseDetailOpen_?"Close":"Detail"):"Select",warmText);
            if (pauseTab_ == 2) {
                keycap(r,R(196,300,22,18),"X");
                r.drawText(ox+222*uiScale,oy+305*uiScale,1,pauseSkillAction_>=0?"Cancel":"Bind Slot",warmText);
            } else if (pauseTab_ == 3) {
                keycap(r,R(170,300,22,18),"Y");
                r.drawText(ox+196*uiScale,oy+305*uiScale,1,"Reserve",warmText);
            }
        } else {
            const char* hint = pauseTab_==0?"Use + or - to preview, then Apply":
                               pauseTab_==2?(pauseSkillAction_>=0?"Tap slot to bind skill":"Tap skill to inspect"):
                               pauseTab_==3?(phoneTouch()?"Tap card to inspect. Tap Set Lead to switch.":"Tap card to switch leader"):
                               pauseTab_==4?(pauseDetailOpen_?"Tap Close to return":"Tap quest for details"):
                               "Tap option to select";
            r.drawText(ox+12*uiScale,oy+305*uiScale,1,hint,warmText);
        }
    }
    auto drawItemIcon = [&](uint16_t itemId, float dx, float dy, float sz) {
        drawItemIconScaled(r, itemId, R(dx, dy, sz, sz));
    };

    auto textAt = [&](float x, float y, const std::string& text, Color ink, int scale = 1) {
        r.drawText(ox + x * uiScale, oy + y * uiScale, scale, text, ink);
    };
    auto vial=[&](Rect box,const char* label,uint32_t v,uint32_t cap,Color base,Color hi) {
            r.drawRect(box,{18,14,11,255});
            float w=(box.w-2)*std::min(1.f,float(v)/std::max(1u,cap));
            if(w>0) {
                r.drawRect({box.x+1,box.y+1,w,box.h-2},base);
                r.drawRect({box.x+1,box.y+1,w,box.h/2},hi);
                r.drawRect({box.x+1,box.y+1,w,1},{255,255,255,100});
            }
            r.drawBorder(box,1,brass);
            centerLabel(r,box,std::string(label)+" "+std::to_string(v)+"/"+std::to_string(cap),warmText);
        };
    auto drawHeroPreview = [&](float cx, float cy) {
        if (phoneTouch()) phoneInset(r,R(cx-32,cy-69,64,78)); else ironPanel(r,R(cx-32,cy-69,64,78),false);
        CachedSprite cs = getPartySprite(r, ci, 0, 0, static_cast<uint32_t>(animTime_ * 4.0f));
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            // Ground the preview with the same shadow as SELECTCLASS_DrawGRP.
            const auto shadow = getSheetTex(r, sprites_.shadowSprite());
            if (shadow) r.drawTexture(shadow, {0, 0, 16, 12}, R(cx - 10, cy - 8, 20, 14),
                                      false, {255, 255, 255, 135});
            // Fit both sides independently. Weapon reach changes scale, never the body axis.
            const float reach=std::max({1.0f,float(cs.ax),float(cs.w)-cs.ax});
            const float pixels=uiScale*std::min(31.0f/reach,66.0f/cs.h);
            const float previewScale=(pixels>=1 ? std::floor(pixels) : pixels)/uiScale;
            const float x=cx-cs.ax*previewScale;
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(ox + x * uiScale), std::round(oy + (cy - cs.ay * previewScale) * uiScale),
                           std::round(cs.w * previewScale * uiScale), std::round(cs.h * previewScale * uiScale)}, false, {255, 255, 255, 255});
        }
    };

    if (pauseTab_ == 0) {
        if (phoneTouch()) phoneInset(r,R(10,34,166,258)); else ironPanel(r,R(10,34,166,258));
        drawHeroPreview(93,120);
        if (partyCount > 1) {
            if(phoneTouch()) {
                phoneButton(r,RP(pauseCharSwitchRect(0,false)),"<");
                phoneButton(r,RP(pauseCharSwitchRect(0,true)),">");
            } else {
                keycap(r,RP(pauseCharSwitchRect(0,false)),"<");
                keycap(r,RP(pauseCharSwitchRect(0,true)),">");
            }
        }
        centerLabel(r,R(32,129,122,16),m.name,brightGold);
        centerLabel(r,R(18,145,150,14),"Lv."+std::to_string(m.level)+" "+db_.className(m.classId),warmText);
        r.drawRect(R(18,162,150,1),brass);
        vial(R(18,168,150,16),"HP",std::max(0,m.hp),m.stats.maxHp,{127,29,29,255},{185,28,28,255});
        vial(R(18,188,150,16),"MP",std::max(0,m.mp),m.stats.maxMp,{30,58,138,255},{37,99,235,255});
        vial(R(18,208,150,16),"EXP",m.exp,std::max(1u,nextExpForLevel(m.level,&db_)),{122,76,11,255},{217,155,38,255});
        // Two side-by-side inset boxes: STAT PTS | SKILL PTS
        r.drawRect(R(18,232,72,50),phoneTouch()?phoneWell:Color{20,17,15,255});
        r.drawBorder(R(18,232,72,50),1,brass);
        centerLabel(r,R(18,236,72,16),"STAT PTS",warmText);
        centerLabel(r,R(18,254,72,22),std::to_string(m.statPoints-stagedPoints()),brightGold);
        r.drawRect(R(96,232,72,50),phoneTouch()?phoneWell:Color{20,17,15,255});
        r.drawBorder(R(96,232,72,50),1,brass);
        centerLabel(r,R(96,236,72,16),"SKILL PTS",warmText);
        centerLabel(r,R(96,254,72,22),std::to_string(m.skillPoints),brightGold);

        if (phoneTouch()) phoneInset(r,R(184,34,286,144)); else ironPanel(r,R(184,34,286,144),true);
        textAt(196,40,"Core Attributes",brightGold);
        badge(r,R(380,38,82,15),std::to_string(m.statPoints-stagedPoints())+" Pts Free",phoneUi_);
        static const char* kStatNames[5] = {"STR", "DEX", "VIT", "INT", "MEN"};
        const BaseStats& ep = (m.stats.effectivePrimary.str > 0 || m.stats.effectivePrimary.vit > 0)
            ? m.stats.effectivePrimary
            : BaseStats{m.baseStats.str + m.bonusStats.str, m.baseStats.dex + m.bonusStats.dex,
                        m.baseStats.vit + m.bonusStats.vit, m.baseStats.intel + m.bonusStats.intel,
                        m.baseStats.men + m.bonusStats.men, m.baseStats.luk + m.bonusStats.luk};
        const int statVals[5] = {ep.str, ep.dex, ep.vit, ep.intel, ep.men};
        const int bases[5] = {m.baseStats.str, m.baseStats.dex, m.baseStats.vit, m.baseStats.intel, m.baseStats.men};
        for(int i=0;i<5;++i) {
            auto row=pauseStatRowRect(i);
            bool active=i==pauseCursor_;
            if (phoneTouch()) phoneInset(r,RP(row),active); else ironInset(r,RP(row),active);
            textAt(row.x+8,row.y+6,kStatNames[i],brightGold);
            if(phoneTouch() && m.statPoints>0) {
                textAt(row.x+51,row.y+6,std::to_string(statVals[i])+"  +"+std::to_string(stagedStats_[i]),
                       stagedStats_[i]?positiveInk:warmText);
                phoneButton(r,RP(statAdjust(i,false)),"-",false,stagedStats_[i]>0);
                phoneButton(r,RP(statAdjust(i,true)),"+",i==pauseCursor_,stagedPoints()<m.statPoints);
                continue;
            }
            textAt(row.x+56,row.y+6,"Base "+std::to_string(bases[i]),mutedText);
            int bonus=statVals[i]-bases[i];
            textAt(row.x+124,row.y+6,(bonus>=0?"+":"")+std::to_string(bonus),bonus>=0?positiveInk:dangerInk);
            textAt(row.x+204,row.y+6,std::to_string(statVals[i]),warmText);
            if(m.statPoints>0) {
                auto plus=RP(pauseStatPlusRect(i));
                if(phoneTouch()) phoneButton(r,plus,"+",true);
                else { r.drawRect(plus,brightGold); centerLabel(r,plus,"+",paperInk); }
            }
        }

        if (phoneTouch()) phoneInset(r,R(184,184,286,108)); else ironPanel(r,R(184,184,286,108));
        if (phoneTouch() && stagedPoints()) {
            centerLabel(r,R(192,190,270,18),"Preview  /  "+m.name,brightGold);
            centerLabel(r,R(192,210,270,18),std::to_string(stagedPoints())+" pending   "+
                        std::to_string(m.statPoints-stagedPoints())+" left",warmText);
            phoneButton(r,RP(statCancel),"Cancel");
            phoneButton(r,RP(statApply),"Apply",true);
        } else {
        centerLabel(r,R(186,187,282,14),phoneTouch() ?
            "LUK "+std::to_string(m.stats.effectivePrimary.luk)+"   Lucky Strike / Dodge / Drops" :
            "Combat Statistics",brightGold);
        r.drawRect(R(192,201,270,1),brass);
        auto pct=[](int n){return std::to_string(n/10)+"."+std::to_string(std::abs(n%10))+"%";};
        const char* metricsFull[]={"ATK","DMG","M.DMG","DEF","M.DEF","HIT","CRT","M.CRT","EVD","M.EVD"};
        const char* metricsShort[]={"ATK","DMG","MDMG","DEF","MDEF","HIT","CRT","MCRT","EVD","MEVD"};
        const char** metrics = (uiScale < 0.8f) ? metricsShort : metricsFull;
        const auto& st=m.stats;
        const std::string vals[]={std::to_string(st.physDmg),std::to_string(st.minPhysDmg)+"-"+std::to_string(st.physDmg),
            std::to_string(st.magDmg),std::to_string(st.physDef),std::to_string(st.magDef),std::to_string(st.hitPermille/10)+"%",
            pct(int(st.critPct*10.f)),pct(int(st.magCritPct*10.f)),pct(int(st.evadePct*10.f)),pct(int(st.evadePct*5.f))};
        for(int i=0;i<10;++i) {
            const int c = i % 5, rw = i / 5;
            const Rect cell = R(192.0f + c * 54.0f, 204.0f + rw * 40.0f, 50.0f, 36.0f);
            r.drawRect(cell,phoneTouch()?phoneWell:Color{20,17,15,255});
            r.drawBorder(cell,1,brass);
            centerLabel(r,R(192.0f+c*54.0f,208.0f+rw*40.0f,50.0f,13.0f),metrics[i],brightGold);
            centerLabel(r,R(192.0f+c*54.0f,222.0f+rw*40.0f,50.0f,15.0f),vals[i],warmText);
        }
        }
    } else if (pauseTab_ == 1) {
        if (dropCount_ > 0) {
            const int raw = inventory_.bagIndexForCell(pauseCursor_);
            if (raw < 0) return;
            const auto& item = inventory_.bag[raw];
            if (phoneTouch()) phonePanel(r,R(52,44,338,190),true);
            else drawRoundRect(52, 44, 338, 190);
            auto label = [&](int x, int y, const std::string& text) {
                r.drawText(ox + x * uiScale, oy + y * uiScale, 1, text, kInkLight);
            };
            label(78, 66, phoneUi_?"Drop on ground?":"Discard permanently?");
            if (phoneUi_) label(72, 211, "Leaving map or reloading clears drops.");
            label(78, 92, pauseLabel(formatItemDisplayName(item, db_), 36));
            drawButton(RP(dropLess));
            drawButton(RP(dropMore));
            label(129, 133, "-");
            label(303, 133, "+");
            label(189, 133, std::to_string(dropCount_) + " / " + std::to_string(item.count));
            drawButton(RP(dropCancel));
            drawButton(RP(dropConfirm), true);
            label(99, 184, vp_.showControllerHints ? "B: CANCEL" : "CANCEL");
            label(258, 184, vp_.showControllerHints ? "A: DROP" : "DROP");
            return;
        }
        ironPanel(r,R(148,33,184,133));
        if (partyCount > 1) {
            keycap(r,RP(pauseCharSwitchRect(1,false)),"<");
            keycap(r,RP(pauseCharSwitchRect(1,true)),">");
        }
        centerLabel(r,R(168,36,144,15),m.name,brightGold);
        centerLabel(r,R(152,50,176,12),"Lv."+std::to_string(m.level)+" "+db_.className(m.classId),warmText);
        drawHeroPreview(240,136);
        const int bagPage = pauseDetailOpen_ ? std::clamp(pauseCursor_ / Inventory::kBagPageSize, 0, Inventory::kBagPages - 1) : std::clamp(pauseBagPage_, 0, Inventory::kBagPages - 1);
        const bool questPage = bagPage == Inventory::kBagPages - 1;
        const int capacity = questPage ? Inventory::kQuestSlots : Inventory::kNormalSlots;
        const int used = inventory_.usedSlots(questPage);
        centerLabel(r,R(150,148,180,15),"DEF "+std::to_string(m.stats.physDef)+" | MDF "+std::to_string(m.stats.magDef)+" | "+std::to_string(used)+"/"+std::to_string(capacity),warmText);
        static const Rect kEquipBg[8] = {
            {394.0f, 2.0f, 32.0f, 32.0f}, {429.0f, 2.0f, 32.0f, 32.0f},
            {394.0f, 37.0f, 32.0f, 32.0f}, {429.0f, 37.0f, 32.0f, 32.0f},
            {394.0f, 72.0f, 32.0f, 32.0f}, {429.0f, 72.0f, 32.0f, 32.0f},
            {394.0f, 107.0f, 32.0f, 32.0f}, {429.0f, 107.0f, 32.0f, 32.0f},
        };
        for (int s = 0; s < 8; ++s) {
            const PauseUiRect er = pauseEquipSlotRect(s);
            const bool sel = (!pauseDetailOpen_ && s == pauseCursor_);
            ironPanel(r,RP(er),false,sel);
            const Rect well=R(er.x+2,er.y+3,27,25);
            if(tUi1) r.drawTexture(tUi1,sel?Rect{464,2,37,34}:Rect{101,2,37,34},well,false,{255,255,255,255});
            const auto eid=inventory_.equipped[ci][s];
            if(eid) drawItemIcon(eid,er.x+5,er.y+5,21);
            else if(tUi1) r.drawTexture(tUi1,kEquipBg[s],R(er.x+4,er.y+4,23,23),false,{242,194,135,210});
            textAt(er.x+33,er.y+4,GameDatabase::equipSlotLabel(s),brightGold);
            const size_t slotChars = std::max<size_t>(8, static_cast<size_t>(94.0f * uiScale / 6.0f));
            textAt(er.x+33,er.y+17,eid ? pauseLabel(db_.itemName(eid),slotChars) : "Empty",warmText);
        }
        ironPanel(r,R(10,172,460,120),false);
        for (int page = 0; page < Inventory::kBagPages; ++page) {
            const auto tab = pauseBagPageRect(page);
            ironPanel(r,RP(tab),false,page==bagPage);
            const bool quest = page == Inventory::kBagPages - 1;
            if (tUi1) r.drawTexture(tUi1, quest ? Rect{70,4,26,27} : page==bagPage ? Rect{3,4,27,28} : Rect{37,5,27,26},
                                    R(tab.x + 3, tab.y + 2, 16, 16), false, {255,255,255,255});
            textAt(tab.x + 21, tab.y + 6, quest ? "Quest" : "Bag "+std::to_string(page+1),
                   page==bagPage ? brightGold : warmText);
        }
        centerLabel(r,R(366,177,96,20),std::to_string(used)+" / "+std::to_string(capacity),brightGold);
        const int bagStart = bagPage * Inventory::kBagPageSize;
        for (int b = 0; b < Inventory::kBagPageSize; ++b) {
            const int bagIdx = inventory_.bagIndexForCell(bagStart + b);
            const PauseUiRect br = pauseBagCellRect(b);
            const bool sel = (pauseDetailOpen_ && bagStart + b == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              RP(br), false, {255, 255, 255, 255});
            }
            if (bagIdx >= 0) {
                const auto& st = inventory_.bag[static_cast<size_t>(bagIdx)];
                const int eslot = db_.itemEquipSlot(st.itemId);
                const bool locked = (!db_.isQuestItem(st.itemId) && eslot >= 0 && !db_.canEquipItem(st.itemId, m.level, m.classId, nullptr));
                drawItemIconScaled(r, st.itemId, R(br.x + 12.0f, br.y + 5.0f, 28.0f, 28.0f),
                                   locked ? Color{220, 110, 110, 220} : Color{255, 255, 255, 255});
                if (st.count > 1) {
                    r.drawText(ox + (br.x + 30.0f) * uiScale, oy + (br.y + 25.0f) * uiScale, 1,
                               std::to_string(st.count), {255, 240, 140, 255});
                }
            }
            if(sel) r.drawBorder(RP(br),1,focusTeal);
        }

        // Rich 2-line inspection footer + clickable USE/EQ & DROP buttons
        ItemStack inspStack{};
        if (!pauseDetailOpen_) {
            inspStack = inventory_.equippedItems[ci][pauseCursor_];
            if (inspStack.itemId == 0) inspStack.itemId = inventory_.equipped[ci][pauseCursor_];
        } else if (int raw = inventory_.bagIndexForCell(pauseCursor_); raw >= 0) {
            inspStack = inventory_.bag[static_cast<size_t>(raw)];
        }
        const uint16_t inspId = inspStack.itemId;
        std::string line1 = inspId > 0 ? formatItemDisplayName(inspStack, db_) : "Empty Slot";
        static const char* kGradeTag[5] = {"", " [Magic]", " [Rare]", " [Epic]", " [Unique]"};
        if (inspId > 0 && inspStack.grade > 0 && inspStack.grade < 5) line1 += kGradeTag[inspStack.grade];
        if (inspId > 0 && inspStack.optionCount > 0) line1 += " Opt:" + std::to_string(inspStack.optionCount);

        std::string line2 = std::to_string(capacity - used) + " free slots";
        if (inspId > 0) {
            const int eqSlot = db_.itemEquipSlot(inspId);
            if (eqSlot >= 0 && eqSlot < 8) {
                const uint8_t ng = inspStack.hasCustomRoll() ? inspStack.grade : 2u;
                const uint8_t ne = inspStack.hasCustomRoll() ? inspStack.enchantLevel : 0u;
                int nMin = 0, nMax = 0, nDef = 0, nMdf = 0;
                db_.itemComputedStats(inspId, ng, ne, nMin, nMax, nDef, nMdf);
                std::string reqMsg;
                const bool canEq = db_.canEquipItem(inspId, m.level, m.classId, &reqMsg);
                line2 = "Lv." + std::to_string(db_.itemReqLevel(inspId)) + (canEq ? " " : (" [" + reqMsg + "] "));
                if (pauseDetailOpen_) {
                    const uint16_t oid = inventory_.equipped[ci][eqSlot];
                    int oMin = 0, oMax = 0, oDef = 0, oMdf = 0;
                    if (oid > 0) {
                        const auto& ost = inventory_.equippedItems[ci][eqSlot];
                        db_.itemComputedStats(oid, ost.hasCustomRoll() ? ost.grade : 2u,
                                              ost.hasCustomRoll() ? ost.enchantLevel : 0u, oMin, oMax, oDef, oMdf);
                    }
                    if (nMax - oMax != 0) line2 += "DMG" + std::string(nMax >= oMax ? "+" : "") + std::to_string(nMax - oMax) + " ";
                    else if (nMax > 0) line2 += "DMG:" + std::to_string(nMin) + "-" + std::to_string(nMax) + " ";
                    if (nDef - oDef != 0) line2 += "DEF" + std::string(nDef >= oDef ? "+" : "") + std::to_string(nDef - oDef) + " ";
                    if (nMdf - oMdf != 0) line2 += "MDF" + std::string(nMdf >= oMdf ? "+" : "") + std::to_string(nMdf - oMdf);
                } else {
                    if (nMax > 0) line2 += "DMG:" + std::to_string(nMin) + "-" + std::to_string(nMax) + " ";
                    if (nDef > 0) line2 += "DEF:" + std::to_string(nDef) + " ";
                    if (nMdf > 0) line2 += "MDF:" + std::to_string(nMdf);
                }
            }
        }
        if (!vp_.hasSecondScreen) {
            textAt(10,305,pauseLabel(unequipErrorTime_>0?"Inventory full":line1+"  "+line2,46),itemGradeColor(inspStack.grade));
            if(pauseShowUse(inspId)) keycap(r,RP(equipUseRect()),pauseDetailOpen_?"Use/EQ":"Unequip");
            if(pauseDetailOpen_ && inspId && !db_.isQuestItem(inspId)) badge(r,RP(equipDropRect()),"Drop");
        } else {
            keycap(r,R(10,300,36,18),"L/R");
            r.drawText(ox+50*uiScale,oy+305*uiScale,1,"Slot",warmText);
            keycap(r,R(92,300,22,18),"A");
            r.drawText(ox+118*uiScale,oy+305*uiScale,1,pauseDetailOpen_?"Use/EQ":"Unequip",warmText);
        }
    } else if (pauseTab_ == 2) {
        const auto& activeSkills = db_.activeSkillsForClass(static_cast<uint8_t>(m.classId));
        const auto& passiveSkills = db_.passiveSkillsForClass(static_cast<uint8_t>(m.classId));
        const auto sockets=getSheetTex(r,sprites_.ui0Sheet());
        auto medal=[&](Rect box,int icon,bool learned) {
            if(sockets) r.drawTexture(sockets,sourceRect(learned?carnia::light:carnia::dark),box,false,{255,255,255,255});
            if(tSkill && icon>=0) drawSkillIconScaled(r,icon,insetRect(box,std::round(box.w*.16f)),
                learned?Color{255,255,255,255}:Color{180,180,175,255});
        };
        int activeLearned = 0;
        for (size_t i = 0; i < std::min<size_t>(8, activeSkills.size()); ++i)
            if (m.skillLevel(activeSkills[i].actId) > 0) ++activeLearned;

        for(int pane=0;pane<2;++pane) {
            const auto& list=pane?passiveSkills:activeSkills;
            const Rect section = pane ? R(10,122,460,82) : R(10,32,460,86);
            ironPanel(r,section,false,pane==pauseSkillPane_ && pauseSkillAction_<0);
            const std::string hdr = (pane ? "Passive Skills (" : "Active Skills (") + db_.className(m.classId) + ")";
            textAt(18, pane ? 126.0f : 36.0f, hdr, brightGold);
            if (pane == 0 && partyCount > 1) {
                keycap(r,RP(pauseCharSwitchRect(2,false)),"<");
                keycap(r,RP(pauseCharSwitchRect(2,true)),">");
            }
            const std::string countBadge = pane
                ? std::to_string(std::min<int>(8, static_cast<int>(list.size()))) + " Passive"
                : std::to_string(activeLearned) + "/8 Learned";
            badge(r,R(348,pane?124.0f:34.0f,116,14),countBadge);
            for(int i=0;i<std::min(8,int(list.size()));++i) {
                const auto& sk=list[i];
                auto b=pauseSkillSlotRect(pane,i);
                bool selected=pane==pauseSkillPane_ && i==pauseCursor_;
                ironPanel(r,RP(b),false,selected);
                int lv=m.skillLevel(sk.actId);
                medal(R(b.x+13,b.y+3,26,26),sk.iconId,lv>0);
                centerLabel(r,R(b.x+2,b.y+31,b.w-4,11),pauseLabel(sk.name,7),selected?brightGold:warmText);
                const bool canLearn = skillUpgradeBlock(ci, sk.actId, sk.maxLevel).empty();
                const std::string sub = lv > 0
                    ? ("L" + std::to_string(lv) + "/" + std::to_string(sk.maxLevel))
                    : (canLearn ? "1 SP" : "Req " + std::to_string(db_.neededLevelForSkill(sk.actId,1)));
                centerLabel(r,R(b.x+2,b.y+44,b.w-4,11),sub,lv>0?brightGold:(canLearn?positiveInk:mutedText));
            }
        }

        const auto& curList = (pauseSkillPane_ == 0) ? activeSkills : passiveSkills;
        if (pauseSkillAction_ >= 0 && pauseCursor_ >= 0 && pauseCursor_ < static_cast<int>(curList.size())) {
            const auto& sk = curList[pauseCursor_];
            // Prominent forged-iron Shortcut Bind Bar (no full-screen modal obscuring the 8x1 grid)
            ironPanel(r,R(10,208,460,84),true,true);
            const char pg = (shortcutPage_ == 0) ? 'A' : 'B';
            textAt(18,214,"BIND " + pauseLabel(sk.name,18) + " -> SELECT SLOT (Page " + pg + ")",brightGold);
            keycap(r,RP(pauseShortcutPageRect()),shortcutPage_ ? "< B >" : "< A >");
            for (int i = 0; i < 6; ++i) {
                const auto slot = pauseSkillActionRect(i);
                const auto& entry = inventory_.shortcuts[shortcutPage_ + i];
                const bool focusSlot = (i == pauseSkillAction_);
                if (tUi2) r.drawTexture(tUi2, focusSlot ? Rect{144, 2, 39, 36} : Rect{102, 2, 39, 36},
                                        RP(slot), false, {255, 255, 255, 255});
                else ironPanel(r,RP(slot),false,focusSlot);
                const auto icon = R(slot.x + 8, slot.y + 8, 32, 32);
                if (entry.kind == 1) {
                    int atlas = db_.skillAtlasIndexForAct(entry.id);
                    if (atlas >= 0) drawSkillIconScaled(r, atlas, icon, {255, 255, 255, 255});
                } else if (entry.kind == 2) drawItemIconScaled(r, entry.id, icon, {255, 255, 255, 255});
                r.drawBorder(RP(slot), focusSlot ? 2.0f : 1.0f, focusSlot ? focusTeal : brass);
                r.drawText(ox + (slot.x + 4) * uiScale, oy + (slot.y + 4) * uiScale, 1,
                           std::string(1, pg) + std::to_string(i + 1), kInkLight);
            }
            keycap(r,RP(pauseSkillBindCancelRect()),"Cancel");
        } else {
            ironPanel(r,R(10,208,460,84),true);
            if (curList.empty()) textAt(24, 244, "No skills in this group", mutedText);
            else if (pauseCursor_ >= 0 && pauseCursor_ < static_cast<int>(curList.size())) {
                const auto& sk = curList[pauseCursor_];
                const int curLv = m.skillLevel(sk.actId);
                const int reqLv = db_.neededLevelForSkill(sk.actId, std::min<int>(curLv + 1, sk.maxLevel));
                const std::string tag = "Lv." + std::to_string(curLv) + "/" + std::to_string(sk.maxLevel) +
                    (sk.isPassive ? "" : "  MP:" + std::to_string(db_.evalActManaCost(sk.actId, std::max(1, curLv))));
                const std::string requirement = curLv >= sk.maxLevel ? "MAX" : ("Next Lv." + std::to_string(reqLv));
                medal(R(18,231,38,38),sk.iconId,curLv>0);
                textAt(66,215,pauseLabel(sk.name,20),brightGold);
                badge(r,R(196,213,58,15),sk.isPassive?"Passive":"Active");
                std::string bound = "None";
                if(ci==activePartyIdx_ && !sk.isPassive) for(int i=0;i<Inventory::kShortcutSlots;++i) {
                    const auto& entry=inventory_.shortcuts[i];
                    if(entry.kind==1 && entry.id==sk.actId) { bound=std::string(1,i<6?'A':'B')+std::to_string((i%6)+1); break; }
                }
                const int columns=std::max(16,static_cast<int>(194.0f*uiScale/6.0f));
                if(tomeColumns_!=columns || tomeDescription_!=sk.description) {
                    tomeDescription_=sk.description;
                    tomeColumns_=columns;
                    tomeLines_=wrapDialogLines(sk.description,columns,32);
                }
                const float kDescLineH = std::max(10.0f / std::max(0.5f, uiScale), 11.0f);
                constexpr float kDescVisH = 55.0f;
                const float descOverflow = std::max(0.0f, static_cast<float>(tomeLines_.size()) * kDescLineH - kDescVisH);
                float descScroll = 0.0f;
                if (descOverflow > 0.0f) {
                    const float cycle = 5.0f + descOverflow / kDescLineH;
                    const float phase = std::fmod(animTime_, cycle);
                    descScroll = std::clamp((phase - 2.5f) * kDescLineH, 0.0f, descOverflow);
                }
                r.setClip(R(64,230,200,56));
                for(int j=0;j<static_cast<int>(tomeLines_.size());++j) {
                    const float ly = 231.0f + j * kDescLineH - descScroll;
                    if (ly + kDescLineH < 230.0f) continue;
                    if (ly > 286.0f) break;
                    r.drawText(ox+66*uiScale,oy+ly*uiScale,1,tomeLines_[j],warmText);
                }
                r.clearClip();
                r.drawRect(R(268,214,1,72),brass);
                // Right column metadata + clickable Bind Slot (X) & Learn/Upgrade buttons
                textAt(274,215,tag,brightGold);
                textAt(274,229,requirement,mutedText);
                textAt(274,243,"Bound: "+bound,mutedText);
                const bool canBind = bindingSkillIndex() >= 0;
                const auto reason = skillUpgradeBlock(ci, sk.actId, sk.maxLevel);
                const std::string upLabel = !reason.empty() ? pauseLabel(reason,14) : (curLv ? "Upgrade 1 SP" : "Learn 1 SP");
                ironPanel(r,RP(pauseSkillBindBtnRect()),false,canBind);
                centerLabel(r,RP(pauseSkillBindBtnRect()),vp_.showControllerHints?"Bind (X)":"Bind Slot",canBind?brightGold:Color{140,126,109,255});
                ironPanel(r,RP(pauseSkillLearnRect()),false,reason.empty());
                centerLabel(r,RP(pauseSkillLearnRect()),upLabel,reason.empty()?positiveInk:Color{140,126,109,255});
            }
        }
    } else if (pauseTab_ == 3) {
        // 09-pause-party.html 1:1: 3 stacked party cards (left) + Basic Information & Reserve (right)
        const Entity& shown = party_[ci];
        if (phoneTouch()) phoneInset(r,R(276,34,194,258)); else ironPanel(r,R(276,34,194,258));
        centerLabel(r,R(280,40,186,16),"Basic Information",brightGold);
        centerLabel(r,R(280,56,186,12),pauseLabel(shown.name+" Lv."+std::to_string(shown.level)+" "+db_.className(shown.classId),29),warmText);
        r.drawRect(R(284,72,178,1),brass);
        const auto& stats = shown.stats.effectivePrimary;
        const bool effective = stats.str > 0 || stats.vit > 0;
        const auto& base = shown.baseStats;
        const auto& extra = shown.bonusStats;
        const int values[] = {effective ? stats.str : base.str + extra.str,
                              effective ? stats.dex : base.dex + extra.dex,
                              effective ? stats.vit : base.vit + extra.vit,
                              effective ? stats.intel : base.intel + extra.intel,
                              effective ? stats.men : base.men + extra.men};
        static constexpr const char* labels[] = {"STR", "DEX", "VIT", "INT", "MEN"};
        for (int i = 0; i < 5; ++i) {
            const Rect box = R(284.0f + i * 36.0f, 80.0f, 34.0f, 34.0f);
            r.drawRect(box,phoneTouch()?phoneWell:Color{20,17,15,255});
            r.drawBorder(box,1,brass);
            centerLabel(r,R(284.0f+i*36.0f,83.0f,34.0f,12.0f),labels[i],brightGold);
            centerLabel(r,R(284.0f+i*36.0f,97.0f,34.0f,14.0f),std::to_string(values[i]),warmText);
        }
        static const char* kAiShort[4] = {"Atk", "Ast", "Heal", "Hold"};
        r.drawRect(R(286,122,174,80),phoneTouch()?phoneWell:Color{20,17,15,255});
        r.drawBorder(R(286,122,174,80),1,brass);
        textAt(294,132,"Role: "+std::string(ci==activePartyIdx_?"Leader":"Companion"),warmText);
        textAt(294,150,"AI:   "+std::string(kAiShort[static_cast<int>(shown.aiMode)&3]),brightGold);
        textAt(294,168,"Party: "+std::to_string(partyCount)+" / 3 Active",warmText);
        textAt(294,186,"HP: "+std::to_string(std::max(0,shown.hp))+"/"+std::to_string(shown.stats.maxHp),warmText);

        for (int i = 0; i < 3; ++i) {
            const auto row = pausePartyRow(i);
            const float cy = row.y;
            if(phoneTouch()) phoneButton(r,RP(row),"",i==pauseCursor_,partyPresent_[i]);
            else ironPanel(r,RP(row),false,!pauseMercPickerOpen_ && i==pauseCursor_);
            if (!partyPresent_[i]) {
                centerLabel(r,RP(row),"Empty Party Slot",Color{140,126,109,255});
                continue;
            }
            const Entity& pm = party_[i];
            const bool alive = pm.alive && pm.hp > 0;
            const RgbaImage* sheet = nullptr;
            PngiRecord piece{};
            r.drawRect(R(row.x+8,cy+10,42,42),{239,225,196,255});
            if (sprites_.getMiniPortraitSlice(pm.portraitIdx, sheet, piece) && sheet && piece.w && piece.h) {
                const auto tex = getSheetTex(r, *sheet);
                const float fit = std::min(42.0f / piece.w, 42.0f / piece.h);
                const float dw = piece.w * fit, dh = piece.h * fit;
                if (tex) r.drawTexture(tex, {float(piece.x), float(piece.y), float(piece.w), float(piece.h)},
                                       R(row.x+8+(42-dw)*0.5f, cy+10+(42-dh)*0.5f, dw, dh), false,
                                       alive ? Color{255, 255, 255, 255} : Color{150, 100, 100, 210});
            }
            textAt(row.x+56,cy+8,pauseLabel(pm.name,12)+" Lv."+std::to_string(pm.level),brightGold);
            auto role=R(row.x+row.w-64,cy+6,56,16);
            if(i==activePartyIdx_) badge(r,role,"Leader",phoneUi_);
            else if(phoneTouch() && alive) phoneButton(r,role,"Lead",true);
            else centerLabel(r,role,alive?(vp_.showControllerHints?"Lead (A)":"Set Lead"):"Fallen",alive?warmText:Color{255,138,122,255});
            vial(R(row.x+56,cy+24,194,14),"HP",std::max(0,pm.hp),pm.stats.maxHp,{127,29,29,255},{185,28,28,255});
            vial(R(row.x+56,cy+40,194,14),"MP",std::max(0,pm.mp),pm.stats.maxMp,{30,58,138,255},{37,99,235,255});
            const int curAi = static_cast<int>(pm.aiMode) & 3;
            for (int mode = 0; mode < 4; ++mode) {
                const auto pill = pausePartyAiPill(i, mode);
                const bool enabled=mode!=int(PartyAiMode::HealFocus) || knowsPrayer(pm);
                if(phoneTouch()) phoneButton(r,RP(pill),"",mode==curAi,enabled);
                else ironPanel(r,RP(pill),false,enabled && mode==curAi);
                centerLabel(r,RP(pill),enabled?kAiShort[mode]:"--",
                            !enabled?mutedText:mode==curAi?brightGold:phoneTouch()?warmText:Color{160,148,132,255});
            }
        }
        if (phoneTouch()) phoneInset(r,RP(pauseReserveRow)); else ironPanel(r,RP(pauseReserveRow),true,!pauseMercPickerOpen_ && pauseCursor_==3);
        centerLabel(r,R(286,218,174,18),"Manage Reserve",brightGold);
        centerLabel(r,R(286,238,174,16),std::to_string(mercenaries_.occupiedCount())+" / 15 Mercenaries",warmText);
        if(phoneTouch()) phoneButton(r,R(316,255,114,20),"Open Reserve");
        else keycap(r,R(330,256,86,18),vp_.showControllerHints?"Open (Y)":"Open Reserve");
        if (pauseMercPickerOpen_) {
            if (phoneTouch()) {
                r.drawRect(R(0,0,480,320),{8,5,3,195});
                const auto box=R(32,31,416,258);
                phonePanel(r,box,true);
                divider(r,box.x+box.w/2,box.y+36*uiScale,box.w*.46f);
            } else drawRoundRect(36.0f, 36.0f, 408.0f, 248.0f);
            const int targetSlot = reserveTargetSlot();
            r.drawText(ox + 48.0f * uiScale, oy + 46.0f * uiScale, 1,
                       "RESERVE MERCENARIES", kInkGold);
            // Clickable Slot 2/3 toggle + Close button
            if (mercenaries_.occupiedCount() > 0) {
                r.drawRect(R(278.0f, 44.0f, 96.0f, 18.0f), {48, 34, 24, 240});
                r.drawBorder(R(278.0f, 44.0f, 96.0f, 18.0f), 1.0f, kInkGold);
                if(phoneTouch()) phoneButton(r,R(278,44,96,18),"");
                centerLabel(r, R(278.0f, 44.0f, 96.0f, 18.0f),
                            "Slot " + std::to_string(targetSlot + 1) + " <>", kInkLight);
            }
            r.drawRect(RP(reserveClose), {98, 32, 28, 240});
            r.drawBorder(RP(reserveClose), 1.0f, {220, 120, 110, 255});
            if(phoneTouch()) phoneButton(r,RP(reserveClose),"Close");
            else centerLabel(r, RP(reserveClose), "CLOSE", kInkLight);

            const ReserveRows reserveRows(mercenaries_);
            if (reserveRows.count == 0) {
                r.drawText(ox + 64.0f * uiScale, oy + 128.0f * uiScale, 1, "No mercenaries in Wait Room.", kInkLight);
                r.drawText(ox + 64.0f * uiScale, oy + 144.0f * uiScale, 1, "Use a Mercenary Seal from Bag.", {196, 181, 155, 255});
            } else {
                for (int row = 0; row < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++row) {
                    const auto cell = reserveCell(row);
                    const bool sel = row == pauseMercCursor_;
                    r.drawRect(RP(cell), {32,24,19,225});
                    if (row >= reserveRows.count) {
                        textAt(cell.x + 48, cell.y + 11, "---", Color{170,150,127,255});
                        continue;
                    }
                    if(phoneTouch()) phoneButton(r,RP(cell),"",sel);
                    else if (sel) drawSelection(RP(cell));
                    const auto& rm = mercenaries_.reserveSlots()[reserveRows.indices[row]];
                    const RgbaImage* sheet = nullptr;
                    PngiRecord piece{};
                    r.drawRect(R(cell.x+3,cell.y+3,24,24),parchment);
                    if (sprites_.getMiniPortraitSlice(rm.entity.portraitIdx, sheet, piece) && sheet && piece.w && piece.h) {
                        const auto tex = getSheetTex(r, *sheet);
                        const float fit = std::min(24.0f / piece.w, 24.0f / piece.h);
                        const float dw = piece.w * fit, dh = piece.h * fit;
                        if (tex) r.drawTexture(tex, {float(piece.x), float(piece.y), float(piece.w), float(piece.h)},
                                               R(cell.x+3+(24-dw)*0.5f, cell.y+3+(24-dh)*0.5f, dw, dh), false, {255,255,255,255});
                    }
                    const size_t rcChars = std::max<size_t>(8, static_cast<size_t>(88.0f * uiScale / 6.0f));
                    textAt(cell.x+30, cell.y+5, pauseLabel(rm.entity.name, rcChars), sel ? kInkGold : kInkLight);
                    textAt(cell.x+30, cell.y+17, "Lv." + std::to_string(rm.entity.level) + (rm.blessed ? " *" : ""), kInkLight);
                }
                const auto& picked = mercenaries_.reserveSlots()[reserveRows.indices[std::clamp(pauseMercCursor_, 0, reserveRows.count - 1)]].entity;
                const auto info = pauseLabel(picked.name, 14) + " " + pauseLabel(db_.className(picked.classId), 14)
                                + "  HP " + std::to_string(picked.hp) + "  MP " + std::to_string(picked.mp);
                textAt(48, 248, info, kInkGold);
            }
            r.drawText(ox + 48.0f * uiScale, oy + 264.0f * uiScale, 1,
                       vp_.showControllerHints
                           ? (reserveRows.count == 0 ? "A / B: CLOSE" : "A: SWAP  LEFT/RIGHT: SLOT  B: CLOSE")
                           : (reserveRows.count == 0 ? "Tap Close" : "Tap mercenary to swap"),
                       {196, 181, 155, 255});
        }
    } else if (pauseTab_ == 4) {
        const auto questTex=getSheetTex(r,sprites_.questSheet());
        auto bulletin=[&](PauseUiRect row,bool selected,const QuestMetaInfo& meta,bool done,const std::string& progress) {
            auto box=RP(row);
            if(phoneTouch()) phoneButton(r,box,"",selected);
            else ironPanel(r,box,false,selected);
            if (phoneTouch() && !pauseQuestShowCompleted_ &&
                trackedQuest_==meta.questId)
                r.drawRect(R(row.x+3,row.y+7,3,24),positiveInk);
            if(questTex) r.drawTexture(questTex,done?Rect{376,389,12,15}:Rect{356,389,10,15},
                R(row.x+10.0f,row.y+11.0f,done?12.0f:10.0f,15.0f),false,{255,255,255,255});
            if(meta.isMainQuest) badge(r,R(row.x+28.0f,row.y+9.0f,40.0f,19.0f),"MAIN",phoneUi_);
            const float tx=meta.isMainQuest?(row.x+74.0f):(row.x+30.0f);
            textAt(tx,row.y+14.0f,pauseLabel(meta.title,int((row.x+row.w-94.0f-tx)*uiScale/6)),selected?brightGold:warmText);
            const Rect count=R(row.x+row.w-86,row.y+9,78,19);
            if (phoneTouch()) centerLabel(r,count,progress,selected?brightGold:warmText);
            else keycap(r,count,progress);
        };
        panel(R(10, 34, 130, 20), !pauseQuestShowCompleted_);
        panel(R(146, 34, 150, 20), pauseQuestShowCompleted_);
        if(phoneTouch()) phoneGlyph(r,phone_art::Scroll,ox+17*uiScale,oy+37*uiScale,uiScale);
        else if(questTex) r.drawTexture(questTex,{142,428,39,39},R(14,34,19,19),false,{255,255,255,255});
        const auto& visComp = completedJournalIds();
        r.drawText(ox + 38.0f * uiScale, oy + 40.0f * uiScale, 1,
                   "Active (" + std::to_string(visActive.size()) + ")",
                   !pauseQuestShowCompleted_ ? kInkGold : kInkLight);
        r.drawText(ox + 156.0f * uiScale, oy + 40.0f * uiScale, 1,
                   "Completed (" + std::to_string(visComp.size()) + ")",
                   pauseQuestShowCompleted_ ? kInkGold : kInkLight);
        const char* qHint = vp_.showControllerHints ? "L/R:Tab <-/->:List" : "Tap tab to switch";
        const float qHintX = std::max(300.0f, 468.0f - (6.0f * static_cast<float>(std::strlen(qHint)) / std::max(0.5f, uiScale)));
        textAt(qHintX, 40, qHint, Color{196,181,155,255});
        if (!phoneTouch()) ironPanel(r,R(10,60,460,232),false);
        const int columns=std::max(10,int(324*uiScale/6));
        auto& layout=journalLayout_;
        auto prepareDetail=[&](const QuestMetaInfo& meta,const std::vector<std::string>& objLines,bool isComp) {
            layout.id=meta.questId;
            layout.main=meta.isMainQuest;
            layout.language=languageId_;
            layout.columns=columns;
            layout.completed=isComp;
            layout.title=pauseLabel(meta.title,int(193*uiScale/6));
            const auto rw=db_.questRewards(meta.questId,party_[0].classId);
            layout.reward=std::to_string(rw.gold)+" G  "+std::to_string(rw.exp)+" EXP";
            layout.lines.clear();
            auto append=[&](const std::string& value) {
                auto part=wrapDialogLines(value,columns,int(value.size())+1);
                for(auto& line:part) layout.lines.push_back(std::move(line));
            };
            if(isComp) append("[COMPLETED]");
            else for(const auto& objective:objLines) append(objective);
            layout.notesStart=layout.lines.size();
            append(meta.summary.empty() && isComp?meta.completeSummary:meta.summary);
        };
        auto drawQuestDetailBox=[&]() {
            const auto& lines=layout.lines;
            const auto notesStart=layout.notesStart;
            const auto scroll=R(44,32,392,260);
            if (phoneTouch()) r.drawRect(R(0,0,480,320),{8,5,3,195});
            if (phoneTouch()) phonePanel(r,scroll,true);
            else ironPanel(r,scroll,true);
            badge(r,R(62,45,86,17),layout.main?"MAIN QUEST":"SIDE QUEST",phoneUi_);
            textAt(156,50,layout.title,brightGold);
            if (phoneTouch()) phoneInset(r,R(62,68,340,146)); else ironInset(r,R(62,68,340,146),false);
            if (phoneTouch()) phoneInset(r,R(62,222,340,24)); else ironPanel(r,R(62,222,340,24),false);
            textAt(72,230,"Completion Rewards",brightGold);
            if(tUi1) r.drawTexture(tUi1,{3,36,17,11},R(210,229,17,11),false,{255,255,255,255});
            centerLabel(r,R(232,223,164,22),layout.reward,warmText);
            const float step = std::max(12.0f, 14 * uiScale);
            const int visible = std::max(1, int(138 * uiScale / step));
            pauseQuestMaxScroll_ = std::max(0, int(lines.size()) - visible);
            const int first = std::min(pauseQuestScroll_, pauseQuestMaxScroll_);
            r.setClip(R(66,72,332,138));
            for (int i = first; i < std::min(int(lines.size()), first + visible); ++i) {
                const auto index = static_cast<size_t>(i);
                float y=oy+74*uiScale+(i-first)*step;
                if (phoneTouch() && index>=notesStart && int(notesStart)>first) y+=4*uiScale;
                if(index<notesStart) r.drawRect({ox+66*uiScale,y-1,332*uiScale,step},{32,44,38,255});
                r.drawText(ox+70*uiScale,y,1,lines[index],index<notesStart?positiveInk:warmText);
            }
            r.clearClip();
            // Geometric arrows also work on builds without a caret glyph.
            auto arrow = [&](float y, bool up) {
                panel(R(408, y, 20, 22), true);
                for (int j = 0; j < 5; ++j)
                    r.drawRect(R(417-j, y + (up ? 8+j : 12-j), 2+2*j, 1.5f), kInkGold);
            };
            if (first > 0) arrow(108, true);
            if (first < pauseQuestMaxScroll_) arrow(154, false);
            if(phoneTouch()) {
                if (!layout.completed)
                    phoneButton(r,RP(questTrack),trackedQuest_==layout.id?"Untrack":"Track",trackedQuest_==layout.id);
                phoneButton(r,RP(questDetailOk),"Close",true);
            }
            else {
                ironPanel(r,RP(questDetailOk),false,true);
                centerLabel(r,RP(questDetailOk),vp_.showControllerHints?"OK (A)":"Close",warmText);
            }
        };
        auto drawListArrow = [&](const PauseUiRect& pr, bool up) {
            panel(RP(pr), true);
            const float cx = pr.x + pr.w * 0.5f;
            const float cy = pr.y + pr.h * 0.5f;
            for (int j = 0; j < 5; ++j) {
                r.drawRect(R(cx - j, cy + (up ? (-3 + j) : (3 - j)), 1 + 2 * j, 1.5f), kInkGold);
            }
        };
        if (!pauseQuestShowCompleted_) {
            if (visActive.empty()) {
                r.drawText(ox + 150.0f * uiScale, oy + 128.0f * uiScale, 1, "No active quests.", mutedText);
            } else {
                const int qStart = pauseQuestFirst(pauseCursor_);
                const size_t qEnd = std::min(visActive.size(), static_cast<size_t>(qStart) + kPauseQuestRows);
                const bool showRail = (visActive.size() > kPauseQuestRows);
                for (size_t i = static_cast<size_t>(qStart); !pauseDetailOpen_ && i < qEnd; ++i) {
                    const auto& q = quests_.active[visActive[i]];
                    QuestMetaInfo meta = db_.questMeta(q.questId);
                    PauseUiRect row = pauseQuestRow(static_cast<int>(i) - qStart);
                    if (showRail) row.w = 418.0f;
                    std::string progress=q.complete?"DONE":"Active";
                    if(meta.objectives.size()>1) {
                        int doneObj = 0;
                        for (size_t oi = 0; oi < meta.objectives.size() && oi < q.objProgress.size(); ++oi) {
                            const auto& obj = meta.objectives[oi];
                            const int req = std::max<int>(1, obj.requiredCount);
                            const int cur = (meta.completeType==4 || meta.completeType==3 || obj.completionEventId>=0)
                                ? static_cast<int>(q.objProgress[oi]) : inventory_.itemCount(obj.targetId);
                            if (cur >= req) ++doneObj;
                        }
                        progress = (q.complete?"DONE ":"") + std::to_string(doneObj) + "/" + std::to_string(meta.objectives.size());
                    } else if(!meta.objectives.empty() && q.objProgress.size()>0) {
                        const auto& obj=meta.objectives[0];
                        int n=(meta.completeType==4 || meta.completeType==3 || obj.completionEventId>=0)
                            ? q.objProgress[0] : inventory_.itemCount(obj.targetId);
                        if(meta.completeType==0) n=q.complete?1:0;
                        if((meta.completeType==3 || meta.completeType==4) && n==0 && meta.objectives.size()==1) n=q.progress;
                        progress=(q.complete?"DONE ":"")+std::to_string(std::min(n,std::max<int>(1,obj.requiredCount)))+"/"+std::to_string(std::max<int>(1,obj.requiredCount));
                    }
                    bulletin(row,int(i)==pauseCursor_,meta,q.complete,progress);
                }
                if (!pauseDetailOpen_ && showRail) {
                    if (qStart > 0) drawListArrow(pauseQuestListUp, true);
                    if (qEnd < visActive.size()) drawListArrow(pauseQuestListDown, false);
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(visActive.size())) {
                    const auto& q = quests_.active[visActive[pauseCursor_]];
                    if(layout.id!=q.questId || layout.completed!=pauseQuestShowCompleted_ ||
                       layout.columns!=columns || layout.language!=languageId_) {
                        QuestMetaInfo meta = db_.questMeta(q.questId);
                        std::vector<std::string> objs;
                        for (size_t oi = 0; oi < std::min<size_t>(meta.objectives.size(), q.objProgress.size()); ++oi) {
                            const auto& obj = meta.objectives[oi];
                            std::string nm = (meta.completeType == 4) ? db_.monsterName(obj.targetId) :
                            (meta.completeType == 3 || meta.completeType == 0) ? db_.npcName(obj.targetId) : db_.itemName(obj.targetId);
                            if (nm.empty() || nm == meta.title) nm = "Progress";
                            uint16_t cur = (meta.completeType == 4 || meta.completeType == 3 || obj.completionEventId >= 0) ? q.objProgress[oi] : static_cast<uint16_t>(inventory_.itemCount(obj.targetId));
                            if(meta.completeType==0) cur=q.complete?1:0;
                            if((meta.completeType==3 || meta.completeType==4) && !cur && meta.objectives.size()==1) cur=q.progress;
                            objs.push_back(nm + " " + std::to_string(std::min<int>(cur,std::max<int>(1,obj.requiredCount))) + "/" + std::to_string(std::max<int>(1, obj.requiredCount)));
                        }
                        if (meta.completeType == 2 && meta.endNpcId >= 0) {
                            objs.push_back("To " + db_.npcName(meta.endNpcId));
                            if (meta.targetMapId >= 0) objs.push_back(db_.mapName(meta.targetMapId));
                        }
                        prepareDetail(meta, objs, false);
                    }
                    drawQuestDetailBox();
                }
            }
        } else {
            const auto& comp = visComp;
            if (comp.empty()) {
                r.drawText(ox + 138.0f * uiScale, oy + 128.0f * uiScale, 1, "No completed quests.", mutedText);
            } else {
                const int qStart = pauseQuestFirst(pauseCursor_);
                const size_t qEnd = std::min(comp.size(), static_cast<size_t>(qStart) + kPauseQuestRows);
                const bool showRail = (comp.size() > kPauseQuestRows);
                for (size_t i = static_cast<size_t>(qStart); !pauseDetailOpen_ && i < qEnd; ++i) {
                    QuestMetaInfo meta = db_.questMeta(comp[i]);
                    PauseUiRect row = pauseQuestRow(static_cast<int>(i) - qStart);
                    if (showRail) row.w = 418.0f;
                    bulletin(row,int(i)==pauseCursor_,meta,true,"DONE");
                }
                if (!pauseDetailOpen_ && showRail) {
                    if (qStart > 0) drawListArrow(pauseQuestListUp, true);
                    if (qEnd < comp.size()) drawListArrow(pauseQuestListDown, false);
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(comp.size())) {
                    if(layout.id!=comp[pauseCursor_] || layout.completed!=pauseQuestShowCompleted_ ||
                       layout.columns!=columns || layout.language!=languageId_) {
                        QuestMetaInfo meta = db_.questMeta(comp[pauseCursor_]);
                        prepareDetail(meta, {}, true);
                    }
                    drawQuestDetailBox();
                }
            }
        }
    } else {
        // SYSTEM (with < Slot N > touch switcher + slot summary preview)
        const std::string slotNum = pauseSaveSlot_ == kAutoSaveSlot ? "AUTO" : ("S" + std::to_string(pauseSaveSlot_ + 1));
        const SaveSlotSummary& sum = saveSlotSummaries_[static_cast<size_t>(std::clamp(pauseSaveSlot_, 0, 3))];
        const std::string sumLabel = sum.exists
            ? ("Lv." + std::to_string(sum.heroLevel) + " " + pauseLabel(db_.mapName(static_cast<uint16_t>(sum.mapId)), 11))
            : "Empty";
        if (pauseDetailOpen_) {
            drawRoundRect(52, 30, 338, 216);
            const bool quitting = systemPage_ == SystemPage::Root;
            const auto prompt = quitting ? std::string("Return to title without saving?") :
                (pauseCursor_ == 0 ? "Overwrite slot " : "Load slot ") + slotNum + "?";
            r.drawText(ox + 84 * uiScale, oy + 86 * uiScale, 1, prompt, kInkGold);
            if (!quitting)
                r.drawText(ox + 84 * uiScale, oy + 109 * uiScale, 1, sumLabel, kInkLight);
            drawButton(RP(systemCancel));
            drawButton(RP(systemConfirm), true);
            r.drawText(ox + 103 * uiScale, oy + 162 * uiScale, 1, vp_.showControllerHints ? "B: CANCEL" : "CANCEL", kInkLight);
            r.drawText(ox + 255 * uiScale, oy + 162 * uiScale, 1, vp_.showControllerHints ? "A: CONFIRM" : "CONFIRM", kInkLight);
            return;
        }
        static constexpr const char* rootLabels[] = {"SAVE", "HELP", "SETTINGS", "MAIN MENU"};
        const bool slots = systemPage_ == SystemPage::Slots;
        if (systemPage_ != SystemPage::Root)
            textAt(199, 32, slots ? "SAVE / LOAD" : "SETTINGS", brightGold);
        if (slots) textAt(103, 149, vp_.showControllerHints ? "LEFT / RIGHT: SLOT    A: SELECT" : "Tap < > to choose slot", mutedText);
        const bool root=systemPage_==SystemPage::Root;
        const auto plates=root?getSheetTex(r,sprites_.titleSheet()):TextureHandle{};
        if(root) {
            ironPanel(r,R(14,42,264,240),false);
            ironPanel(r,R(288,42,178,240));
            const auto gear=getSheetTex(r,sprites_.mainMenuSheet());
            if(gear) r.drawTexture(gear,{243,331,45,45},R(298,52,18,18),false,{255,255,255,255});
            textAt(320,57,"Current Settings",brightGold);
            r.drawRect(R(296,74,162,1),brass);
            if(systemDisplay_.preset>=0) {
                const auto& display=systemDisplay_;
                textAt(300,90,display.preset==2?"Display  3:2 480x320":display.preset==1?"Display  Zoom H:192":"Display  512x384",warmText);
                textAt(300,114,display.smooth?"Filter   Smooth":"Filter   Crisp",warmText);
                textAt(300,138,display.fps?"FPS      ON":"FPS      OFF",warmText);
            } else {
                textAt(300,90,"BGM " + std::to_string(bgmVolume_) + "%  SFX " + std::to_string(sfxVolume_) + "%",warmText);
                textAt(300,114,pauseLabel(sumLabel,22),warmText);
                textAt(300,138,"Filter   Crisp",warmText);
            }
            textAt(300,162,"Speed    "+std::to_string(gameSpeed_)+"x",warmText);
            textAt(300,186,languageId_?"Language Francais":"Language English",warmText);
            textAt(300,210,"Save     "+slotNum,brightGold);
        }
        for (int s = 0; s < systemRowCount(); ++s) {
            const auto row = pauseSysRowRect(s,root);
            const bool sel = s == pauseCursor_;
            if(root && plates) {
                r.drawTexture(plates,sourceRect(sel?carnia::wood:carnia::stone),RP(row),false,{255,255,255,255});
                if(sel) {
                    r.drawBorder(RP(row),1,focusTeal);
                    centerLabel(r,R(row.x,row.y+1,row.w,row.h),rootLabels[s],paperInk);
                }
                centerLabel(r,RP(row),rootLabels[s],sel?Color{255,247,228,255}:Color{43,26,16,255});
                continue;
            }
            drawListRow(row, sel);
            std::string label;
            if (slots) {
                label = std::string(s == 0 ? "Save" : "Load") + " (Slot " + slotNum + ": " + sumLabel + ")";
                for (int direction : {-1, 1}) {
                    const auto arrow = pauseSlotArrow(s, direction);
                    drawButton(RP(arrow));
                    textAt(arrow.x + 10, arrow.y + 9, direction < 0 ? "<" : ">", kInkLight);
                }
            } else if (systemPage_ == SystemPage::Settings) {
                switch (s) {
                case 0: label = "Game Speed: " + std::to_string(gameSpeed_) + "x"; break;
                case 1: label = vp_.hasSecondScreen ? "Display: Cycle Preset" : "Target FPS: " + std::to_string(targetFps_); break;
                case 2: label = languageId_ == 0 ? "Language: English" : "Language: Francais"; break;
                case 3: label = phoneUi_ ? "Sound >" : isAudioMuted() ? "Audio: OFF" : "Audio: ON"; break;
                }
            } else {
                label = rootLabels[s];
            }
            const int scale = systemPage_ == SystemPage::Root ? 2 : 1;
            // Row positions scale with the viewport, bitmap glyphs use integer pixels.
            const float right = slots ? pauseSlotArrow(s, -1).x : row.x + row.w;
            const float available = (right - row.x - 12) * uiScale;
            label = pauseLabel(label, static_cast<size_t>(available / (6 * scale)));
            const float cx = ox + (row.x + right) * uiScale * 0.5f;
            const float cy = oy + (row.y + row.h * 0.5f) * uiScale;
            r.drawText(std::round(cx - 3.0f * scale * label.size()), std::round(cy - 4 * scale),
                       scale, label, slots && s==1 && !sum.exists ? Color{145,133,117,255} : sel ? Color{255,252,222,255} : kInkLight);
        }
        if (systemPage_ != SystemPage::Root) {
            drawButton(RP(systemBack));
            textAt(systemBack.x + 40, systemBack.y + 9, vp_.showControllerHints ? "B: BACK" : "BACK", kInkLight);
        }
    }
}

bool GameApp::saveSlot(int slot0to3) {
    if (!canManualSaveSlot(slot0to3)) return false;
    if (!writeSlotInternal(slot0to3)) return false;
    if (phoneUi_ && (checkpointSlot_ < 0 || checkpointSlot_ == slot0to3)) bindCheckpoint(slot0to3);
    return true;
}

void GameApp::bindCheckpoint(int slot) {
    checkpointSlot_ = phoneUi_ && canManualSaveSlot(slot) ? slot : -1;
    pendingAutoSave_ = false;
    autoSaveCooldownSec_ = 0.f;
}

void GameApp::queueCheckpoint() {
    if (phoneUi_ && checkpointSlot_ >= 0) pendingAutoSave_ = true;
}

void GameApp::processCheckpoint() {
    if (!pendingAutoSave_ || checkpointSlot_ < 0 || mode_ != AppMode::Gameplay ||
        events_.active || eventCombatActive_ || !party_[activePartyIdx_].alive) return;
    for (const auto& m : monsters_)
        if (m.isBoss && m.alive && (m.aggroed || m.eventCombatant)) return;
    if (writeSlotInternal(checkpointSlot_)) {
        pendingAutoSave_ = false;
        eventTipToast_ = "Auto-saved S" + std::to_string(checkpointSlot_ + 1);
        if (legacyExportFailed_) eventTipToast_ += " (legacy export failed)";
    } else {
        autoSaveCooldownSec_ = 10.f;
        eventTipToast_ = "Auto-save failed. Retrying...";
    }
    eventTipTimer_ = 2.f;
}

void GameApp::autoSave(bool force) {
    if (phoneUi_) return; // Dedicated suspend slot belongs to the handheld port.
    if (mode_ == AppMode::Title || mode_ == AppMode::ClassSelect || mode_ == AppMode::GameOver) return;
    if (!force && autoSaveCooldownSec_ > 0.0f) {
        pendingAutoSave_ = true;
        return;
    }
    if (writeSlotInternal(kAutoSaveSlot)) {
        autoSaveCooldownSec_ = 15.0f;
        pendingAutoSave_ = false;
    }
}

bool GameApp::writeSlotInternal(int slot0to3) {
    legacyExportFailed_ = false;
    if (slot0to3 < 0 || slot0to3 >= 4) return false;
    NativeSaveState st;
    st.mapId = map_.mapId();
    st.heroX = party_[activePartyIdx_].pos.x;
    st.heroY = party_[activePartyIdx_].pos.y;
    st.gold = inventory_.gold;
    st.shortcutPage = shortcutPage_;
    st.activePartyIdx = activePartyIdx_;
    st.party = party_;
    st.absentStoryMembers = absentStoryMembers_;
    st.pendingQuestItems = pendingQuestItems_;
    for (const auto& m : monsters_) {
        if (!m.eventCombatant || !m.alive || m.hp <= 0 || m.faction != 1) continue;
        const auto tile = [](float p) { return static_cast<uint8_t>(std::clamp(int(p / 16), 0, 255)); };
        st.storyEnemies.push_back({m.refId, tile(m.pos.x), tile(m.pos.y), m.hp});
    }
    if (hasSavedMainHero_) {
        st.prologue = {true, savedMainHero_, savedHeroEquip_, savedHeroEquipItems_,
                       savedHeroShortcuts_, savedHeroPage_};
    }
    st.tombstones.clear();
    for (const auto& tb : groundLoot_.tombstones()) {
        if (tb.active) st.tombstones.push_back({tb.mapId, tb.mercSlot, tb.pos.x, tb.pos.y});
    }
    st.partyPresent = partyPresent_;
    st.inventory = inventory_;
    st.quests = quests_.active;
    st.storyFlags.assign(events_.flags.begin(), events_.flags.end());
    st.completedEvents.assign(events_.completedEvents.begin(), events_.completedEvents.end());
    st.completedQuests.assign(quests_.completed.begin(), quests_.completed.end());
    st.persistentNpcs = persistentNpcs_;
    st.reserveMercenaries = mercenaries_.reserveSlots();
    st.recipeBookBits = recipeBookBits_;
    st.worldMapVisited = worldMapVisited_;
    // The native slot is authoritative. Never publish a newer fallback on a failed save.
    if (!NativeSave::saveAtomic(slotPath(slot0to3), st)) {
        refreshSaveSlotSummaries();
        return false;
    }
    // Also export 1:1 encrypted save%d.dat for original-binary interoperability
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    legacyExportFailed_ = !NativeSave::saveOriginalSaveDat(legacy, st, static_cast<uint8_t>(slot0to3));
    refreshSaveSlotSummaries();
    return true;
}

bool GameApp::loadSlot(int slot0to3) {
    if (slot0to3 < 0 || slot0to3 >= 4) return false;
    NativeSaveState st;
    if (!readSlotState(slot0to3, st)) return false;
    if (!map_.loadMap(resDir_, st.mapId, db_, audio_)) return false;
    revivalQuote_ = -1;
    eventTipToast_.clear();
    eventTipTimer_ = 0.0f;
    party_ = st.party;
    absentStoryMembers_ = std::move(st.absentStoryMembers);
    pendingQuestItems_ = std::move(st.pendingQuestItems);
    pendingQuestItems_.erase(std::remove_if(pendingQuestItems_.begin(), pendingQuestItems_.end(),
        [](uint16_t id) { return GameDatabase::isBackpackItem(id); }), pendingQuestItems_.end());
    retryGrantSec_ = 0.0f;
    partyPresent_ = st.partyPresent;
    inventory_ = st.inventory;
    inventory_.bindDatabase(db_);
    shortcutPage_ = st.shortcutPage == 6 ? 6 : 0;
    // Previous builds used the party slot as the class and five flat 10s.
    // Only migrate that exact, untrained template. Never reset an invested build.
    for (int i = 1; i < 3; ++i) {
        const Entity& old = st.party[i];
        if (!old.refId || old.name.empty() || old.name != db_.npcName(old.refId)) continue;
        const auto& base = old.baseStats;
        if (old.classId == i && old.skillLevels.empty() && base.str == 10 && base.dex == 10 &&
            base.vit == 10 && base.intel == 10 && base.men == 10 && base.luk == 10 &&
            initStoryMember(i,old.refId,party_[i],inventory_.equipped[i],inventory_.equippedItems[i])) {
            auto& member = party_[i];
            member.level = old.level;
            member.exp = old.exp;
            member.hp = old.hp;
            member.mp = old.mp;
            member.storedShortcuts = old.storedShortcuts;
            member.statPoints = old.statPoints;
            member.skillPoints = std::max(old.skillPoints, std::max(0, old.level - 1));
            for (int slot = 0; slot < Inventory::kEquipSlots; ++slot) {
                if (!st.inventory.equipped[i][slot]) continue;
                inventory_.equipped[i][slot] = st.inventory.equipped[i][slot];
                inventory_.equippedItems[i][slot] = st.inventory.equippedItems[i][slot];
            }
        }
        // A deprecated build retained a departed story actor in the inactive slot.
        if (!partyPresent_[i]) {
            absentStoryMembers_.push_back({party_[i], inventory_.equipped[i], inventory_.equippedItems[i]});
            party_[i] = Entity{};
            inventory_.equipped[i] = {};
            inventory_.equippedItems[i] = {};
        }
    }
    // Both save formats omit runtime roles. Entity defaults to Monster, which
    // would select MONDATABASE instead of the party formulas on recompute.
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        Entity& member = party_[i];
        member.kind = i == 0 ? EntityKind::Hero : EntityKind::Ally;
        member.faction = 0;
        member.id = i == 0 ? 1u : static_cast<uint32_t>(10 + i);
        member.alive = member.hp > 0;
        if (member.aiMode==PartyAiMode::HealFocus && !knowsPrayer(member)) member.aiMode=PartyAiMode::Assist;
        member.state = member.alive ? CharState::Idle : CharState::Dead;
    }
    for (auto& slot : st.reserveMercenaries) {
        slot.entity.kind = EntityKind::Ally;
        slot.entity.faction = 0;
    }
    activePartyIdx_ = std::clamp(st.activePartyIdx, 0, 2);
    if (!partyPresent_[activePartyIdx_]) activePartyIdx_ = 0;
    if (!party_[activePartyIdx_].alive) {
        for (int i=0;i<3;++i) if (partyPresent_[i] && party_[i].alive) {
            activatePartyBar(i);
            break;
        }
    }
    events_.reset();
    for (uint16_t f : st.storyFlags) events_.flags.insert(f);
    for (uint16_t ev : st.completedEvents) events_.completedEvents.insert(ev);
    quests_.active = st.quests;
    completedQuestScratch_.clear();
    completedQuestHash_ = 0;
    quests_.completed.clear();
    for (uint16_t q : st.completedQuests) quests_.completed.insert(q);
    if (!quests_.restoreDeliveries(inventory_, db_)) {
        eventTipToast_ = "Quest bag full. Free a slot and reload.";
        noticeElapsed_ = 0.0f;
        eventTipTimer_ = 4.0f;
    }
    // Old builds accepted Tanner Chess's quest without its preparation bundle.
    if (quests_.questState(3) == 1 && !inventory_.itemCount(34) && !inventory_.itemCount(35) &&
        std::none_of(inventory_.storage.begin(), inventory_.storage.end(),
                     [](const ItemStack& s) { return s.itemId == 34 || s.itemId == 35; })) {
        if (inventory_.addItem(34, 1, &db_)) inventory_.gold += ShopSession::kRepairFlatPrice;
    }
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
    persistentNpcs_ = st.persistentNpcs;
    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
    events_.restoreActorVisibility(db_, hiddenMapActors_);
    guide_={};
    trackedQuest_=-1;
    defeatedEventMonsters_.clear();
    hiddenActorNames_.clear();
    npcs_.clear();
    monsters_.clear();
    clearCombatPools();
    dismissSummon();
    groundLoot_.clearAll();
    for (const auto& tb : st.tombstones) {
        groundLoot_.addDeadMercenary(tb.mapId, tb.mercSlot, {tb.x, tb.y});
    }
    shop_.close();
    mixture_.close();
    mercenaries_.clear();
    pauseMercCursor_ = 0;
    pauseMercPickerOpen_ = false;
    recipeBookBits_ = st.recipeBookBits;
    worldMapVisited_ = st.worldMapVisited;
    mercenaries_.reserveSlotsMutable() = st.reserveMercenaries;
    if (map_.mapId() >= 0 && map_.mapId() < 256) worldMapVisited_[static_cast<size_t>(map_.mapId())] = 1;
    eventCombatActive_ = false;
    hasSavedEventBlockParty_ = false;
    prologueBlockActive_ = (st.prologue.present && party_[0].refId == 283u);
    hasSavedMainHero_ = st.prologue.present;
    resetOutOfCombatTimer();
    savedMainHero_ = st.prologue.hero;
    savedMainHero_.faction = 0;
    savedHeroEquip_ = st.prologue.equipment;
    savedHeroEquipItems_ = st.prologue.equipmentItems;
    savedHeroShortcuts_ = st.prologue.shortcuts;
    savedHeroPage_ = st.prologue.page == 6 ? 6 : 0;
    menuCharIdx_ = activePartyIdx_;
    pauseSkillAction_ = -1;
    cameraOverrideActive_ = false;
    mapEffectMode_ = 0;
    fadeAlpha_ = 0.0f;
    fadeTarget_ = 0.0f;
    flashAlpha_ = 0.0f;
    portalCooldownSec_ = 1.5f;
    party_[activePartyIdx_].pos = map_.collision().findNearestWalkable({st.heroX, st.heroY});
    party_[activePartyIdx_].prevPos = party_[activePartyIdx_].pos;
    map_.markPortalArrival(party_[activePartyIdx_].pos);
    for (int i = 0; i < 3; ++i) {
        if (i != activePartyIdx_ && partyPresent_[i]) {
            party_[i].pos = party_[activePartyIdx_].pos;
            party_[i].prevPos = party_[i].pos;
        }
    }
    // Fallback for older saves without TMB1: reconstruct missing tombstones for fallen allies.
    for (int pi = 1; pi < 3; ++pi) {
        if (!partyPresent_[pi] || party_[pi].alive) continue;
        bool foundTb = false;
        for (const auto& tb : groundLoot_.tombstones()) {
            if (tb.active && tb.mercSlot == static_cast<int8_t>(pi)) { foundTb = true; break; }
        }
        if (!foundTb) {
            groundLoot_.addDeadMercenary(map_.mapId(), static_cast<int8_t>(pi), party_[activePartyIdx_].pos);
        }
    }
    recomputePartyStats();
    if (!st.storyEnemies.empty()) {
        const auto* monsters = db_.table(TableId::MONDATABASE);
        const auto cb = makeEventCallbacks();
        for (const auto& enemy : st.storyEnemies) {
            if (!monsters || enemy.refId >= monsters->rowCount ||
                enemy.x >= map_.data().width || enemy.y >= map_.data().height) continue;
            cb.onSpawnActor(1, enemy.refId, enemy.x, enemy.y, true, true);
            auto& m = monsters_.back();
            m.hp = std::min(enemy.hp, m.stats.maxHp);
        }
    }
    populateMapEntities(map_.mapId());
    spaceArrivingParty();
    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
    setMode(AppMode::Gameplay);
    // Continue and SYS have separate cursors. Only a successful load changes the target.
    if (phoneUi_) {
        pauseSaveSlot_ = slot0to3;
        bindCheckpoint(slot0to3);
    }
    return true;
}

bool GameApp::deleteSlot(int slot0to3) {
    if (slot0to3 < 0 || slot0to3 >= 4 || !slotExists(slot0to3)) return false;
    std::error_code ec;
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    // Remove the fallback first so a failed deletion cannot expose an older save.
    const auto nativePath = slotPath(slot0to3);
    std::filesystem::remove(legacy, ec);
    if (!ec) std::filesystem::remove(nativePath, ec);
    const bool gone = !ec && !std::filesystem::exists(nativePath, ec) && !ec &&
                      !std::filesystem::exists(legacy, ec) && !ec;
    refreshSaveSlotSummaries();
    if (gone && phoneUi_) {
        if (slot0to3 == checkpointSlot_) bindCheckpoint(-1);
        if (pauseSaveSlot_ >= visibleSaveSlots()) pauseSaveSlot_ = 0;
    }
    return gone;
}

FocusOverlayRect GameApp::getTopCursorOverlay() const {
    FocusOverlayRect fo{};
    const float vw = static_cast<float>(vp_.logicalW);
    const float vh = static_cast<float>(vp_.logicalH);
    if (mode_ == AppMode::Title || mode_ == AppMode::ClassSelect) {
        const FrontLayout front(vw,vh);
        const Rect b = mode_ == AppMode::ClassSelect ? front.podium(selectedClassId_) :
                       titleSavePickerOpen_ ? front.slot(titleSaveSlot_) : front.button(titleCursor_);
        return {true,b.x+b.w/2,b.y+b.h/2,b.w,b.h};
    }
    if (mode_ == AppMode::Cutscene && !events_.choices.empty()) {
        const auto& popup = dialogChoiceLayout();
        const auto index = static_cast<size_t>(events_.selectedChoiceIdx);
        if (index >= popup.rows.size()) return fo;
        const auto& row = popup.rows[index].bounds;
        return {true, row.x + row.w / 2, row.y + row.h / 2, row.w, row.h};
    }
    if (mode_ == AppMode::WorldMap) {
        return {true, vw * 0.5f, vh - 12.0f, vw - 24.0f, 20.0f};
    }
    if (mode_ == AppMode::Shop) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        const int row = std::clamp(shop_.cursor() - std::max(0, shop_.cursor() - 4), 0, 5);
        const float iy = 72.0f + static_cast<float>(row) * 26.0f;
        return {true, ox + 240.0f * sc, oy + (iy + 10.0f) * sc, 380.0f * sc, 24.0f * sc};
    }
    if (mode_ == AppMode::Mixture) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        const int row = std::clamp(mixture_.cursor() - std::max(0, mixture_.cursor() - 4), 0, 5);
        const float iy = 52.0f + static_cast<float>(row) * 24.0f;
        return {true, ox + 240.0f * sc, oy + (iy + 9.0f) * sc, 380.0f * sc, 22.0f * sc};
    }
    if (mode_ == AppMode::GameOver) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float pw = std::round(280.0f * sc);
        const float ph = std::round(136.0f * sc);
        const float px = std::floor((vw - pw) * 0.5f);
        const float py = std::floor((vh - ph) * 0.5f);
        const float oy = py + (48.0f + static_cast<float>(wipeOutCursor_) * 30.0f) * sc - 4.0f;
        return {true, px + pw * 0.5f, oy + 11.0f * sc, pw - 36.0f * sc, 22.0f * sc};
    }
    if (mode_ != AppMode::PauseMenu) return fo;

    const float uiScale = std::min(vw / 480.0f, vh / 320.0f);
    const float ox = std::floor((vw - 480.0f * uiScale) * 0.5f);
    const float oy = std::floor((vh - 320.0f * uiScale) * 0.5f);
    auto makeF = [&](const PauseUiRect& pr) -> FocusOverlayRect {
        return {true, ox + (pr.x + pr.w * 0.5f) * uiScale, oy + (pr.y + pr.h * 0.5f) * uiScale, pr.w * uiScale, pr.h * uiScale};
    };
    if (pauseConfirmation()) return makeF(dropCount_ > 0 ? dropConfirm : systemConfirm);
    if (pauseTab_ == 0) {
        return makeF(pauseStatRowRect(pauseCursor_));
    }
    if (pauseTab_ == 1) {
        if (!pauseDetailOpen_) {
            return makeF(pauseEquipSlotRect(pauseCursor_));
        }
        const int bagPage = std::clamp(pauseCursor_ / Inventory::kBagPageSize, 0, Inventory::kBagPages - 1);
        const int localIdx = std::clamp(pauseCursor_ - bagPage * Inventory::kBagPageSize, 0, Inventory::kBagPageSize - 1);
        return makeF(pauseBagCellRect(localIdx));
    }
    if (pauseTab_ == 2) {
        if (menuCharIdx_ < 0 || menuCharIdx_ >= 3) return fo;
        const auto classId = static_cast<uint8_t>(party_[menuCharIdx_].classId);
        const auto& list = pauseSkillPane_ == 0 ? db_.activeSkillsForClass(classId)
                                                : db_.passiveSkillsForClass(classId);
        if (pauseCursor_ < 0 || pauseCursor_ >= static_cast<int>(list.size())) return fo;
        if (pauseSkillAction_ >= 0) return makeF(pauseSkillActionRect(pauseSkillAction_));
        return makeF(pauseSkillSlotRect(pauseSkillPane_, std::clamp(pauseCursor_, 0, 7)));
    }
    if (pauseTab_ == 3) {
        if (pauseMercPickerOpen_) {
            if (mercenaries_.occupiedCount() == 0) return makeF(reserveClose);
            return makeF(reserveCell(pauseMercCursor_));
        }
        if (pauseCursor_ == 3) return makeF(pauseReserveRow);
        return makeF(pausePartyRow(pauseCursor_));
    }
    if (pauseTab_ == 4) {
        if (pauseDetailOpen_) return makeF(questDetailOk);
        const size_t qCount = pauseQuestShowCompleted_ ? completedJournalIds().size() : visibleActiveQuestIndices().size();
        if (qCount == 0) return fo;
        const int qStart = pauseQuestFirst(pauseCursor_);
        return makeF(pauseQuestRow(pauseCursor_ - qStart));
    }
    return makeF(pauseSysRowRect(std::clamp(pauseCursor_, 0, systemRowCount() - 1),systemPage_==SystemPage::Root));
}

void GameApp::setWorldMapFocus(int nodeId) {
    const int nCnt = static_cast<int>(db_.worldMapNodeCount());
    if (nCnt <= 0) { worldMapFocusNode_ = 0; return; }
    worldMapFocusNode_ = std::clamp(nodeId, 0, nCnt - 1);
}

bool GameApp::canWorldMapWarp(int destMapId) const {
    return destMapId >= 0 && destMapId != map_.mapId() &&
           isMapVisited(destMapId) && storyAllowsTravel(destMapId) &&
           !prologueBlockActive_ && !eventCombatActive_;
}

bool GameApp::triggerWorldMapWarp() {
    const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
    if (node.targetMapId == map_.mapId()) {
        eventTipToast_ = "Already in this area";
        eventTipTimer_ = 1.4f;
        mode_ = AppMode::Gameplay;
        return false;
    }
    if (!canWorldMapWarp(node.targetMapId)) {
        eventTipToast_ = (prologueBlockActive_ || eventCombatActive_) ? "Locked during story event"
                       : (!storyAllowsTravel(node.targetMapId) ? "Continue the main quest to open this route." : "Area not yet visited");
        eventTipTimer_ = 1.5f;
        return false;
    }
    if (map_.loadMap(resDir_, node.targetMapId, db_, audio_)) {
        if (node.targetMapId < 256) worldMapVisited_[static_cast<size_t>(node.targetMapId)] = 1;
        portalCooldownSec_ = 1.5f;
        groundLoot_.clearMapDrops();
        npcs_.clear();
        monsters_.clear();
        clearCombatPools();
        dismissSummon();
        eventCombatActive_ = false;
        quests_.onEnterMap(node.targetMapId, db_);
        Vec2 destPx{map_.data().width * 8.0f, map_.data().height * 8.0f};
        int ptx = 0, pty = 0;
        if (db_.portalStoneLanding(node.targetMapId, ptx, pty)) {
            destPx = {ptx * 16.0f + 8.0f, pty * 16.0f + 8.0f};
        } else {
            bool foundStone = false;
            for (const auto& sp : map_.data().mapNpcs) {
                const auto funcs = db_.npcFuncIds(sp.npcId);
                if (std::find(funcs.begin(), funcs.end(), 34u) != funcs.end()) {
                    destPx = {sp.x * 16.0f + 8.0f, (sp.y + 1) * 16.0f + 8.0f};
                    foundStone = true;
                    break;
                }
            }
            if (!foundStone && !map_.data().portals.empty()) {
                const auto& p = map_.data().portals.front();
                destPx = {p.x * 16.0f + 8.0f, p.y * 16.0f + 8.0f};
            }
        }
        if (!map_.collision().isWalkable(destPx.x, destPx.y)) {
            destPx = map_.collision().findNearestWalkable(destPx);
        }
        map_.markPortalArrival(destPx);
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            party_[i].pos = destPx;
            party_[i].prevPos = destPx;
            party_[i].state = CharState::Idle;
            party_[i].activeSkillActId = 0;
            party_[i].stateTimer = 0.0f;
            party_[i].hitstunTimer = 0.0f;
            party_[i].hasCutsceneMove = false;
            party_[i].isMoving = false;
        }
        map_.snapCamera(party_[activePartyIdx_].pos, vp_);
        populateMapEntities(node.targetMapId);
        if (!phoneUi_) autoSave(false);
        const int ntx = static_cast<int>(std::floor(party_[activePartyIdx_].pos.x / 16.0f));
        const int nty = static_cast<int>(std::floor(party_[activePartyIdx_].pos.y / 16.0f));
        auto cb = makeEventCallbacks();
        EventTriggerContext loadCtx{map_.mapId(), ntx, nty, false, false, -1};
        loadCtx.triggerReason = 5;
        EventTriggerContext pctx{map_.mapId(), ntx, nty, false, false, -1};
        if (events_.checkAndTriggerEvents(db_, loadCtx, cb) ||
            events_.checkAndTriggerEvents(db_, pctx, cb)) {
            mode_ = events_.active ? AppMode::Cutscene : AppMode::Gameplay;
        } else {
            mode_ = AppMode::Gameplay;
            spaceArrivingParty();
        }
        return true;
    }
    return false;
}

void GameApp::setShopTab(int tab) {
    if (mode_ == AppMode::Shop) shop_.setTabMode(tab);
}

bool GameApp::triggerShopPrimaryAction(bool enchantAction) {
    if (mode_ != AppMode::Shop) return false;
    bool ok = false;
    if (shop_.isStorageMode()) {
        if (shop_.tabMode() == 0) {
            ok = inventory_.depositToStorage(shop_.cursor());
            eventTipToast_ = ok ? "Deposited to storage" : "Storage full";
            if (ok) shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
        } else {
            ok = inventory_.withdrawFromStorage(shop_.cursor());
            eventTipToast_ = ok ? "Withdrawn from storage" : "Bag full";
            if (ok) shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.storage.size()));
        }
        eventTipTimer_ = 1.6f;
        return ok;
    }
    if (enchantAction && shop_.tabMode() == 2) {
        ok = shop_.enchantBagIndex(shop_.cursor(), inventory_, db_, rngSeed_);
    } else if (shop_.tabMode() == 0) {
        ok = shop_.buySelected(inventory_, db_, rngSeed_);
        if (ok) quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
    } else if (shop_.tabMode() == 1) {
        ok = shop_.sellBagIndex(shop_.cursor(), inventory_, db_);
        if (ok) {
            shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
        }
    } else {
        ok = investigateItem(shop_.cursor());
    }
    if (!shop_.statusMessage().empty()) {
        eventTipToast_ = shop_.statusMessage();
        eventTipTimer_ = 1.6f;
    }
    return ok;
}

void GameApp::selectMixtureRecipe(int idx) {
    if (mode_ == AppMode::Mixture) mixture_.selectRecipe(idx);
}

bool GameApp::triggerMixtureCraft() {
    if (mode_ != AppMode::Mixture) return false;
    bool ok = mixture_.craft(mixture_.cursor(), inventory_, db_, rngSeed_);
    if (ok) quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
    if (!mixture_.statusMessage().empty()) {
        eventTipToast_ = mixture_.statusMessage();
        eventTipTimer_ = 1.8f;
    }
    return ok;
}

void GameApp::setMode(AppMode next) {
    if (mode_!=next) { stagedStats_={}; upgrade_={}; }
    if (mode_ == next) return;
    if (phoneUi_ && next == AppMode::Title) bindCheckpoint(-1);
    if (mode_ == AppMode::PauseMenu || next == AppMode::PauseMenu) {
        bookDrag_={};
        phoneItem_ = false;
        use_={};
        phoneHome_ = next == AppMode::PauseMenu && phoneTouch();
        if (phoneHome_) {
            menuCharIdx_ = activePartyIdx_;
            phoneSection_ = phoneTextPage_ = 0;
            pauseTab_ = 0;
        }
        systemPage_ = SystemPage::Root;
        pauseMercPickerOpen_ = pauseDetailOpen_ = false;
        pauseCursor_ = pauseMercCursor_ = pauseSubCursor_ = 0;
        if (next == AppMode::PauseMenu && pauseTab_ == 3) pauseCursor_ = menuCharIdx_;
        pauseBagPage_ = pauseQuestScroll_ = pauseSkillPane_ = dropCount_ = 0;
        pauseNavCooldown_ = unequipErrorTime_ = 0;
    }
    pauseSkillAction_ = -1;
    mode_ = next;
}

void GameApp::closeActiveOverlayMode() {
    if (mode_ == AppMode::Shop) { shop_.close(); mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::Mixture) { mixture_.close(); mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::WorldMap) { mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::PauseMenu) setMode(AppMode::Gameplay);
}

void GameApp::onCutsceneEnded(float portalGraceSec) {
    for (auto& m:monsters_) m.sceneParticipant=false;
    // The VM records completion after the final command, not when it gives loot.
    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
    revivalQuote_ = -1;
    panRemaining_ = 0.0f;
    placingParty_ = false;
    snapCutsceneActorsToTargets();
    cameraOverrideActive_ = false;
    fadeTarget_ = 0.0f;
    portalCooldownSec_ = portalGraceSec;
    mode_ = AppMode::Gameplay;
    populateMapEntities(map_.mapId());
    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
}

void GameApp::advanceCutsceneDialog() {
    if (revivalQuote_ >= 0) return;
    if (mode_ != AppMode::Cutscene) return;
    if (dialogGuard_ > 0.0f || !events_.canAdvanceDialog()) return;
    dialogGuard_ = kDialogTransitionSec;
    if (events_.visibleDialogBytes() < events_.dialogText.size()) {
        events_.pageRevealed = true;
        return;
    }
    auto cb = makeEventCallbacks();
    events_.advanceDialog(db_, cb);
    if (!events_.active) onCutsceneEnded(1.0f);
}

void GameApp::skipCutscene() {
    if (mode_ != AppMode::Cutscene || !events_.choices.empty() || !events_.canSkipDialog()) return;
    panRemaining_ = 0.0f;
    snapCutsceneActorsToTargets();
    auto cb = makeEventCallbacks();
    events_.skipIfAllowed(db_, cb);
    if (!events_.active) onCutsceneEnded(1.0f);
}

void GameApp::cancelNpcChatIfAllowed() {
    if (mode_ != AppMode::Cutscene) return;
    if (!events_.isDbEvent() && events_.skippable) {
        auto cb = makeEventCallbacks();
        events_.skipIfAllowed(db_, cb);
        if (!events_.active) onCutsceneEnded(0.5f);
    }
}

void GameApp::setLanguage(int langId) {
    languageId_ = langId;
    db_.reloadMemoryTextForLanguage(resDir_, langId);
    if (map_.mapId() >= 0) map_.refreshMapName(db_);
    fonts_.loadLanguage(resDir_, langId);
    if (!classPreviews_[0].name.empty()) prepareClassLabels();
    refreshSaveSlotSummaries();
    monsterInfoCache_.clear();
    npcInfoCache_.clear();
    npcAbilityCache_.clear();
    journalLayout_.id = -1;
    completedQuestHash_ = 0;
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
}

bool GameApp::handleScreenTouch(float lx, float ly, int action) {
    if (bookDrag_.raw>=0) {
        if (action!=0 && mode_==AppMode::PauseMenu && phoneTouch())
            return moveBook(vp_.logicalW*.5f+(lx-vp_.logicalW*.5f)/phonePauseScale,
                            vp_.logicalH*.5f+(ly-vp_.logicalH*.5f)/phonePauseScale,action);
        bookDrag_={};
        phoneItem_=false;
        use_={};
    }
    if (action != 0) return false;
    const float vw = static_cast<float>(vp_.logicalW);
    const float vh = static_cast<float>(vp_.logicalH);

    if (mode_ == AppMode::Title) {
        const FrontLayout front(vw,vh);
        if (titleSavePickerOpen_) {
            if (!front.picker().contains(lx,ly)) {
                titleSavePickerOpen_ = false;
                return true;
            }
            for (int s = 0; s < visibleSaveSlots(); ++s) {
                if (front.slot(s).contains(lx,ly)) {
                    if (phoneUi_ && !slotExists(s)) return true;
                    if (titleSaveSlot_ == s && slotExists(s)) {
                        if (loadSlot(s)) titleSavePickerOpen_ = false;
                    } else {
                        titleSaveSlot_ = s;
                    }
                    return true;
                }
            }
            return true;
        }
        for (int b = 0; b < 2; ++b) {
            if (front.button(b).contains(lx,ly)) {
                if (b == 1 && !anySaveExists()) return true;
                titleCursor_ = b;
                if (b == 1) {
                    titleSavePickerOpen_ = true;
                    titleSaveSlot_ = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (slotExists(i)) { titleSaveSlot_ = i; break; }
                    }
                } else {
                    classAdvance_.fill(0.0f); classDescElapsed_ = 0.0f;
                    selectedClassId_ = 0;
                    mode_ = AppMode::ClassSelect;
                }
                return true;
            }
        }
        return false;
    }

    if (mode_ == AppMode::ClassSelect) {
        const FrontLayout front(vw,vh);
        if (front.back().contains(lx,ly)) {
            titleSavePickerOpen_ = false;
            mode_ = AppMode::Title;
            return true;
        }
        if (front.confirm(phoneUi_).contains(lx,ly)) {
            startNewGame(selectedClassId_);
            return true;
        }
        for (int i = 0; i < 6; ++i) {
            if (front.podium(i).contains(lx,ly)) {
                selectClass(i);
                return true;
            }
        }
        return false;
    }

    if (mode_ == AppMode::Cutscene) {
        if (dialogGuard_ > 0.0f || events_.waitingForTimer || events_.waitingForMove) return true;
        if (!events_.choices.empty()) {
            const auto& popup = dialogChoiceLayout();
            for (size_t i = 0; i < popup.rows.size(); ++i) {
                if (popup.rows[i].bounds.contains(lx, ly)) {
                    selectDialogChoice(static_cast<int>(i));
                    return true;
                }
            }
            return true;
        }
        advanceCutsceneDialog();
        return true;
    }

    if (mode_ == AppMode::WorldMap) {
        if ((phoneUi_ ? Rect{vw-94,vh-32,82,27} : Rect{vw-72,vh-21,64,18}).contains(lx,ly)) {
            mode_ = AppMode::Gameplay;
            return true;
        }
        if ((phoneUi_ ? Rect{vw-188,vh-32,87,27} : Rect{vw-148,vh-21,70,18}).contains(lx,ly)) {
            triggerWorldMapWarp();
            return true;
        }
        if (sprites_.worldMap().valid()) {
            const float mw = static_cast<float>(sprites_.worldMap().width);
            const float mh = static_cast<float>(sprites_.worldMap().height);
            const float sc = std::min((vw - 24.0f) / std::max(1.0f, mw), (vh - (phoneUi_ ? 70.0f : 54.0f)) / std::max(1.0f, mh));
            const float dw = std::round(mw * sc);
            const float dh = std::round(mh * sc);
            const float dx = std::floor((vw - dw) * 0.5f);
            const float dy = std::floor(24.0f + (vh - (phoneUi_ ? 64.0f : 50.0f) - dh) * 0.5f);
            const size_t nCnt = db_.worldMapNodeCount();
            for (size_t i = 0; i < nCnt; ++i) {
                const PngiRecord* nr = sprites_.worldMapFocusRect(i);
                const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(i));
                const float rawX = (nr && nr->w > 0) ? (static_cast<float>(nr->anchorX) + static_cast<float>(nr->w) * 0.5f)
                                                     : static_cast<float>(node.x);
                const float rawY = (nr && nr->h > 0) ? (static_cast<float>(nr->anchorY) + static_cast<float>(nr->h) * 0.5f)
                                                     : static_cast<float>(node.y);
                const float nx = dx + std::clamp(rawX, 8.0f, mw - 8.0f) * sc;
                const float ny = dy + std::clamp(rawY, 8.0f, mh - 8.0f) * sc;
                if (Rect{nx - 12.0f, ny - 12.0f, 24.0f, 24.0f}.contains(lx, ly)) {
                    worldMapFocusNode_ = static_cast<int>(i);
                    return true;
                }
            }
        }
        return false;
    }

    if (mode_ == AppMode::Shop) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * sc, oy + y * sc, w * sc, h * sc};
        };
        if (R(365,267,65,19).contains(lx, ly) || !R(36,16,408,286).contains(lx, ly)) {
            shop_.close();
            mode_ = AppMode::Gameplay;
            return true;
        }
        const bool isStor = shop_.isStorageMode();
        if (!vp_.showControllerHints && !isStor && shop_.tabMode() == 0 &&
            shop_.catalogCount() && shopBuyButton(ox, oy, sc).contains(lx, ly)) {
            triggerShopPrimaryAction();
            return true;
        }
        if (!vp_.showControllerHints && !isStor && shop_.tabMode() == 2 && R(278, 267, 80, 19).contains(lx, ly)) {
            triggerShopPrimaryAction(true);
            return true;
        }
        const int tabCount = isStor ? 2 : 3;
        const float tabW = isStor ? 184.0f : 122.0f;
        for (int t = 0; t < tabCount; ++t) {
            const float tx = 50.0f + static_cast<float>(t) * (tabW + 6.0f);
            if (R(tx, 46.0f, tabW, 19.0f).contains(lx, ly)) {
                shop_.setTabMode(t);
                return true;
            }
        }
        const int tab = shop_.tabMode();
        const int total = isStor
            ? (tab == 0 ? static_cast<int>(inventory_.bag.size()) : static_cast<int>(inventory_.storage.size()))
            : (tab == 0 ? static_cast<int>(shop_.catalogCount()) : static_cast<int>(inventory_.bag.size()));
        const int start = std::max(0, shop_.cursor() - 4);
        const int end = std::min(total, start + 6);
        for (int i = start; i < end; ++i) {
            const float iy = 72.0f + static_cast<float>(i - start) * 26.0f;
            if (R(50.0f, iy - 2.0f, 380.0f, 24.0f).contains(lx, ly)) {
                if (shop_.cursor() != i || (!isStor && tab == 0)) {
                    shop_.setCursor(i, total);
                } else {
                    triggerShopPrimaryAction();
                }
                return true;
            }
        }
        return true;
    }

    if (mode_ == AppMode::Mixture) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * sc, oy + y * sc, w * sc, h * sc};
        };
        if (R(366.0f, 268.0f, 64.0f, 19.0f).contains(lx, ly) || !R(36.0f, 20.0f, 408.0f, 280.0f).contains(lx, ly)) {
            mixture_.close();
            mode_ = AppMode::Gameplay;
            return true;
        }
        if (R(52.0f, 268.0f, 82.0f, 19.0f).contains(lx, ly)) {
            if (mixture_.craft(mixture_.cursor(), inventory_, db_, rngSeed_)) {
                quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_, events_.completedEvents);
            }
            if (!mixture_.statusMessage().empty()) {
                eventTipToast_ = mixture_.statusMessage();
                eventTipTimer_ = 1.8f;
            }
            return true;
        }
        const int total = static_cast<int>(mixture_.recipeCount());
        const int start = std::max(0, mixture_.cursor() - 4);
        const int end = std::min(total, start + 6);
        for (int i = start; i < end; ++i) {
            const float iy = 52.0f + static_cast<float>(i - start) * 24.0f;
            if (R(50.0f, iy - 2.0f, 380.0f, 22.0f).contains(lx, ly)) {
                mixture_.selectRecipe(i);
                return true;
            }
        }
        return true;
    }

    if (mode_ == AppMode::GameOver) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float pw = std::round(280.0f * sc);
        const float ph = std::round(136.0f * sc);
        const float px = std::floor((vw - pw) * 0.5f);
        const float py = std::floor((vh - ph) * 0.5f);
        for (int o = 0; o < 2; ++o) {
            const float oy = py + (48.0f + static_cast<float>(o) * 30.0f) * sc - 4.0f;
            if (Rect{px + 18.0f * sc, oy, pw - 36.0f * sc, 22.0f * sc}.contains(lx, ly)) {
                wipeOutCursor_ = o;
                handleWipeOutAction(o == 1);
                return true;
            }
        }
        return true;
    }

    if (mode_ == AppMode::PauseMenu) {
        if (phoneTouch()) {
            lx = vw*.5f + (lx-vw*.5f)/phonePauseScale;
            ly = vh*.5f + (ly-vh*.5f)/phonePauseScale;
            if (upgrade_.member<0 && touchPhonePause(lx,ly)) return true;
        }
        if (upgrade_.member>=0) {
            const PhoneLayout layout(vp_);
            if (layout.confirmAction(false).contains(lx,ly)) finishSkillUpgrade(false);
            else if (layout.confirmAction(true).contains(lx,ly)) finishSkillUpgrade(true);
            return true;
        }
        const float uiScale = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * uiScale) * 0.5f);
        const float oy = std::floor((vh - 320.0f * uiScale) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * uiScale, oy + y * uiScale, w * uiScale, h * uiScale};
        };
        auto RP = [&](const PauseUiRect& pr) -> Rect {
            return R(pr.x, pr.y, pr.w, pr.h);
        };
        if (dropCount_ > 0) {
            if (RP(dropCancel).contains(lx, ly) || RP(pauseFooterBackRect()).contains(lx, ly)) dropCount_ = 0;
            else if (RP(dropLess).contains(lx, ly)) adjustDropCount(-1);
            else if (RP(dropMore).contains(lx, ly)) adjustDropCount(1);
            else if (RP(dropConfirm).contains(lx, ly)) confirmDrop();
            return true;
        }
        if (pauseTab_ == 5 && pauseDetailOpen_) {
            if (RP(systemCancel).contains(lx, ly) || RP(pauseFooterBackRect()).contains(lx, ly)) pauseDetailOpen_ = false;
            else if (RP(systemConfirm).contains(lx, ly)) activateSystemRow();
            return true;
        }
        if (pauseTab_ == 3 && pauseMercPickerOpen_ && !R(36, 36, 408, 248).contains(lx, ly)) {
            pauseMercPickerOpen_ = false;
            playSfxById(0);
            return true;
        }
        if (pauseTab_ == 2 && pauseSkillAction_ >= 0 && RP(pauseFooterBackRect()).contains(lx, ly)) {
            pauseSkillAction_ = -1;
            playSfxById(0);
            return true;
        }
        if (RP(pauseFooterBackRect()).contains(lx, ly)) {
            if (pauseTab_ == 4 && pauseDetailOpen_) {
                pauseDetailOpen_ = false;
                playSfxById(0);
                return true;
            }
            if (pauseTab_ == 5 && (pauseDetailOpen_ || systemPage_ != SystemPage::Root)) {
                if (pauseDetailOpen_) pauseDetailOpen_ = false;
                else leaveSystemPage();
                playSfxById(0);
                return true;
            }
            setMode(AppMode::Gameplay);
            playSfxById(1);
            return true;
        }
        if (pauseTab_ == 4 && pauseDetailOpen_ && !R(44, 32, 392, 260).contains(lx, ly))
            return true;
        if (!phoneTouch()) for (int t = 0; t < 6; ++t) {
            if (RP(pauseTabHitRect(t)).contains(lx, ly)) {
                setPauseTab(t);
                playSfxById(0);
                return true;
            }
        }
        int partyCountTouch = 0;
        for (int i = 0; i < 3; ++i) if (partyPresent_[i]) ++partyCountTouch;
        const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
        if (partyCountTouch > 1 && pauseTab_ <= 2) {
            if (RP(pauseCharSwitchRect(pauseTab_, false)).contains(lx, ly)) {
                for (int step = 1; step <= 3; ++step) {
                    const int prev = (ci + 3 - step) % 3;
                    if (partyPresent_[prev]) { setMenuCharIdx(prev); playSfxById(0); return true; }
                }
            }
            if (RP(pauseCharSwitchRect(pauseTab_, true)).contains(lx, ly)) {
                for (int step = 1; step <= 3; ++step) {
                    const int next = (ci + step) % 3;
                    if (partyPresent_[next]) { setMenuCharIdx(next); playSfxById(0); return true; }
                }
            }
        }
        if (pauseTab_ == 0) {
            if (phoneTouch() && stagedPoints()) {
                if (RP(statApply).contains(lx,ly)) { applyStats(); return true; }
                if (RP(statCancel).contains(lx,ly)) { stagedStats_={}; return true; }
            }
            for (int s = 0; s < 5; ++s) {
                if (phoneTouch() && RP(statAdjust(s,false)).contains(lx,ly)) {
                    if (stagedStats_[s]>0) --stagedStats_[s];
                    return true;
                }
                if (party_[ci].statPoints > 0 && RP(phoneTouch()?statAdjust(s,true):pauseStatPlusRect(s)).contains(lx, ly)) {
                    selectPauseStat(s, true);
                    return true;
                }
                if (RP(pauseStatRowRect(s)).contains(lx, ly)) {
                    selectPauseStat(s, false);
                    playSfxById(0);
                    return true;
                }
            }
        } else if (pauseTab_ == 1) {
            for (int page = 0; page < Inventory::kBagPages; ++page) {
                if (!RP(pauseBagPageRect(page)).contains(lx, ly)) continue;
                selectPauseBag(page);
                return true;
            }
            // Footer action buttons (hidden on dual-screen devices)
            if (!vp_.hasSecondScreen && RP(equipUseRect()).contains(lx, ly)) {
                if (pauseDetailOpen_) {
                    const int raw = inventory_.bagIndexForCell(pauseCursor_);
                    if (raw >= 0 && pauseShowUse(inventory_.bag[raw].itemId)) useOrEquipBagIndexForChar(raw, ci);
                } else if (pauseShowUse(inventory_.equipped[ci][pauseCursor_])) {
                    unequipFromPause(ci, pauseCursor_);
                }
                return true;
            }
            if (!vp_.hasSecondScreen && pauseDetailOpen_ && RP(equipDropRect()).contains(lx, ly)) {
                adjustDropCount(1);
                return true;
            }
            for (int s = 0; s < 8; ++s) {
                if (RP(pauseEquipSlotRect(s)).contains(lx, ly)) {
                    if (!pauseDetailOpen_ && pauseCursor_ == s && inventory_.equipped[ci][s] > 0) {
                        unequipFromPause(ci, s);
                    } else {
                        pauseDetailOpen_ = false;
                        pauseCursor_ = s;
                        playSfxById(0);
                    }
                    return true;
                }
            }
            const int bagPage = pauseDetailOpen_ ? std::clamp(pauseCursor_ / Inventory::kBagPageSize, 0, Inventory::kBagPages - 1) : std::clamp(pauseBagPage_, 0, Inventory::kBagPages - 1);
            const int bagStart = bagPage * Inventory::kBagPageSize;
            for (int b = 0; b < Inventory::kBagPageSize; ++b) {
                const int bagIdx = inventory_.bagIndexForCell(bagStart + b);
                if (RP(pauseBagCellRect(b)).contains(lx, ly)) {
                    if (bagStart + b < Inventory::kMaxBagSlots) {
                        if (pauseDetailOpen_ && pauseCursor_ == bagStart + b && bagIdx >= 0) {
                            useOrEquipBagIndexForChar(bagIdx, ci);
                        } else {
                            pauseDetailOpen_ = true;
                            pauseCursor_ = bagStart + b;
                            pauseBagPage_ = bagPage;
                            playSfxById(0);
                        }
                    }
                    return true;
                }
            }
        } else if (pauseTab_ == 2) {
            const auto& activeSkills = db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
            const auto& passiveSkills = db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
            const auto& listForPane = pauseSkillPane_ == 0 ? activeSkills : passiveSkills;
            if (pauseSkillAction_ >= 0) {
                if (RP(pauseSkillBindCancelRect()).contains(lx, ly)) {
                    pauseSkillAction_ = -1;
                    playSfxById(0);
                    return true;
                }
                if (RP(pauseShortcutPageRect()).contains(lx, ly)) {
                    toggleShortcutPage();
                    playSfxById(0);
                    return true;
                }
                for (int i = 0; i < 6; ++i) {
                    if (!RP(pauseSkillActionRect(i)).contains(lx, ly)) continue;
                    if (pauseCursor_ >= 0 && pauseCursor_ < static_cast<int>(listForPane.size())) {
                        assignSkillToShortcut(listForPane[pauseCursor_].actId, i);
                    }
                    return true;
                }
                if (!R(10, 208, 460, 84).contains(lx, ly)) {
                    pauseSkillAction_ = -1;
                }
                return true;
            }
            if (pauseCursor_ >= 0 && pauseCursor_ < static_cast<int>(listForPane.size())) {
                const auto actId = listForPane[pauseCursor_].actId;
                if (RP(pauseSkillLearnRect()).contains(lx, ly)) {
                    requestSkillUpgrade(ci,actId);
                    return true;
                }
                if (RP(pauseSkillBindBtnRect()).contains(lx, ly)) {
                    openSkillBindMode();
                    return true;
                }
            }
            for (int p = 0; p < 2; ++p) {
                const auto& list = (p == 0) ? activeSkills : passiveSkills;
                const int cnt = std::min(8, static_cast<int>(list.size()));
                for (int i = 0; i < cnt; ++i) {
                    if (RP(pauseSkillSlotRect(p, i)).contains(lx, ly)) {
                        selectPauseSkill(p, i);
                        playSfxById(0);
                        return true;
                    }
                }
            }
        } else if (pauseTab_ == 3) {
            if (pauseMercPickerOpen_) {
                if (RP(reserveClose).contains(lx, ly)) {
                    pauseMercPickerOpen_ = false;
                    playSfxById(0);
                    return true;
                }
                if (mercenaries_.occupiedCount() > 0 && R(278.0f, 44.0f, 96.0f, 18.0f).contains(lx, ly)) {
                    toggleReserveTarget();
                    playSfxById(0);
                    return true;
                }
                const ReserveRows reserveRows(mercenaries_);
                for (int row = 0; row < reserveRows.count; ++row) {
                    const auto cell = reserveCell(row);
                    if (RP(cell).contains(lx, ly)) {
                        if (pauseMercCursor_ == row) {
                            const int targetSlot = reserveTargetSlot();
                            if (swapReserveMercenary(reserveRows.indices[static_cast<size_t>(row)], targetSlot)) {
                                pauseMercPickerOpen_ = false;
                                playSfxById(1);
                            }
                        } else {
                            pauseMercCursor_ = row;
                            playSfxById(0);
                        }
                        return true;
                    }
                }
                return true;
            }
            if (RP(pauseReserveRow).contains(lx, ly)) {
                openPartyReserve();
                playSfxById(1);
                return true;
            }
            for (int i = 0; i < 3; ++i) {
                if (partyPresent_[i]) {
                    for (int mode = 0; mode < 4; ++mode) {
                        if (RP(pausePartyAiPill(i, mode)).contains(lx, ly)) {
                            if (mode==int(PartyAiMode::HealFocus) && !knowsPrayer(party_[i])) return true;
                            party_[i].aiMode = static_cast<PartyAiMode>(mode);
                            playSfxById(0);
                            return true;
                        }
                    }
                }
                if (RP(pausePartyRow(i)).contains(lx, ly)) {
                    if (partyPresent_[i]) {
                        setMenuCharIdx(i);
                        const auto row = pausePartyRow(i);
                        if (phoneTouch() && lx < RP(row).x + (row.w - 68) * uiScale) return true;
                        if (switchPartyMember(i)) {
                            playSfxById(1);
                        } else {
                            eventTipToast_ = party_[i].name + " is fallen";
                            eventTipTimer_ = 1.6f;
                            playSfxById(2);
                        }
                    }
                    return true;
                }
            }
        } else if (pauseTab_ == 4) {
            if (pauseDetailOpen_) {
                if (phoneTouch() && !pauseQuestShowCompleted_ && RP(questTrack).contains(lx,ly)) {
                    const auto active=visibleActiveQuestIndices();
                    if (pauseCursor_>=0 && pauseCursor_<int(active.size())) {
                        const int id=quests_.active[active[pauseCursor_]].questId;
                        trackedQuest_=trackedQuest_==id ? -1 : id;
                        guide_={};
                        playSfxById(0);
                    }
                    return true;
                }
                if (pauseQuestScroll_>0 && R(404.0f, 104.0f, 28.0f, 28.0f).contains(lx, ly)) {
                    pauseQuestScroll_ = std::max(0, pauseQuestScroll_ - 2);
                    return true;
                }
                if (pauseQuestScroll_<pauseQuestMaxScroll_ && R(404.0f, 150.0f, 28.0f, 28.0f).contains(lx, ly)) {
                    pauseQuestScroll_ = std::min(pauseQuestMaxScroll_, pauseQuestScroll_ + 2);
                    return true;
                }
                if (RP(questDetailOk).contains(lx, ly)) {
                    pauseDetailOpen_ = false;
                    playSfxById(0);
                    return true;
                }
                return true;
            }
            if (R(10, 34, 130, 20).contains(lx, ly)) {
                selectJournalEntry(false,0);
                playSfxById(0);
                return true;
            }
            if (R(146, 34, 150, 20).contains(lx, ly)) {
                selectJournalEntry(true,0);
                playSfxById(0);
                return true;
            }
            const auto visActive = visibleActiveQuestIndices();
            const size_t qCount = pauseQuestShowCompleted_ ? completedJournalIds().size() : visActive.size();
            const int qStart = pauseQuestFirst(pauseCursor_);
            const size_t qEnd = std::min(qCount, static_cast<size_t>(qStart) + kPauseQuestRows);
            if (qCount > kPauseQuestRows) {
                if (qStart > 0 && RP(pauseQuestListUp).contains(lx, ly)) {
                    pauseCursor_ = std::max(0, pauseCursor_ - 1);
                    playSfxById(0);
                    return true;
                }
                if (qEnd < qCount && RP(pauseQuestListDown).contains(lx, ly)) {
                    pauseCursor_ = std::min(static_cast<int>(qCount) - 1, pauseCursor_ + 1);
                    playSfxById(0);
                    return true;
                }
            }
            for (size_t i = static_cast<size_t>(qStart); i < qEnd; ++i) {
                if (RP(pauseQuestRow(static_cast<int>(i) - qStart)).contains(lx, ly)) {
                    if (pauseCursor_ == static_cast<int>(i)) { pauseQuestScroll_ = 0; pauseDetailOpen_ = true; }
                    else pauseCursor_ = static_cast<int>(i);
                    playSfxById(0);
                    return true;
                }
            }
        } else if (pauseTab_ == 5) {
            if (systemPage_ != SystemPage::Root && RP(systemBack).contains(lx, ly)) {
                leaveSystemPage();
                return true;
            }
            for (int s = 0; s < systemRowCount(); ++s) {
                if (!RP(pauseSysRowRect(s,systemPage_==SystemPage::Root)).contains(lx, ly)) continue;
                pauseCursor_ = s;
                if (systemPage_ == SystemPage::Slots) {
                    for (int direction : {-1, 1}) {
                        if (!RP(pauseSlotArrow(s, direction)).contains(lx, ly)) continue;
                        pauseSaveSlot_ = (pauseSaveSlot_ + visibleSaveSlots() + direction) % visibleSaveSlots();
                        playSfxById(0);
                        return true;
                    }
                    // A tap on the margin or gap between arrows must never activate Save.
                    if (lx >= RP(pauseSlotArrow(s, -1)).x) return true;
                }
                activateSystemRow();
                return true;
            }
        }
        return true;
    }

    return false;
}

HudSnapshot GameApp::exportHudSnapshot(HudScope scope) const {
    HudSnapshot s;
    s.mode = mode_;
    s.mapId = map_.mapId();
    s.mapWidth = map_.data().width;
    s.mapHeight = map_.data().height;
    s.mapName = map_.mapName();
    s.activePartyIdx = activePartyIdx_;
    s.selectedClassId = selectedClassId_;
    s.shortcutPage = shortcutPage_;
    s.gold = inventory_.gold;
    s.languageId = languageId_;
    s.gameSpeed = gameSpeed_;
    s.autoBattle = autoBattleEnabled_;
    s.statPoints = party_[activePartyIdx_].statPoints;
    s.skillPoints = party_[activePartyIdx_].skillPoints;
    s.pauseTab = pauseTab_;
    s.pauseCursor = pauseCursor_;
    s.pauseDetailOpen = pauseDetailOpen_;
    s.shopTabMode = shop_.tabMode();
    s.shopIsStorage = shop_.isStorageMode();
    s.worldMapFocusNode = worldMapFocusNode_;
    s.wipeOutCursor = wipeOutCursor_;
    const bool full = scope == HudScope::Full;
    if (full) s.resurrectionScrolls = inventory_.itemCount(kResurrectionScrollItemId);

    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        const Entity& e = party_[i];
        s.party[i] = {true, i == activePartyIdx_, e.classId, e.portraitIdx, e.level, e.hp, e.stats.maxHp,
                      e.mp, e.stats.maxMp, e.exp, nextExpForLevel(e.level, &db_), e.name,
                      static_cast<int>(e.pos.x), static_cast<int>(e.pos.y)};
    }
    s.cutsceneSkippable = events_.canSkipDialog();
    s.dialogPortraitIdx = events_.activePortraitIdx;
    s.dialogSpeaker = events_.speaker;
    if (events_.canAdvanceDialog()) s.dialogText = events_.dialogText;
    s.choices = events_.choices;
    if (scope == HudScope::Touch) return s;
    if (phoneUi_ && mode_==AppMode::Gameplay && hudOpacity_>0) {
        const auto view=map_.computeWorldView(vp_);
        const float sx=view.scale/std::max(1,vp_.logicalW),sy=view.scale/std::max(1,vp_.logicalH);
        auto protect=[&](const Entity& actor) {
            const float x=(actor.pos.x-view.camX)*sx,y=(actor.pos.y-view.camY)*sy;
            if (x+12*sx<0 || x-12*sx>1 || y<0 || y-44*sy>1) return;
            if (s.fieldActorCount<int(s.fieldActors.size()))
                s.fieldActors[s.fieldActorCount++]={x-12*sx,y-44*sy,24*sx,46*sy};
        };
        protect(party_[activePartyIdx_]);
        for (const auto& n:npcs_)
            if (n.alive && n.refId!=45 && n.refId!=287 && cachedNpcInfo(n.refId).displayType>=0)
                protect(n);
    }
    for (int i = 0; i < 6; ++i) {
        const ShortcutEntry& sc = inventory_.shortcuts[shortcutPage_ + i];
        HudSlotView v;
        v.occupied = sc.kind != 0;
        v.kind = sc.kind;
        v.id = sc.id;
        v.cooldownSec = sc.cooldownSec;
        v.cooldownRatio = sc.maxCooldownSec > 0.0f ? (sc.cooldownSec / sc.maxCooldownSec) : 0.0f;
        if (sc.kind == 1) {
            v.iconAtlasIdx = static_cast<int16_t>(db_.skillAtlasIndexForAct(sc.id));
            if (full) v.label = db_.actName(sc.id);
            const int slv = std::max(1, party_[activePartyIdx_].skillLevel(sc.id));
            v.lowMp = (party_[activePartyIdx_].mp < db_.evalActManaCost(sc.id, slv));
        } else if (sc.kind == 2) {
            v.iconAtlasIdx = static_cast<int16_t>(db_.itemIconId(sc.id));
            v.itemCount = inventory_.itemCount(sc.id);
            if (full) v.label = db_.itemName(sc.id);
        }
        s.slots[i] = std::move(v);
    }
    for (const auto& b : party_[activePartyIdx_].buffs) {
        if (b.remainingSec <= 0.0f) continue;
        const int remSec = static_cast<int>(std::ceil(b.remainingSec));
        const float ratio = (b.durationSec > 0.0f) ? std::clamp(b.remainingSec / b.durationSec, 0.0f, 1.0f) : 0.0f;
        s.activeBuffs.push_back({b.name, b.isDebuff, remSec, ratio});
    }
    if (full) {
        for (size_t i = 0; i < inventory_.bag.size(); ++i) {
            const auto& st = inventory_.bag[i];
            int d = 0, md = 0;
            int pwr = db_.itemBasePower(st.itemId, d, md);
            s.bagItems.push_back({static_cast<int>(i), st.itemId, static_cast<int16_t>(db_.itemIconId(st.itemId)), st.count,
                                  db_.itemEquipSlot(st.itemId), pwr, d, md, db_.itemName(st.itemId),
                                  st.grade, st.enchantLevel, st.optionCount});
        }
        for (int slot = 0; slot < Inventory::kEquipSlots; ++slot) {
            uint16_t eid = inventory_.equipped[activePartyIdx_][slot];
            if (eid > 0) {
                const auto& est = inventory_.equippedItems[activePartyIdx_][slot];
                int d = 0, md = 0;
                int pwr = db_.itemBasePower(eid, d, md);
                s.equipped[slot] = {-1, eid, static_cast<int16_t>(db_.itemIconId(eid)), 1, slot, pwr, d, md,
                                    db_.itemName(eid), est.grade, est.enchantLevel, est.optionCount};
            }
        }
        const auto& cskills = db_.activeSkillsForClass(static_cast<uint8_t>(party_[activePartyIdx_].classId));
        for (const auto& sk : cskills) {
            const int slv = party_[activePartyIdx_].skillLevel(sk.actId);
            s.skills.push_back({sk.actId, static_cast<int16_t>(sk.iconId), slv,
                                db_.evalActManaCost(sk.actId, std::max(1, slv)), sk.name});
        }
        const auto& rslots = mercenaries_.reserveSlots();
        for (int ri = 0; ri < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++ri) {
            const auto& rm = rslots[static_cast<size_t>(ri)];
            if (!rm.occupied) continue;
            s.reserveMercs.push_back({ri, rm.entity.classId, rm.entity.portraitIdx, rm.entity.level,
                                      rm.blessed, rm.entity.name, db_.className(rm.entity.classId)});
        }
    }
    if (full || scope == HudScope::Quests) {
        for (const auto& q : quests_.active) {
            QuestMetaInfo meta = db_.questMeta(q.questId);
            if ((meta.flags & 0x20u) != 0u) continue;
            std::string dropSrc;
            if (meta.completeType == 1 && !meta.objectives.empty()) {
                const auto& drops = db_.questDropMonstersForItem(meta.objectives[0].targetId);
                if (!drops.empty()) dropSrc = db_.monsterName(drops[0]);
            }
            std::string objLabel = meta.title;
            int curProg = static_cast<int>(q.progress);
            int reqProg = 1;
            if (!meta.objectives.empty()) {
                const auto& obj = meta.objectives[0];
                reqProg = std::max<int>(1, obj.requiredCount);
                std::string nm = (meta.completeType == 4) ? db_.monsterName(obj.targetId)
                               : ((meta.completeType == 3 || meta.completeType == 0) ? db_.npcName(obj.targetId)
                               : db_.itemName(obj.targetId));
                if (!nm.empty()) objLabel = std::move(nm);
                if (meta.completeType == 0) curProg = q.complete ? 1 : 0;
                else if (meta.completeType == 4 || meta.completeType == 3 || obj.completionEventId >= 0) {
                    curProg = static_cast<int>(q.objProgress[0]);
                    if (curProg == 0 && meta.objectives.size() == 1) curProg = static_cast<int>(q.progress);
                } else {
                    curProg = inventory_.itemCount(obj.targetId);
                }
            }
            s.quests.push_back({q.questId, q.complete != 0, meta.title,
                                meta.targetMapId >= 0 ? db_.mapName(static_cast<uint16_t>(meta.targetMapId)) : "",
                                meta.endNpcId >= 0 ? db_.npcName(static_cast<uint16_t>(meta.endNpcId)) : "",
                                std::move(objLabel), std::move(dropSrc), curProg, reqProg,
                                meta.summary});
        }
    }
    if (full || scope == HudScope::Map) {
        for (const auto& p : map_.data().portals) {
            if (phoneUi_ && p.destMapId==map_.mapId()) continue;
            const auto name=db_.mapName(p.destMapId);
            if (phoneUi_ && std::any_of(s.markers.begin(),s.markers.end(),
                [&](const auto& m) { return m.label==name && std::abs(m.tileX-int(p.x))<=2 &&
                                                         std::abs(m.tileY-int(p.y))<=2; })) continue;
            s.markers.push_back({0,p.x,p.y,name});
        }
        auto getQsMarker = [this](uint16_t q) { return quests_.questState(q); };
        for (const auto& n : npcs_) {
            if (!n.alive || n.refId==45) continue;
            const int ntx = static_cast<int>(n.pos.x) / 16;
            const int nty = static_cast<int>(n.pos.y) / 16;
            bool addedNpc = false;
            for (const auto& aq : quests_.active) {
                QuestMetaInfo meta = db_.questMeta(aq.questId);
                if (meta.endNpcId == static_cast<int16_t>(n.refId)) {
                    s.markers.push_back({static_cast<uint8_t>((quests_.canTurnIn(aq.questId) || meta.completeType == 0) ? 1 : 3), ntx, nty, n.name});
                    addedNpc = true;
                    break;
                }
            }
            if (!addedNpc && db_.hasQuestOfferedByNpc(n.refId, getQsMarker)) {
                s.markers.push_back({2, ntx, nty, n.name});
            } else if (!addedNpc && phoneUi_ && !n.name.empty()) {
                s.markers.push_back({4,ntx,nty,n.name});
            }
        }
    }
    return s;
}

} // namespace inotia3::native
