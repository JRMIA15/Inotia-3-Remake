#include "game_app.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace inotia3::native {

namespace {

struct YDrawable {
    float sortY = 0.0f;
    TextureHandle tex = 0;
    Rect src{};
    Rect dst{};
    bool flipH = false;
    bool hasShadow = false;
    float shadowCx = 0.0f;
    float shadowCy = 0.0f;
    float hpFrac = -1.0f;
};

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

void GameApp::refreshSaveSlotSummaries() {
    for (int i = 0; i < 4; ++i) {
        std::string legacy = saveDir_ + "/save" + std::to_string(i) + ".dat";
        SaveSlotSummary s;
        NativeSave::readSlotSummary(slotPath(i), legacy, s);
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

Color GameApp::itemGradeColor(uint8_t grade, bool onLightParchment) {
    if (onLightParchment) {
        switch (grade) {
            case 1: return {24, 78, 152, 255};   // Magic blue (high contrast on parchment)
            case 2: return {140, 82, 12, 255};   // Rare amber
            case 3: return {102, 34, 138, 255};  // Epic violet
            case 4: return {158, 28, 24, 255};   // Unique crimson
            default: return {75, 57, 45, 255};   // Normal dark ink
        }
    }
    switch (grade) {
        case 1: return {128, 198, 255, 255}; // Magic
        case 2: return {255, 212, 92, 255};  // Rare
        case 3: return {214, 152, 255, 255}; // Epic
        case 4: return {255, 132, 108, 255}; // Unique
        default: return {245, 236, 216, 255};
    }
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
    if (audio_ && !audioMuted_) audio_->playBgm("Title.ogg", true);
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
    pr.age = 0.0f;
    pr.maxAge = 1.2f;
}

void GameApp::updateProjectiles(float dt) {
    for (auto& pr : projectilePool_) {
        if (!pr.active) continue;
        pr.age += dt;
        if (pr.age >= pr.maxAge) { pr.active = false; continue; }
        Entity* tgt = nullptr;
        if (pr.targetMonsterId != 0) {
            for (auto& m : monsters_) {
                if (m.id == pr.targetMonsterId && m.alive) { tgt = &m; break; }
            }
        } else {
            // Untargeted forward projectile: hit first alive monster within 20px
            for (auto& m : monsters_) {
                if (!m.alive) continue;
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
                Entity& atk = party_[std::clamp(pr.attackerPartyIdx, 0, 2)];
                ActSkillData sk = db_.actSkillMeta(pr.actId, pr.skillLv);
                Vec2 hitPos = tgt->pos;
                if (pr.isSkill && pr.aoeOnImpact) {
                    std::array<uint32_t, 8> hitIds{};
                    int hitCnt = 0;
                    const float r2 = pr.aoeRadiusPx * pr.aoeRadiusPx;
                    for (const auto& m : monsters_) {
                        if (!m.alive || hitCnt >= 8) continue;
                        float mdx = m.pos.x - hitPos.x;
                        float mdy = m.pos.y - hitPos.y;
                        if (mdx * mdx + mdy * mdy <= r2) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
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
                if (pr.impactEffectId >= 0) {
                    spawnEffectById(hitPos, pr.impactEffectId, pr.flipH);
                } else if (pr.effectId >= 0) {
                    spawnEffectById(hitPos, pr.effectId, pr.flipH);
                }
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
        pr.pos.x += pr.vel.x * dt;
        pr.pos.y += pr.vel.y * dt;
    }
}

void GameApp::spawnEffectById(Vec2 pos, int16_t effectId, bool flipH) {
    if (effectId < 0) return;
    EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(effectId));
    if (!ei.valid) return;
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
    ef.animChunkIdx = ei.animChunkIdx;
    ef.packId = pk;
    ef.layer = (ei.layer == 0) ? 0u : static_cast<uint8_t>(ei.layer);
    // 1:1 EFFECTINFOBASE: flags & 0x04 is player-group visibility, NOT additive.
    ef.flags = static_cast<uint8_t>(ei.flags & ~0x04u);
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
    if (!e.alive) return;
    auto drawAuraFx = [&](int8_t fxId) {
        if (fxId < 0) return;
        const EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(fxId));
        if (!ei.valid || ((ei.layer == 0) != groundPass)) return;
        const uint8_t pk = static_cast<uint8_t>(std::max<int8_t>(0, ei.packId));
        const uint32_t fc = std::max(1u, sprites_.effectFrameCount(ei.animChunkIdx, pk));
        const uint32_t step = static_cast<uint32_t>(animTime_ * 12.0f) % fc;
        const CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + pk), ei.animChunkIdx, step, nullptr, -1, false, true);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            const float cx = (e.pos.x - wv.camX) * wv.scale;
            const float cy = (e.pos.y - wv.camY) * wv.scale;
            const bool add = cs.additive || ((ei.flags & 0x04u) != 0u);
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 215}, add);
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
    vp_ = vp;
    if (map_.mapId() >= 0) {
        map_.snapCamera(party_[activePartyIdx_].pos, vp_);
    }
}

void GameApp::setWorldViewHeight(float h) {
    map_.setViewHeight(h);
    if (map_.mapId() >= 0) {
        map_.snapCamera(party_[activePartyIdx_].pos, vp_);
    }
}

void GameApp::resetOutOfCombatTimer() {
    outOfCombatTimer_ = 0.0f;
    outOfCombatRegenAccum_ = 0.0f;
}

void GameApp::playSfxById(int16_t sfxId) const {
    if (!audio_ || audioMuted_ || sfxId < 0) return;
    const std::string fn = db_.sfxFilename(sfxId);
    if (!fn.empty()) audio_->playSfx(fn);
}

void GameApp::playCombatHitSound(const Entity& attacker, int attackerPartyIdx, uint16_t actId, CombatOutcome outcome) const {
    // 1:1 CHAR_PlayHitSound @0x7dda0
    if (!audio_ || audioMuted_) return;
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
    prologueBlockActive_ = true;
    resetOutOfCombatTimer();
    if (!hasSavedMainHero_) {
        savedMainHero_ = party_[0];
        savedHeroEquip_ = inventory_.equipped[0];
        savedHeroEquipItems_ = inventory_.equippedItems[0];
        savedHeroShortcuts_ = inventory_.shortcuts;
        hasSavedMainHero_ = true;
    }
    NpcAbilityData ab = db_.npcAbilityData(283);
    party_[0].refId = 283;
    party_[0].name = "Lasiel";
    party_[0].classId = ab.classId;
    party_[0].level = ab.level;
    party_[0].portraitIdx = db_.portraitIconForChar(2, 283, ab.classId);
    if (ab.hasStats) party_[0].baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men};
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
    prologueBlockActive_ = false;
    resetOutOfCombatTimer();
    if (hasSavedMainHero_) {
        party_[0] = savedMainHero_;
        inventory_.equipped[0] = savedHeroEquip_;
        inventory_.equippedItems[0] = savedHeroEquipItems_;
        inventory_.shortcuts = savedHeroShortcuts_;
        party_[0].refId = 0;
        hasSavedMainHero_ = false;
    }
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

bool GameApp::init(const std::string& resDir, const std::string& saveDir,
                   ViewportConfig vp, IAudioSink* audio) {
    resDir_ = resDir;
    saveDir_ = saveDir;
    vp_ = vp;
    audio_ = audio;

    if (!db_.load(resDir_)) return false;
    monsterInfoCache_.clear();
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
    sprites_.loadAll(resDir_);
    fonts_.loadLanguage(resDir_, languageId_);
    map_.loadMap(resDir_, 10, db_, nullptr);
    classSelectMap_.loadMap(resDir_, 134, db_, nullptr);

    mode_ = AppMode::Title;
    startNewGame(1); // Pre-populate starter hero so demo/title looks alive
    mode_ = AppMode::Title;
    refreshSaveSlotSummaries();
    if (audio_ && !audioMuted_) audio_->playBgm("Title.ogg", true);
    return true;
}

void GameApp::selectClass(int id) {
    selectedClassId_ = ((id % 6) + 6) % 6;
}

EventCallbacks GameApp::makeEventCallbacks() {
    EventCallbacks cb;
    cb.onLoadMap = [this](int mapId) {
        cameraOverrideActive_ = false;
        cutsceneWaitTimer_ = 0.0f;
        for (int i = 0; i < 3; ++i) {
            party_[i].hasCutsceneMove = false;
            party_[i].isMoving = false;
        }
        if (map_.loadMap(resDir_, mapId, db_, audioMuted_ ? nullptr : audio_)) {
            if (mapId >= 0 && mapId < 256) worldMapVisited_[static_cast<size_t>(mapId)] = 1;
            portalCooldownSec_ = 1.5f;
            pendingSpriteClear_ = true;
            groundLoot_.clearMapDrops();
            npcs_.clear();
            monsters_.clear();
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
        if (audio_) {
            std::string sfx = db_.sfxFilename(static_cast<int16_t>(sfxId));
            if (!sfx.empty()) audio_->playSfx(sfx);
        }
    };
    cb.onMoveHero = [this](int tileX, int tileY) {
        Entity& hero = party_[activePartyIdx_];
        hero.pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        hero.prevPos = hero.pos;
        map_.snapCamera(hero.pos, vp_);
    };
    cb.onSetCameraTile = [this](int tileX, int tileY) {
        cameraOverrideActive_ = true;
        cameraOverridePos_ = {tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f};
        map_.snapCamera(cameraOverridePos_, vp_);
    };
    cb.onFocusActor = [this](uint8_t actorType, uint16_t actorId) {
        if (actorType == 0) {
            cameraOverrideActive_ = false;
            map_.snapCamera(party_[activePartyIdx_].pos, vp_);
            return;
        }
        if (actorType == 2 && actorId == 283) {
            cameraOverrideActive_ = true;
            cameraOverridePos_ = party_[activePartyIdx_].pos;
            map_.snapCamera(cameraOverridePos_, vp_);
            return;
        }
        for (const auto& m : monsters_) {
            if (m.refId == actorId) {
                cameraOverrideActive_ = true;
                cameraOverridePos_ = m.pos;
                map_.snapCamera(cameraOverridePos_, vp_);
                return;
            }
        }
        for (const auto& n : npcs_) {
            if (n.refId == actorId) {
                cameraOverrideActive_ = true;
                cameraOverridePos_ = n.pos;
                map_.snapCamera(cameraOverridePos_, vp_);
                return;
            }
        }
    };
    cb.onCameraShake = [this](int) {
        map_.triggerShake(0.35f, 3.0f);
    };
    cb.onSpawnActor = [this](uint8_t actorType, uint16_t actorId, int tileX, int tileY, bool hostile, bool forceNew) {
        Vec2 pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
        if (actorType == 0) {
            Entity& hero = party_[0];
            hero.pos = pos;
            hero.prevPos = pos;
            if (!cameraOverrideActive_) map_.snapCamera(hero.pos, vp_);
            return;
        }
        if (actorType == 2 && actorId == 283 && prologueBlockActive_) {
            Entity& hero = party_[0];
            hero.refId = 283;
            hero.pos = pos;
            hero.prevPos = pos;
            return;
        }
        if (hostile || actorType == 1) {
            if (!forceNew) {
                for (auto& existing : monsters_) {
                    if (existing.refId == actorId) {
                        existing.pos = pos;
                        existing.prevPos = pos;
                        existing.alive = true;
                        eventCombatActive_ = true;
                        return;
                    }
                }
            }
            MonsterDataInfo ms = db_.monsterStats(actorId);
            Entity e;
            e.id = nextEntityId_++;
            e.kind = EntityKind::Monster;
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
            rebuildCharAttrs(e, nullptr, nullptr, db_);
            monsters_.push_back(std::move(e));
            eventCombatActive_ = true;
        } else {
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
            e.refId = actorId;
            e.name = db_.npcName(actorId);
            if (e.name.empty()) e.name = "Villager";
            e.pos = pos;
            e.prevPos = pos;
            npcs_.push_back(std::move(e));
        }
    };
    cb.onMoveActor = [this](uint8_t actorType, uint16_t actorId, int tileX, int tileY) {
        Vec2 dest = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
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
        for (auto& m : monsters_) if (m.refId == actorId) { beginWalkToward(m, dest); return; }
        for (auto& n : npcs_) if (n.refId == actorId) { beginWalkToward(n, dest); return; }
        if (actorType == 1) {
            MonsterDataInfo ms = db_.monsterStats(actorId);
            Entity e;
            e.id = nextEntityId_++;
            e.kind = EntityKind::Monster;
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
            rebuildCharAttrs(e, nullptr, nullptr, db_);
            monsters_.push_back(std::move(e));
            eventCombatActive_ = true;
        } else {
            Entity e;
            e.id = nextEntityId_++;
            e.kind = EntityKind::Npc;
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
            party_[0].facing = d;
            return;
        }
        for (auto& m : monsters_) if (m.refId == actorId) { m.facing = d; return; }
        for (auto& n : npcs_) if (n.refId == actorId) { n.facing = d; return; }
    };
    cb.onActorAction = [this](uint8_t actorType, uint16_t actorId, uint8_t actionKind) {
        if (actorType == 0 || (actorType == 2 && actorId == 283 && prologueBlockActive_)) {
            party_[0].actorActionOverride = actionKind;
            party_[0].actorActionTimer = 0.85f;
            party_[0].animTimer = 0.0f;
            return;
        }
        for (auto& m : monsters_) if (m.refId == actorId) { m.actorActionOverride = actionKind; m.actorActionTimer = 0.85f; m.animTimer = 0.0f; return; }
        for (auto& n : npcs_) if (n.refId == actorId) { n.actorActionOverride = actionKind; n.actorActionTimer = 0.85f; n.animTimer = 0.0f; return; }
    };
    cb.onMapEffect = [this](int effectType) {
        mapEffectMode_ = effectType;
    };
    cb.onHideMapActor = [this](uint8_t actorType, uint16_t actorId, int mapId) {
        uint64_t hk = (static_cast<uint64_t>(mapId & 0xffff) << 32) |
                      (static_cast<uint64_t>(actorType) << 16) |
                      static_cast<uint64_t>(actorId);
        hiddenMapActors_.insert(hk);
        if (actorType == 1) {
            monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                           [actorId](const Entity& m) { return m.refId == actorId; }), monsters_.end());
        } else {
            npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(),
                                       [actorId](const Entity& n) { return n.refId == actorId; }), npcs_.end());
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
    cb.onRegisterMapNpc = [this](uint8_t actorType, uint16_t actorId, int mapId, int tileX, int tileY) {
        for (auto& rec : persistentNpcs_) {
            if (rec.actorType == actorType && rec.actorId == actorId) {
                rec.mapId = static_cast<int16_t>(mapId);
                rec.tileX = static_cast<uint8_t>(std::clamp(tileX, 0, 255));
                rec.tileY = static_cast<uint8_t>(std::clamp(tileY, 0, 255));
                return;
            }
        }
        persistentNpcs_.push_back({actorType, actorId, static_cast<int16_t>(mapId),
                                   static_cast<uint8_t>(std::clamp(tileX, 0, 255)),
                                   static_cast<uint8_t>(std::clamp(tileY, 0, 255))});
        if (mapId == map_.mapId() && actorType == 2) {
            Entity n;
            n.id = static_cast<uint32_t>(1000 + actorId);
            n.kind = EntityKind::Npc;
            n.refId = actorId;
            n.name = db_.npcName(actorId);
            if (n.name.empty()) n.name = "Villager";
            n.pos = map_.collision().findNearestWalkable({tileX * 16.0f + 8.0f, tileY * 16.0f + 8.0f});
            n.prevPos = n.pos;
            npcs_.push_back(std::move(n));
        }
    };
    cb.onUnregisterMapNpc = [this](uint8_t actorType, uint16_t actorId) {
        persistentNpcs_.erase(std::remove_if(persistentNpcs_.begin(), persistentNpcs_.end(),
                                             [actorType, actorId](const PersistentNpcRecord& r) {
                                                 return r.actorType == actorType && r.actorId == actorId;
                                             }), persistentNpcs_.end());
        npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(),
                                   [actorId](const Entity& n) { return n.refId == actorId; }), npcs_.end());
    };
    cb.onFade = [this](bool fadeOut) {
        fadeTarget_ = fadeOut ? 0.85f : 0.0f;
    };
    cb.onActivateMonster = [this](uint16_t monId) {
        for (auto& m : monsters_) {
            if (m.refId == monId) m.alive = true;
        }
        eventCombatActive_ = true;
    };
    cb.onQuestOp = [this](uint16_t questId, bool complete) {
        quests_.setQuestState(questId, complete ? 2 : 1);
        if (!complete) {
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
        }
    };
    cb.onSetQuestState = [this](uint16_t questId, uint8_t newState) {
        quests_.setQuestState(questId, newState);
        if (newState == 1) {
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
        }
    };
    cb.onQuestEvent = [this](uint16_t paramA, uint32_t) {
        quests_.onTalkNpc(paramA, db_);
    };
    cb.onGiveItem = [this](uint16_t itemId, int count) {
        if (itemId == 0) return;
        inventory_.addItem(itemId, std::max(1, count));
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
    };
    cb.onRemoveItemOrGold = [this](uint16_t itemId, int amount) {
        if (itemId == 0) {
            inventory_.gold = std::max(0, inventory_.gold - std::max(0, amount));
        } else {
            inventory_.removeItem(itemId, std::max(1, amount));
            quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        }
    };
    cb.onPartyInclude = [this](uint8_t, uint16_t actorId) {
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) return;
        }
        for (int i = 1; i < 3; ++i) {
            if (!partyPresent_[i]) {
                Entity& ally = party_[i];
                ally = Entity{};
                ally.id = static_cast<uint32_t>(10 + i);
                ally.kind = EntityKind::Ally;
                ally.refId = actorId;
                ally.classId = (i % 6);
                ally.name = db_.npcName(actorId);
                if (ally.name.empty()) ally.name = "Companion";
                ally.portraitIdx = db_.portraitIconForChar(2, actorId, ally.classId);
                ally.level = party_[0].level;
                ally.baseStats = {10, 10, 10, 10, 10};
                ally.pos = party_[activePartyIdx_].pos;
                ally.prevPos = ally.pos;
                partyPresent_[i] = true;
                recomputePartyStats();
                ally.hp = ally.stats.maxHp;
                ally.mp = ally.stats.maxMp;
                return;
            }
        }
    };
    cb.onPartyExclude = [this](uint8_t, uint16_t actorId) {
        for (int i = 1; i < 3; ++i) {
            if (partyPresent_[i] && party_[i].refId == actorId) {
                partyPresent_[i] = false;
                if (activePartyIdx_ == i) activePartyIdx_ = 0;
                return;
            }
        }
    };
    cb.onPrologueBlock = [this](bool enable) {
        if (enable) enterLasielPrologue();
        else exitLasielPrologue();
    };
    cb.onSwapMainPlayer = [this](uint8_t actorType, uint16_t actorId) {
        if (actorType == 0 && actorId == 0 && hasSavedMainHero_) {
            exitLasielPrologue();
        } else if (actorType == 2 && actorId == 283) {
            enterLasielPrologue();
        }
    };
    cb.onActorHate = [this](uint8_t, uint16_t, int, int) {
        eventCombatActive_ = true;
        resetOutOfCombatTimer();
        for (auto& m : monsters_) {
            if (m.alive && m.hp > 0) m.aggroed = true;
        }
    };
    cb.onActorHeal = [this](uint8_t, uint16_t, int deltaHp) {
        Entity& hero = party_[activePartyIdx_];
        if (!hero.alive || hero.hp <= 0) return;
        if (deltaHp < 0) {
            applyDamageToPartyMember(hero, hero, -deltaHp, CombatOutcome::Normal);
        } else {
            hero.hp = std::clamp(hero.hp + deltaHp, 1, hero.stats.maxHp);
        }
    };
    cb.onPartyBuff = [this](uint16_t buffId, uint8_t level) {
        uint8_t slv = std::max<uint8_t>(1u, level);
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i] || !party_[i].alive) continue;
            applyBuffToEntity(party_[i], buffId, slv);
        }
        recomputePartyStats();
    };
    cb.onActorSetLevel = [this](uint8_t, uint16_t, int level) {
        if (level <= 0) return;
        const int maxLv = db_.maxCharacterLevel();
        party_[activePartyIdx_].level = std::clamp(level, 1, maxLv);
        party_[activePartyIdx_].exp = 0;
        recomputePartyStats();
        party_[activePartyIdx_].hp = party_[activePartyIdx_].stats.maxHp;
        party_[activePartyIdx_].mp = party_[activePartyIdx_].stats.maxMp;
    };
    cb.onShowTip = [this](const std::string& tipText) {
        eventTipToast_ = tipText;
        eventTipTimer_ = 3.5f;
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
    cb.getHeroName = [this]() { return party_[activePartyIdx_].name; };
    cb.getHeroClassId = [this]() { return party_[activePartyIdx_].classId; };
    return cb;
}

void GameApp::startNewGame(int classId) {
    classId = std::clamp(classId, 0, 5);
    selectedClassId_ = classId;
    partyPresent_ = {true, false, false};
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
    hero.classId = classId;
    hero.portraitIdx = ci.portraitIdx;
    hero.name = "Lucio";
    hero.level = 1;
    hero.baseStats = {ci.str, ci.dex, ci.vit, ci.intel, ci.men, ci.luk};
    hero.pos = map_.collision().findNearestWalkable({256.0f, 752.0f});
    hero.prevPos = hero.pos;

    inventory_ = Inventory{};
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
    pauseSkillPane_ = 0;
    pauseSubCursor_ = 0;
    pauseDetailOpen_ = false;
    portalCooldownSec_ = 1.5f;
    cutsceneWaitTimer_ = 0.0f;
    recipeBookBits_.fill(0);
    worldMapVisited_.fill(0);
    worldMapVisited_[10] = 1;
    fadeAlpha_ = 0.0f;
    fadeTarget_ = 0.0f;

    auto cb = makeEventCallbacks();
    // 1:1 with GAME_StartNewGame: directly trigger opening event 0
    if (events_.triggerEventById(0, db_, cb)) {
        mode_ = AppMode::Cutscene;
    } else {
        populateMapEntities(map_.mapId());
        mode_ = AppMode::Gameplay;
    }
    if (!audioMuted_ && audio_) {
        const MapInfo& mi = db_.mapInfo(static_cast<uint16_t>(map_.mapId()));
        if (mi.bgmId != 255) {
            std::string bgm = db_.bgmFilename(mi.bgmId);
            if (!bgm.empty()) audio_->playBgm(bgm, true);
        }
        std::string amb = db_.ambientSfxFilename(mi.ambientSfxId);
        if (!amb.empty()) audio_->playAmbient(amb, true);
    }
    map_.snapCamera(hero.pos, vp_);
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

void GameApp::populateMapEntities(int mapId) {
    auto isHidden = [&](uint8_t actorType, uint16_t actorId) {
        uint64_t key = (static_cast<uint64_t>(mapId) << 32) | (static_cast<uint64_t>(actorType) << 16) | actorId;
        return hiddenMapActors_.count(key) > 0;
    };

    // 1. Spawn map NPCs placed directly in m*.dat (exact tile*16+8, no findNearestWalkable drift)
    for (const auto& sp : map_.data().mapNpcs) {
        if (sp.kind != 0 || isHidden(2, sp.npcId)) continue;
        const float px = sp.x * 16.0f + 8.0f;
        const float py = sp.y * 16.0f + 8.0f;
        bool exists = false;
        for (const auto& n : npcs_) {
            if (n.refId == sp.npcId && std::abs(n.pos.x - px) < 4.0f && std::abs(n.pos.y - py) < 4.0f) {
                exists = true;
                break;
            }
        }
        if (exists) continue;
        Entity n;
        n.id = static_cast<uint32_t>(1000 + sp.npcId);
        n.kind = EntityKind::Npc;
        n.refId = sp.npcId;
        n.name = db_.npcName(sp.npcId);
        if (n.name.empty()) n.name = "Villager";
        n.pos = {px, py};
        n.prevPos = n.pos;
        n.facing = 0;
        npcs_.push_back(std::move(n));
    }

    // 2. Apply persistent story NPCs registered via op=33/34 (1:1 CHARLOCSYSTEM_Load @0x083704)
    for (const auto& rec : persistentNpcs_) {
        if (rec.mapId != mapId || rec.actorType != 2 || isHidden(2, rec.actorId)) continue;
        const float px = rec.tileX * 16.0f + 8.0f;
        const float py = rec.tileY * 16.0f + 8.0f;
        bool moved = false;
        for (auto& n : npcs_) {
            if (n.refId == rec.actorId) {
                n.pos = {px, py};
                n.prevPos = n.pos;
                n.facing = 0;
                moved = true;
                break;
            }
        }
        if (moved) continue;
        Entity n;
        n.id = static_cast<uint32_t>(1000 + rec.actorId);
        n.kind = EntityKind::Npc;
        n.refId = rec.actorId;
        n.name = db_.npcName(rec.actorId);
        if (n.name.empty()) n.name = "Villager";
        n.pos = {px, py};
        n.prevPos = n.pos;
        n.facing = 0;
        npcs_.push_back(std::move(n));
    }

    // 3. Skip random monster spawns on town/interior/prologue maps or during active event combat
    const bool isSafeOrScripted = (mapId == 2 || mapId == 7 || mapId == 8 || mapId == 9 || mapId == 10);
    if (isSafeOrScripted || eventCombatActive_) return;

    if (!monsters_.empty()) return;
    // Prefer 1:1 monster spawners from m*.dat (entryType == 2 / GENSYSTEM_Add)
    if (!map_.data().mapMonsterSpawns.empty()) {
        size_t idx = 0;
        for (const auto& sp : map_.data().mapMonsterSpawns) {
            if (idx >= 16) break;
            if (isHidden(1, sp.monsterId)) continue;
            MonsterDataInfo ms = db_.monsterStats(sp.monsterId);
            Entity m;
            m.id = static_cast<uint32_t>(200 + idx);
            m.refId = sp.monsterId;
            m.isBoss = (ms.grade >= 2 || ms.displayType == 5 || BossAi::isNamedBoss(sp.monsterId));
            m.kind = m.isBoss ? EntityKind::Boss : EntityKind::Monster;
            m.name = ms.name;
            m.level = ms.level;
            m.exp = static_cast<uint32_t>(ms.exp);
            m.stats.maxHp = ms.maxHp;
            m.hp = m.stats.maxHp;
            m.stats.physDmg = ms.physDmg;
            m.stats.physDef = ms.physDef;
            m.aggroRangePx = static_cast<float>(ms.sightTiles) * 16.0f;
            m.moveSpeedPx = std::max(16.0f, static_cast<float>(ms.moveSpeed) * 11.0f);
            m.atkDelaySec = std::max(0.65f, static_cast<float>(ms.attackDelay) / 12.0f);
            m.aggroed = eventCombatActive_;
            const Vec2 rawPos{sp.x * 16.0f + 8.0f, sp.y * 16.0f + 8.0f};
            m.pos = map_.collision().isWalkable(rawPos.x, rawPos.y) ? rawPos : map_.collision().findNearestWalkable(rawPos);
            m.prevPos = m.pos;
            m.spawnPos = m.pos;
            rebuildCharAttrs(m, nullptr, nullptr, db_);
            monsters_.push_back(std::move(m));
            ++idx;
        }
        return;
    }
    // No synthetic fallback spawns: maps without m*.dat monster spawners stay empty (towns/interiors/safe zones).
}

void GameApp::switchPartyMember(int idx0to2) {
    if (idx0to2 >= 0 && idx0to2 < 3 && partyPresent_[idx0to2]) {
        activePartyIdx_ = idx0to2;
    }
}

void GameApp::applyBuffToEntity(Entity& target, uint16_t buffId, uint8_t skillLv) {
    if (buffId == 0) return;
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
    // 1:1 CHAR_InitializeFromBuff @0x79aca: BUFFUNITBASE type==4 links status state
    for (int k = 0; k < bc; ++k) {
        if (bUnits[static_cast<size_t>(k)].type == 4u) {
            const uint8_t stId = bUnits[static_cast<size_t>(k)].attrOrState;
            if (stId < Entity::kMaxCharStates) {
                target.stateTimers[stId] = std::max(target.stateTimers[stId], dur);
                if (stId == 3u) target.stunTimer = std::max(target.stunTimer, dur);
            }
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
                if (target.hp == 0) {
                    handleMonsterKilled(caster, target);
                    break;
                }
            } else {
                applyCombatSideEffects(caster, target, res, false);
                if (applyDamageToPartyMember(caster, target, totalDmg, res.outcome)) break;
            }

            // 1:1 Weapon Specialization bonus strike (0x7e600..0x7e628)
            if (u.utype == 0u && res.damage > 0 && target.alive && targetIsMonster && caster.getAttr(48) > 0) {
                rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                if ((1 + static_cast<int>(rngSeed_ % 999u)) < caster.getAttr(48)) {
                    const CombatResolveResult res2 = resolvePhysicalAttack(caster, target, dmgIn, actId, db_, rngSeed_);
                    if (res2.damage > 0) {
                        target.hp = std::max(0, target.hp - res2.damage);
                        spawnFloatNum({target.pos.x + 6.0f, target.pos.y - 24.0f}, res2.damage, res2.outcome == CombatOutcome::Critical, false, 0.8f, false, res2.outcome);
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
                    for (auto& sc : inventory_.shortcuts) {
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
                e.hp = std::max(0, e.hp - dr.hpDamage);
                spawnFloatNum({e.pos.x, e.pos.y - 18.0f}, dr.hpDamage, false, false, 0.75f, false);
                if (e.hp == 0) handleMonsterKilled(party_[activePartyIdx_], e);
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
            mode_ = AppMode::Cutscene;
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
        target.stateTimer = 0.0f;
        target.buffs.clear();
        for (int pi = 1; pi < 3; ++pi) {
            if (&target == &party_[pi]) {
                groundLoot_.addDeadMercenary(map_.mapId(), static_cast<int8_t>(pi), target.pos);
                break;
            }
        }
        if (&target == &party_[activePartyIdx_]) {
            for (int step = 1; step <= 3; ++step) {
                int next = (activePartyIdx_ + step) % 3;
                if (partyPresent_[next] && party_[next].alive && party_[next].hp > 0) {
                    activePartyIdx_ = next;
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
        for (auto& sc : inventory_.shortcuts) sc.cooldownSec = 0.0f;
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

void GameApp::dealDamageToMonster(Entity& attacker, Entity& m, const ActSkillData* skill, int /*skillLv*/) {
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

void GameApp::handleMonsterKilled(Entity& attacker, Entity& m) {
    (void)attacker;
    if (!m.alive && m.state == CharState::Dead) return;
    {
        m.alive = false;
        m.state = CharState::Dead;
        m.clearHate();
        defeatedEventMonsters_.insert(m.refId);
        if (audio_ && !audioMuted_) {
            MonsterDataInfo msi = db_.monsterStats(m.refId);
            if (msi.sfxDeath > 0) {
                std::string sfx = db_.sfxFilename(static_cast<int16_t>(msi.sfxDeath));
                if (!sfx.empty()) audio_->playSfx(sfx);
            }
        }
        uint32_t expGain = (m.exp > 0) ? m.exp : 30u;
        grantExpToParty(expGain);
        inventory_.gold += 10 + m.level * 5;
        bool qReady = quests_.onMonsterKilled(m.refId, db_);
        auto dropTbl = db_.monsterDropTable(m.refId);
        for (const auto& dr : dropTbl) {
            if (dr.isQuestDrop) {
                bool needed = false;
                for (const auto& aq : quests_.active) {
                    if (aq.complete) continue;
                    QuestMetaInfo qm = db_.questMeta(aq.questId);
                    for (const auto& obj : qm.objectives) {
                        if (obj.targetId == dr.itemId) { needed = true; break; }
                    }
                    if (needed) break;
                }
                if (!needed) continue;
            }
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            if ((rngSeed_ % 100u) < dr.chancePct) {
                const float ox = static_cast<float>(static_cast<int>(rngSeed_ & 15u) - 8);
                const float oy = static_cast<float>(static_cast<int>((rngSeed_ >> 4) & 7u) - 4);
                Vec2 dropPos = map_.collision().clampToMap({m.pos.x + ox, m.pos.y + oy});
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
            mode_ = AppMode::Cutscene;
        } else {
            kctx.triggerReason = 4;
            if (events_.checkAndTriggerEvents(db_, kctx, cb)) {
                mode_ = AppMode::Cutscene;
            } else if (qReady) {
                kctx.triggerReason = 0;
                if (events_.checkAndTriggerEvents(db_, kctx, cb)) {
                    mode_ = AppMode::Cutscene;
                }
            }
        }
    }
}

bool GameApp::triggerAttack() {
    Entity& hero = party_[activePartyIdx_];
    if (!hero.alive || hero.atkCooldown > 0.0f) return false;
    resetOutOfCombatTimer();
    uint8_t atkAct = db_.basicAttackActId(hero.classId, inventory_.equipped[activePartyIdx_][6]);
    ActSkillData basicMeta = db_.actSkillMeta(atkAct, 1);
    const bool isRanged = basicMeta.isProjectile || hero.classId == 3 || hero.classId == 4 || hero.classId == 5;
    const float atkRange = isRanged ? 155.0f : 48.0f;

    Entity* best = nullptr;
    if (lockedTargetMonsterId_ != 0) {
        for (auto& m : monsters_) {
            if (!m.alive || m.id != lockedTargetMonsterId_) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            if (dx * dx + dy * dy <= 165.0f * 165.0f) { best = &m; break; }
        }
    }
    if (!best) {
        float bestScore = 1e9f;
        for (auto& m : monsters_) {
            if (!m.alive) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq > 165.0f * 165.0f) continue;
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
        if (dx * dx + dy * dy > atkRange * atkRange) {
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
    uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
        static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 3u;
    if (fc == 0) fc = 3u;
    const float animDur = std::max(0.24f, static_cast<float>(fc) / 14.0f);
    const int wDelay = db_.weaponAttackDelay(inventory_.equipped[activePartyIdx_][6]);
    hero.atkCooldown = std::max(0.32f, static_cast<float>(wDelay) / 15.0f);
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
        if (!pe || !pe->alive || pe->isStealthed() || pe->hasState(11)) continue;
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
        if (!m.alive || hitCnt >= 8) continue;
        const float dx = m.pos.x - bombPos.x;
        const float dy = m.pos.y - bombPos.y;
        if (dx * dx + dy * dy <= kBombR2) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
    }
    for (int i = 0; i < hitCnt; ++i) {
        for (auto& m : monsters_) {
            if (m.id != hitIds[static_cast<size_t>(i)] || !m.alive) continue;
            const CombatResolveResult res = resolveMagicAttack(caster, m, baseDmg, 101, db_, rngSeed_);
            const int totalDmg = res.damage + res.bonusProcDamage;
            m.hp = std::max(0, m.hp - totalDmg);
            m.hitstunTimer = 0.14f;
            m.aggroed = true;
            addHateToMonster(m, caster, totalDmg);
            spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, totalDmg, res.outcome == CombatOutcome::Critical, false, 0.85f, false, res.outcome);
            applyCombatSideEffects(caster, m, res, true);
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
            if (!m.alive) continue;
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
    if (!shop_.open(npcId, isStall, db_)) {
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
    inventory_.removeItem(soul.itemId, 1);
    const std::string mName = mercenaries_.reserveSlots()[static_cast<size_t>(slotIdx)].entity.name;
    eventTipToast_ = "Recruited " + mName + "!";
    eventTipTimer_ = 2.2f;
    return true;
}

bool GameApp::swapReserveMercenary(int reserveIdx, int partySlot1or2) {
    if (!mercenaries_.swapWithParty(reserveIdx, partySlot1or2, party_, partyPresent_, inventory_, db_)) {
        return false;
    }
    recomputePartyStats();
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
        if (!inventory_.removeItem(kResurrectionScrollItemId, 1)) {
            eventTipToast_ = "Need Resurrection Scroll";
            eventTipTimer_ = 1.8f;
            return false;
        }
        party_[pi].alive = true;
        party_[pi].state = CharState::Idle;
        party_[pi].hp = std::max(1, party_[pi].stats.maxHp / 2);
        party_[pi].mp = std::max(0, party_[pi].stats.maxMp / 2);
        party_[pi].pos = tbPos;
        groundLoot_.removeDeadMercenary(map_.mapId(), static_cast<int8_t>(pi));
        spawnFloatNum({tbPos.x, tbPos.y - 18.0f}, party_[pi].hp, false, true, 1.0f, false);
        eventTipToast_ = "Revived " + party_[pi].name + "!";
        eventTipTimer_ = 2.0f;
        return true;
    }
    return false;
}

bool GameApp::hasNpcInteraction(uint16_t npcId) const {
    if (db_.isShopNpc(npcId) || db_.isStorageNpc(npcId) || db_.isInnNpc(npcId) || db_.isMixtureNpc(npcId)) {
        return true;
    }
    if (!db_.npcGreetingText(npcId).empty()) return true;
    if (db_.hasQuestOfferedByNpc(npcId, [this](uint16_t q) { return quests_.questState(q); })) return true;
    for (const auto& aq : quests_.active) {
        QuestMetaInfo meta = db_.questMeta(aq.questId);
        if (quests_.canTurnIn(aq.questId) && meta.endNpcId == static_cast<int16_t>(npcId)) return true;
        if (!aq.complete && meta.completeType == 0 && meta.endNpcId == static_cast<int16_t>(npcId)) return true;
    }
    const GameTable* tEvt = db_.table(TableId::EVTINFOBASE);
    const GameTable* tCond = db_.table(TableId::EVTCONDBASE);
    if (tEvt && tCond && tEvt->rowSize >= 8 && tCond->rowSize >= 6) {
        for (uint32_t evId = 0; evId < tEvt->rowCount; ++evId) {
            if (events_.completedEvents.count(static_cast<uint16_t>(evId)) > 0) continue;
            const uint8_t* er = tEvt->data.data() + static_cast<size_t>(evId) * tEvt->rowSize;
            uint16_t condId = static_cast<uint16_t>(er[0]) | (static_cast<uint16_t>(er[1]) << 8);
            uint8_t condCnt = er[2];
            for (uint8_t k = 0; k < condCnt; ++k) {
                uint32_t ci = static_cast<uint32_t>(condId) + k;
                if (ci >= tCond->rowCount) break;
                const uint8_t* cr = tCond->data.data() + static_cast<size_t>(ci) * tCond->rowSize;
                uint32_t p32 = static_cast<uint32_t>(cr[2]) | (static_cast<uint32_t>(cr[3]) << 8) |
                               (static_cast<uint32_t>(cr[4]) << 16) | (static_cast<uint32_t>(cr[5]) << 24);
                if (cr[0] == 3 && cr[1] == 2 && p32 == static_cast<uint32_t>(npcId)) return true;
            }
        }
    }
    return false;
}

bool GameApp::interactNearestNpc() {
    if (reviveNearestTombstone()) return true;
    const Entity& hero = party_[activePartyIdx_];
    Entity* bestNpc = nullptr;
    float bestScore = 1e9f;
    for (auto& n : npcs_) {
        if (!hasNpcInteraction(n.refId)) continue;
        float dx = n.pos.x - hero.pos.x;
        float dy = n.pos.y - hero.pos.y;
        float dSq = dx * dx + dy * dy;
        if (dSq > 36.0f * 36.0f) continue;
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
            mode_ = AppMode::Cutscene;
            return true;
        }

        quests_.onTalkNpc(n.refId, db_);
        quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
        for (size_t i = 0; i < quests_.active.size(); ++i) {
            uint16_t qid = quests_.active[i].questId;
            QuestMetaInfo meta = db_.questMeta(qid);
            if (quests_.canTurnIn(qid) && meta.endNpcId == static_cast<int16_t>(n.refId)) {
                QuestRewardInfo rw;
                if (quests_.turnInQuest(qid, db_, rw)) {
                    if (meta.completeType == 1 || meta.completeType == 2) {
                        for (const auto& obj : meta.objectives) {
                            const int req = obj.requiredCount > 0 ? static_cast<int>(obj.requiredCount) : 1;
                            inventory_.removeItem(obj.targetId, req);
                        }
                    }
                    grantExpToParty(static_cast<uint32_t>(std::max(0, rw.exp)));
                    inventory_.gold += rw.gold;
                    for (const auto& it : rw.items) inventory_.addItem(it.first, it.second, &db_);
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                    std::string msg = meta.completeSummary;
                    if (!msg.empty()) msg += "\n";
                    msg += "Reward: +" + std::to_string(rw.gold) + "G, +" + std::to_string(rw.exp) + " EXP.";
                    n.facing = hero.facing ^ 2;
                    events_.startCutscene(n.name, msg, true, 2, n.refId);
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
            quests_.acceptQuest(qid);
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
            std::string msg = meta.title;
            if (!meta.summary.empty()) {
                if (!msg.empty()) msg += "\n";
                msg += meta.summary;
            }
            n.facing = hero.facing ^ 2;
            events_.startCutscene(n.name, msg, true, 2, n.refId);
            mode_ = AppMode::Cutscene;
            return true;
        }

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
            events_.startCutscene(n.name, greeting, true, 2, n.refId);
            mode_ = AppMode::Cutscene;
            return true;
        }
        return false;
    }
    return false;
}

bool GameApp::castShortcutSlot(int slot0to5) {
    int idx = shortcutPage_ + std::clamp(slot0to5, 0, 5);
    ShortcutEntry& sc = inventory_.shortcuts[idx];
    if (sc.kind == 0 || sc.cooldownSec > 0.0f) return false;
    Entity& hero = party_[activePartyIdx_];
    if (sc.kind == 1) {
        int slv = hero.skillLevel(sc.id);
        if (slv <= 0) {
            eventTipToast_ = "Skill not learned";
            eventTipTimer_ = 1.5f;
            return false;
        }
        ActSkillData sk = db_.actSkillMeta(sc.id, slv);
        if (hero.mp < sk.mpCost) return false;
        if (hero.isSilenced()) {
            eventTipToast_ = "Silenced!";
            eventTipTimer_ = 1.2f;
            return false;
        }
        hero.mp -= sk.mpCost;
        AnimTypeInfo ai{};
        uint8_t effAct = static_cast<uint8_t>(sc.id);
        resolvePartyAnimParams(activePartyIdx_, static_cast<uint8_t>(sc.id), ai, effAct);
        static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
        uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
            static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 4u;
        if (fc == 0) fc = 4u;
        const float animDur = std::max(0.24f, static_cast<float>(fc) / 14.0f);
        hero.state = CharState::SkillCast;
        hero.activeSkillActId = sc.id;
        hero.stateTimer = animDur;
        hero.attackAnimTimer = animDur;
        hero.animTimer = 0.0f;
        sc.cooldownSec = sk.cooldownSec;
        sc.maxCooldownSec = sk.cooldownSec;
        // 1:1 CHAR_ProcessAction @0x7e9b0: caster VFX & SFX
        const bool hFlip = (hero.facing == 1);
        if (sk.castEffectId1 >= 0) spawnEffectById(hero.pos, sk.castEffectId1, hFlip);
        if (sk.castEffectId2 >= 0) spawnEffectById(hero.pos, sk.castEffectId2, hFlip);
        if (sk.castEffectId3 >= 0) spawnEffectById(hero.pos, sk.castEffectId3, hFlip);
        if (sk.castSfxId >= 0 && audio_ && !audioMuted_) {
            std::string sfx = db_.sfxFilename(sk.castSfxId);
            if (!sfx.empty()) audio_->playSfx(sfx);
        }
        if (sk.triggersShake) map_.triggerShake(0.20f, 2.5f);
        if (!sk.isHeal && !(sk.buffId > 0 && sk.buffTargetSelf)) {
            resetOutOfCombatTimer();
        }
        if (sk.buffId > 0 && sk.buffTargetSelf) {
            BuffMetaInfo bm = db_.buffMeta(sk.buffId);
            float dur = sk.buffDurationSec > 0.0f ? sk.buffDurationSec : 15.0f;
            for (int i = 0; i < 3; ++i) {
                if (!partyPresent_[i]) continue;
                if (!sk.isAoe && !sk.isHeal && i != activePartyIdx_) continue;
                bool refreshed = false;
                for (auto& b : party_[i].buffs) {
                    if (b.buffId == sk.buffId) {
                        b.skillLevel = static_cast<uint8_t>(std::max<int>(b.skillLevel, slv));
                        b.remainingSec = dur;
                        b.durationSec = dur;
                        refreshed = true;
                        break;
                    }
                }
                if (!refreshed) party_[i].buffs.push_back({sk.buffId, static_cast<uint8_t>(slv), bm.name, bm.isDebuff, dur, dur});
            }
            recomputePartyStats();
        }
        if (sk.isHeal) {
            if (sk.actId == 78) {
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
            // 1:1 Infuse Essence (sc=10 -> buffId=32 on active summon)
            if (!hasSummon()) {
                hero.mp += sk.mpCost;
                sc.cooldownSec = 0.0f;
                eventTipToast_ = "No active Golem";
                eventTipTimer_ = 1.4f;
                return false;
            }
            applyBuffToEntity(summon_, 32, static_cast<uint8_t>(slv));
            applySummonMasterAttrs(summon_, hero, db_);
            spawnEffectById(summon_.pos, 17, false);
            return true;
        }
        if (sk.actId == 101) {
            // 1:1 CHAR_Act_SummonBomb @0x7e1d8 (Explode Golem)
            if (!hasSummon()) {
                hero.mp += sk.mpCost;
                sc.cooldownSec = 0.0f;
                eventTipToast_ = "No active Golem";
                eventTipTimer_ = 1.4f;
                return false;
            }
            explodeGolem(hero, slv);
            return true;
        }
        if (sk.actId == 62) {
            // 1:1 CHAR_ProcessMultiShot @0x7a758: volley count from attr(81) (3 + lv/5)
            std::array<uint32_t, 8> targets{};
            int tgtCount = 0;
            for (const auto& m : monsters_) {
                if (!m.alive || tgtCount >= 8) continue;
                float dx = m.pos.x - hero.pos.x;
                float dy = m.pos.y - hero.pos.y;
                if (dx * dx + dy * dy <= 180.0f * 180.0f) targets[static_cast<size_t>(tgtCount++)] = m.id;
            }
            const int shots = std::clamp<int>(hero.getAttr(81) > 0 ? hero.getAttr(81) : (3 + slv / 5), 3, 8);
            Vec2 baseDir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            for (int si = 0; si < shots; ++si) {
                uint32_t tid = (tgtCount == 0) ? 0u : targets[static_cast<size_t>(si % tgtCount)];
                const float angle = (shots > 1) ? (-0.30f + 0.60f * static_cast<float>(si) / static_cast<float>(shots - 1)) : 0.0f;
                const float c = std::cos(angle), s = std::sin(angle);
                Vec2 dir{baseDir.x * c - baseDir.y * s, baseDir.x * s + baseDir.y * c};
                spawnProjectile({hero.pos.x, hero.pos.y - 10.0f}, tid, activePartyIdx_, sk.actId, slv, true, sk.hitEffectId, dir);
            }
            return true;
        }
        if (sk.actId == 99) {
            // 1:1 CHAR_ProcessMissileStorm @0x78da0: volley count from attr(81) (4 + lv/4) + lateral cycle 0/-24/+24
            std::array<uint32_t, 8> targets{};
            int tgtCount = 0;
            for (const auto& m : monsters_) {
                if (!m.alive || tgtCount >= 8) continue;
                float dx = m.pos.x - hero.pos.x;
                float dy = m.pos.y - hero.pos.y;
                if (dx * dx + dy * dy <= 180.0f * 180.0f) targets[static_cast<size_t>(tgtCount++)] = m.id;
            }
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
            Vec2 center{hero.pos.x + baseDir.x * 64.0f, hero.pos.y + baseDir.y * 64.0f};
            for (const auto& m : monsters_) {
                if (!m.alive) continue;
                float dx = m.pos.x - hero.pos.x;
                float dy = m.pos.y - hero.pos.y;
                if (dx * dx + dy * dy <= 160.0f * 160.0f) { center = m.pos; break; }
            }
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
                if (!m.alive || hitCnt >= 8) continue;
                float dx = m.pos.x - center.x;
                float dy = m.pos.y - center.y;
                if (dx * dx + dy * dy <= 72.0f * 72.0f) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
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
            Entity* tgt = nullptr;
            float bestD2 = 140.0f * 140.0f;
            for (auto& m : monsters_) {
                if (!m.alive) continue;
                float dx = m.pos.x - hero.pos.x;
                float dy = m.pos.y - hero.pos.y;
                float d2 = dx * dx + dy * dy;
                if (d2 < bestD2) { bestD2 = d2; tgt = &m; }
            }
            if (tgt) {
                float dx = tgt->pos.x - hero.pos.x;
                float dy = tgt->pos.y - hero.pos.y;
                float d = std::sqrt(bestD2);
                if (d > 14.0f) {
                    float step = std::min(64.0f, d - 12.0f);
                    hero.pos = map_.collision().moveWithSlide(hero.pos, {(dx / d) * step, (dy / d) * step});
                }
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (sk.hitEffectId >= 0) spawnEffectById(tgt->pos, sk.hitEffectId, hFlip);
                executeActUnitsOnTarget(hero, *tgt, sk.actId, slv, true, true);
                return true;
            }
        }
        if (sk.actId == 48) {
            // 1:1 CHAR_ProcessShadowAttack @0x7eb5c: teleport behind target, face target, execute units
            Entity* tgt = nullptr;
            if (lockedTargetMonsterId_ != 0) {
                for (auto& m : monsters_) {
                    if (m.id == lockedTargetMonsterId_ && m.alive) {
                        float dx = m.pos.x - hero.pos.x;
                        float dy = m.pos.y - hero.pos.y;
                        if (dx * dx + dy * dy <= 160.0f * 160.0f) tgt = &m;
                        break;
                    }
                }
            }
            if (!tgt) {
                float bestD2 = 160.0f * 160.0f;
                for (auto& m : monsters_) {
                    if (!m.alive) continue;
                    float dx = m.pos.x - hero.pos.x;
                    float dy = m.pos.y - hero.pos.y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < bestD2) { bestD2 = d2; tgt = &m; }
                }
            }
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
                if (sk.hitEffectId >= 0) spawnEffectById(tgt->pos, sk.hitEffectId, hero.facing == 1);
                executeActUnitsOnTarget(hero, *tgt, 48, slv, true, true);
                return true;
            }
        }
        if (sk.actId == 52) {
            // 1:1 CHAR_ProcessPoisonKill @0x7eebc: spread Poisoning (49) within 6 tiles (96px) if target is poisoned
            Entity* tgt = nullptr;
            if (lockedTargetMonsterId_ != 0) {
                for (auto& m : monsters_) {
                    if (m.id == lockedTargetMonsterId_ && m.alive) {
                        float dx = m.pos.x - hero.pos.x;
                        float dy = m.pos.y - hero.pos.y;
                        if (dx * dx + dy * dy <= 64.0f * 64.0f) tgt = &m;
                        break;
                    }
                }
            }
            if (!tgt) {
                float bestD2 = 64.0f * 64.0f;
                for (auto& m : monsters_) {
                    if (!m.alive) continue;
                    float dx = m.pos.x - hero.pos.x;
                    float dy = m.pos.y - hero.pos.y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < bestD2) { bestD2 = d2; tgt = &m; }
                }
            }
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
                        if (!m.alive || m.id == primaryId || spreadCnt >= 8) continue;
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
        if (sk.actId == 20) {
            // 1:1 CHAR_ProcessStormSwhirl @0x7ecec: spinning multi-tick AoE (3 ticks over ~0.85s)
            hero.state = CharState::SkillChannel;
            hero.stateTimer = 0.85f;
            hero.whirlTimer = 0.85f;
            hero.whirlTickAccum = 0.28f; // immediate first pulse
            hero.whirlSkillLv = slv;
            return true;
        }
        float rSq = sk.rangePx * sk.rangePx;
        std::vector<uint32_t> targetIds;
        uint32_t nearestId = 0;
        float nearestDSq = rSq + 1.0f;
        for (const auto& m : monsters_) {
            if (!m.alive) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq > rSq) continue;
            if (!sk.isAoe) {
                if (dSq < nearestDSq) { nearestDSq = dSq; nearestId = m.id; }
                continue;
            }
            targetIds.push_back(m.id);
        }
        auto findMonsterById = [&](uint32_t id) -> Entity* {
            for (auto& m : monsters_) if (m.id == id) return &m;
            return nullptr;
        };
        if (sk.isAoe) {
            for (uint32_t tid : targetIds) {
                if (mode_ != AppMode::Gameplay) break;
                Entity* mp = findMonsterById(tid);
                if (!mp || !mp->alive) continue;
                float dx = mp->pos.x - hero.pos.x;
                float dy = mp->pos.y - hero.pos.y;
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                Vec2 hitPos = mp->pos;
                executeActUnitsOnTarget(hero, *mp, sc.id, slv, true, true);
                if (sk.hitEffectId >= 0) spawnEffectById(hitPos, sk.hitEffectId, hFlip);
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
                    Vec2 hitPos = mp->pos;
                    executeActUnitsOnTarget(hero, *mp, sc.id, slv, true, true);
                    if (sk.hitEffectId >= 0) spawnEffectById(hitPos, sk.hitEffectId, hFlip);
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
        if (sc.id == kResurrectionScrollItemId) {
            for (int pi = 0; pi < 3; ++pi) {
                if (partyPresent_[pi] && !party_[pi].alive) {
                    if (!inventory_.removeItem(sc.id, 1)) return false;
                    party_[pi].alive = true;
                    party_[pi].state = CharState::Idle;
                    party_[pi].hp = std::max(1, party_[pi].stats.maxHp / 2);
                    party_[pi].mp = std::max(0, party_[pi].stats.maxMp / 2);
                    groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(pi));
                    playSfxById(5);
                    sc.cooldownSec = 1.0f;
                    sc.maxCooldownSec = 1.0f;
                    return true;
                }
            }
            eventTipToast_ = "No fallen ally";
            eventTipTimer_ = 1.4f;
            playSfxById(2);
            return false;
        }
        if (!hero.alive || hero.hp <= 0) return false;
        ItemRecoverInfo ri = db_.itemRecoverInfo(sc.id);
        if (ri.type == 0 || (ri.minVal == 0 && ri.maxVal == 0)) {
            eventTipToast_ = "Cannot use this item";
            eventTipTimer_ = 1.4f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeItem(sc.id, 1)) return false;
        quests_.onItemChanged(sc.id, inventory_.itemCount(sc.id), db_);
        int amount = static_cast<int>(ri.minVal);
        if (ri.maxVal > ri.minVal) {
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            amount += static_cast<int>(rngSeed_ % static_cast<uint32_t>(ri.maxVal - ri.minVal + 1));
        }
        if (ri.type == 2) {
            hero.mp = std::min(hero.stats.maxMp, hero.mp + amount);
        } else if (ri.type == 3) {
            hero.hp = std::min(hero.stats.maxHp, hero.hp + amount);
            hero.mp = std::min(hero.stats.maxMp, hero.mp + amount);
        } else {
            hero.hp = std::min(hero.stats.maxHp, hero.hp + amount);
        }
        playSfxById(5); // UI_Health
        spawnFloatNum({hero.pos.x, hero.pos.y - 18.0f}, amount, false, true, 0.85f, false);
        sc.cooldownSec = 1.0f;
        sc.maxCooldownSec = 1.0f;
        return true;
    }
    return false;
}

bool GameApp::discardBagIndex(int bagIdx) {
    if (bagIdx < 0 || bagIdx >= static_cast<int>(inventory_.bag.size())) return false;
    const uint16_t itemId = inventory_.bag[static_cast<size_t>(bagIdx)].itemId;
    if (db_.isQuestItem(itemId)) {
        eventTipToast_ = "Quest item cannot be dropped";
        eventTipTimer_ = 1.8f;
        playSfxById(2); // UI_Not
        return false;
    }
    const int stackCnt = inventory_.bag[static_cast<size_t>(bagIdx)].count;
    if (!inventory_.removeBagIndex(bagIdx, stackCnt)) return false;
    quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
    eventTipToast_ = "Discarded " + db_.itemName(itemId);
    eventTipTimer_ = 1.5f;
    playSfxById(1);
    return true;
}

bool GameApp::useOrEquipBagIndex(int bagIdx) {
    return useOrEquipBagIndexForChar(bagIdx, activePartyIdx_);
}

bool GameApp::useOrEquipBagIndexForChar(int bagIdx, int targetPartyIdx) {
    if (targetPartyIdx < 0 || targetPartyIdx >= 3 || !partyPresent_[targetPartyIdx]) return false;
    if (bagIdx < 0 || bagIdx >= static_cast<int>(inventory_.bag.size())) return false;
    const uint16_t itemId = inventory_.bag[static_cast<size_t>(bagIdx)].itemId;
    Entity& target = party_[targetPartyIdx];

    if (db_.isMercenarySoulItem(itemId)) {
        return recruitMercenaryFromBag(bagIdx);
    }
    if (db_.isRecipeBookItem(itemId)) {
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        const size_t bitIdx = static_cast<size_t>(itemId % 56u);
        recipeBookBits_[bitIdx / 8u] |= static_cast<uint8_t>(1u << (bitIdx % 8u));
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        eventTipToast_ = "Learned recipe: " + db_.itemName(itemId);
        eventTipTimer_ = 2.0f;
        playSfxById(16); // UI_Skill
        return true;
    }
    if (db_.isSkillBookItem(itemId)) {
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        target.skillPoints += 1;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        eventTipToast_ = target.name + " gained +1 Skill Point!";
        eventTipTimer_ = 2.0f;
        playSfxById(16);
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
        int targetSlot = -1;
        if (slot == 6 && (target.classId == 0 || target.classId == 2) &&
            db_.isDualWieldWeapon(itemId) &&
            inventory_.equipped[targetPartyIdx][6] != 0 &&
            inventory_.equipped[targetPartyIdx][7] == 0 &&
            !db_.isTwoHandedWeapon(inventory_.equipped[targetPartyIdx][6]) &&
            db_.isDualWieldWeapon(inventory_.equipped[targetPartyIdx][6])) {
            targetSlot = 7;
        }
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
    if (itemId == kResurrectionScrollItemId) {
        if (target.alive && target.hp > 0) {
            eventTipToast_ = target.name + " is already alive";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        target.alive = true;
        target.state = CharState::Idle;
        target.hp = std::max(1, target.stats.maxHp / 2);
        target.mp = std::max(0, target.stats.maxMp / 2);
        if (targetPartyIdx >= 1) {
            groundLoot_.removeDeadMercenaryAnyMap(static_cast<int8_t>(targetPartyIdx));
        }
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        playSfxById(5);
        eventTipToast_ = "Revived " + target.name + "!";
        eventTipTimer_ = 2.0f;
        return true;
    }
    // Check ITEMRECOVERBASE (potions)
    ItemRecoverInfo ri = db_.itemRecoverInfo(itemId);
    if (ri.type != 0 && (ri.minVal > 0 || ri.maxVal > 0)) {
        if (!target.alive || target.hp <= 0) {
            eventTipToast_ = target.name + " is fallen";
            eventTipTimer_ = 1.6f;
            playSfxById(2);
            return false;
        }
        if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        int amount = static_cast<int>(ri.minVal);
        if (ri.maxVal > ri.minVal) {
            rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
            amount += static_cast<int>(rngSeed_ % static_cast<uint32_t>(ri.maxVal - ri.minVal + 1));
        }
        if (ri.type == 2) target.mp = std::min(target.stats.maxMp, target.mp + amount);
        else if (ri.type == 3) {
            target.hp = std::min(target.stats.maxHp, target.hp + amount);
            target.mp = std::min(target.stats.maxMp, target.mp + amount);
        } else {
            target.hp = std::min(target.stats.maxHp, target.hp + amount);
        }
        playSfxById(5); // UI_Health
        spawnFloatNum({target.pos.x, target.pos.y - 18.0f}, amount, false, true, 0.85f, false);
        return true;
    }
    // Check ITEMBUFFBASE (buff consumables)
    if (const GameTable* tBuffItem = db_.table(TableId::ITEMBUFFBASE);
        tBuffItem && tBuffItem->rowSize >= 3) {
        for (uint32_t i = 0; i < tBuffItem->rowCount; ++i) {
            const uint8_t* br = &tBuffItem->data[static_cast<size_t>(i) * tBuffItem->rowSize];
            const uint16_t bidItem = static_cast<uint16_t>(br[0]) | (static_cast<uint16_t>(br[1]) << 8);
            if (bidItem == itemId) {
                if (!target.alive || target.hp <= 0) {
                    eventTipToast_ = target.name + " is fallen";
                    eventTipTimer_ = 1.6f;
                    playSfxById(2);
                    return false;
                }
                if (!inventory_.removeBagIndex(bagIdx, 1)) return false;
                applyBuffToEntity(target, br[2], 1);
                recomputePartyStats();
                quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
                playSfxById(6); // UI_Item
                return true;
            }
        }
    }
    // Materials, quest items, enchant scrolls, junk cannot be consumed as fake potions!
    eventTipToast_ = "Cannot use this item";
    eventTipTimer_ = 1.6f;
    playSfxById(2);
    return false;
}

bool GameApp::learnOrUpgradeSkill(int charIdx, uint16_t actId) {
    if (charIdx < 0 || charIdx >= 3 || !partyPresent_[charIdx]) return false;
    Entity& ch = party_[charIdx];
    if (ch.skillPoints <= 0) return false;
    int curLv = ch.skillLevel(actId);
    ActSkillData sk = db_.actSkillMeta(actId, std::max(1, curLv));
    if (curLv >= sk.maxLevel) {
        eventTipToast_ = "Skill already MAX";
        eventTipTimer_ = 1.8f;
        return false;
    }
    int reqLv = db_.neededLevelForSkill(actId, curLv + 1);
    if (ch.level < reqLv) {
        eventTipToast_ = "Requires Lv." + std::to_string(reqLv);
        eventTipTimer_ = 1.8f;
        return false;
    }
    ch.skillLevels[actId] = static_cast<uint8_t>(curLv + 1);
    ch.skillPoints -= 1;
    recomputePartyStats();
    eventTipToast_ = sk.name + " Lv." + std::to_string(curLv + 1);
    eventTipTimer_ = 2.0f;
    return true;
}

bool GameApp::assignSkillToShortcut(uint16_t actId, int slot0to5) {
    int idx = shortcutPage_ + std::clamp(slot0to5, 0, 5);
    inventory_.bindShortcut(idx, 1, actId);
    return true;
}

void GameApp::selectDialogChoice(int choiceIdx) {
    auto cb = makeEventCallbacks();
    events_.selectChoice(choiceIdx, db_, cb);
    if (!events_.active) {
        mode_ = AppMode::Gameplay;
        portalCooldownSec_ = 0.8f;
        populateMapEntities(map_.mapId());
    }
}

void GameApp::executeBossSkill(Entity& boss, Entity& primaryTarget, uint16_t actId, float dmgMult,
                               bool isAoe, float aoeRadiusPx, bool stun) {
    (void)actId;
    const float rSq = aoeRadiusPx * aoeRadiusPx;
    for (int pi = 0; pi < 3; ++pi) {
        if (!partyPresent_[pi] || !party_[pi].alive) continue;
        Entity& tgt = party_[pi];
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
                boss.hp = std::max(0, boss.hp - res.counterDamage);
                spawnFloatNum({boss.pos.x, boss.pos.y - 16.0f}, res.counterDamage, false, false, 0.75f, false);
            }
            continue;
        }
        applyCombatSideEffects(boss, tgt, res, false);
        if (res.reflectDamage > 0 && boss.alive) {
            boss.hp = std::max(0, boss.hp - res.reflectDamage);
            spawnFloatNum({boss.pos.x, boss.pos.y - 16.0f}, res.reflectDamage, false, false, 0.75f, false);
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
    if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
        mode_ = AppMode::Cutscene;
        return true;
    }
    return false;
}

void GameApp::tick(float dt, const InputSnapshot& input) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    animTime_ += dt;
    fadeAlpha_ += (fadeTarget_ - fadeAlpha_) * std::clamp(dt * 4.0f, 0.0f, 1.0f);
    if (portalCooldownSec_ > 0.0f) portalCooldownSec_ = std::max(0.0f, portalCooldownSec_ - dt);
    inventory_.tickCooldowns(dt);

    const bool attackJust = input.attack && !prevAttack_;
    const bool backJust = input.back && !prevBack_;
    const bool menuJust = input.menu && !prevMenu_;
    const bool pageJust = input.pageToggle && !prevPageToggle_;
    const bool prevTabJust = input.prevTab && !prevTab_;
    const bool autoBattleJust = input.autoBattleToggle && !prevAutoBattleToggle_;
    const bool cycleJust = input.cycleParty && !prevCycleParty_;
    prevAttack_ = input.attack;
    prevBack_ = input.back;
    prevMenu_ = input.menu;
    prevPageToggle_ = input.pageToggle;
    prevTab_ = input.prevTab;
    prevAutoBattleToggle_ = input.autoBattleToggle;
    prevCycleParty_ = input.cycleParty;

    if (mode_ == AppMode::Title) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        if (titleSavePickerOpen_) {
            if (backJust) { titleSavePickerOpen_ = false; return; }
            if (pauseNavCooldown_ <= 0.0f) {
                if (input.moveY < -0.5f) { titleSaveSlot_ = (titleSaveSlot_ + 3) % 4; pauseNavCooldown_ = 0.16f; }
                else if (input.moveY > 0.5f) { titleSaveSlot_ = (titleSaveSlot_ + 1) % 4; pauseNavCooldown_ = 0.16f; }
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
        if ((input.moveX < -0.5f && portalCooldownSec_ <= 0.0f) || prevTabJust) {
            selectClass(selectedClassId_ - 1);
            portalCooldownSec_ = 0.2f;
        } else if ((input.moveX > 0.5f && portalCooldownSec_ <= 0.0f) || pageJust) {
            selectClass(selectedClassId_ + 1);
            portalCooldownSec_ = 0.2f;
        }
        if (attackJust || input.touchJustPressed) {
            startNewGame(selectedClassId_);
        }
        return;
    }
    if (mode_ == AppMode::PauseMenu) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        if (menuJust) {
            pauseDetailOpen_ = false;
            mode_ = AppMode::Gameplay;
            return;
        }
        if (backJust) {
            if (pauseMercPickerOpen_) pauseMercPickerOpen_ = false;
            else if (pauseDetailOpen_) pauseDetailOpen_ = false;
            else mode_ = AppMode::Gameplay;
            return;
        }
        if (cycleJust) {
            for (int step = 1; step <= 3; ++step) {
                int next = (menuCharIdx_ + step) % 3;
                if (partyPresent_[next]) { menuCharIdx_ = next; break; }
            }
        }
        if (pageJust) {
            pauseTab_ = (pauseTab_ + 1) % 6;
            pauseSkillPane_ = 0;
            pauseCursor_ = 0;
            pauseDetailOpen_ = false;
            pauseQuestScroll_ = 0;
        }
        if (prevTabJust) {
            pauseTab_ = (pauseTab_ + 5) % 6;
            pauseSkillPane_ = 0;
            pauseCursor_ = 0;
            pauseDetailOpen_ = false;
            pauseQuestScroll_ = 0;
        }
        const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
        if (pauseNavCooldown_ <= 0.0f) {
            if (pauseTab_ == 1) {
                // 2D Equip (2x4) <-> Bag (4x3) navigation
                if (!pauseDetailOpen_) {
                    if (input.moveX < -0.5f) {
                        if (pauseCursor_ % 2 == 1) pauseCursor_ -= 1;
                        else { pauseTab_ = 0; pauseCursor_ = 0; }
                        pauseNavCooldown_ = 0.16f;
                    } else if (input.moveX > 0.5f) {
                        if (pauseCursor_ % 2 == 0) pauseCursor_ += 1;
                        else if (!inventory_.bag.empty()) { pauseDetailOpen_ = true; pauseCursor_ = 0; }
                        else { pauseTab_ = 2; pauseCursor_ = 0; }
                        pauseNavCooldown_ = 0.16f;
                    } else if (input.moveY < -0.5f) {
                        if (pauseCursor_ >= 2) pauseCursor_ -= 2;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY > 0.5f) {
                        if (pauseCursor_ + 2 < 8) pauseCursor_ += 2;
                        pauseNavCooldown_ = 0.15f;
                    }
                } else {
                    const int bagN = static_cast<int>(inventory_.bag.size());
                    if (input.moveX < -0.5f) {
                        if (pauseCursor_ % 4 == 0) { pauseDetailOpen_ = false; pauseCursor_ = 0; }
                        else pauseCursor_ -= 1;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveX > 0.5f) {
                        if (pauseCursor_ + 1 < bagN) pauseCursor_ += 1;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY < -0.5f) {
                        if (pauseCursor_ >= 4) pauseCursor_ -= 4;
                        pauseNavCooldown_ = 0.15f;
                    } else if (input.moveY > 0.5f) {
                        if (pauseCursor_ + 4 < bagN) pauseCursor_ += 4;
                        pauseNavCooldown_ = 0.15f;
                    }
                }
            } else if (pauseTab_ == 2) {
                // 2-pane Active (left 2x4) <-> Passive (right 2x4) skill grid (1:1 SKILLUI_Draw @0xb0208)
                const int nActive = std::min(8, static_cast<int>(db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()));
                const int nPassive = std::min(8, static_cast<int>(db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()));
                const int nCur = (pauseSkillPane_ == 0) ? nActive : nPassive;
                if (input.moveX < -0.5f) {
                    if (pauseCursor_ % 2 == 1) {
                        pauseCursor_ -= 1;
                    } else if (pauseSkillPane_ == 1) {
                        pauseSkillPane_ = 0;
                        pauseCursor_ = std::min(pauseCursor_ + 1, std::max(0, nActive - 1));
                    } else {
                        pauseTab_ = 1;
                        pauseCursor_ = 0;
                        pauseDetailOpen_ = false;
                    }
                    pauseNavCooldown_ = 0.16f;
                } else if (input.moveX > 0.5f) {
                    if (pauseCursor_ % 2 == 0 && pauseCursor_ + 1 < nCur) {
                        pauseCursor_ += 1;
                    } else if (pauseSkillPane_ == 0 && nPassive > 0) {
                        pauseSkillPane_ = 1;
                        pauseCursor_ = std::min(pauseCursor_ - (pauseCursor_ % 2), nPassive - 1);
                    } else {
                        pauseTab_ = 3;
                        pauseCursor_ = 0;
                        pauseDetailOpen_ = false;
                    }
                    pauseNavCooldown_ = 0.16f;
                } else if (input.moveY < -0.5f) {
                    if (pauseCursor_ >= 2) pauseCursor_ -= 2;
                    pauseNavCooldown_ = 0.15f;
                } else if (input.moveY > 0.5f) {
                    if (pauseCursor_ + 2 < nCur) pauseCursor_ += 2;
                    pauseNavCooldown_ = 0.15f;
                }
            } else if (pauseTab_ == 4 && pauseDetailOpen_) {
                if (input.moveY < -0.5f) {
                    pauseQuestScroll_ = std::max(0, pauseQuestScroll_ - 1);
                    pauseNavCooldown_ = 0.12f;
                } else if (input.moveY > 0.5f) {
                    pauseQuestScroll_ = std::min(12, pauseQuestScroll_ + 1);
                    pauseNavCooldown_ = 0.12f;
                }
            } else if (pauseTab_ == 4 && !pauseDetailOpen_ && (input.moveX < -0.5f || input.moveX > 0.5f)) {
                pauseQuestShowCompleted_ = !pauseQuestShowCompleted_;
                pauseCursor_ = 0;
                pauseNavCooldown_ = 0.18f;
            } else if (pauseTab_ == 3 && pauseMercPickerOpen_) {
                if (input.moveX < -0.5f || input.moveX > 0.5f) {
                    pauseSubCursor_ = (pauseSubCursor_ + 1) % 2;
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
                int m = (static_cast<int>(party_[pauseCursor_].aiMode) + (input.moveX > 0.5f ? 1 : 3)) % 4;
                party_[pauseCursor_].aiMode = static_cast<PartyAiMode>(m);
                pauseNavCooldown_ = 0.18f;
            } else if (pauseTab_ == 5 && (pauseCursor_ == 0 || pauseCursor_ == 1) &&
                       (input.moveX < -0.5f || input.moveX > 0.5f)) {
                pauseSaveSlot_ = (pauseSaveSlot_ + (input.moveX > 0.5f ? 1 : 3)) % 4;
                pauseNavCooldown_ = 0.16f;
            } else {
                if (input.moveX < -0.5f) {
                    pauseTab_ = (pauseTab_ + 5) % 6;
                    pauseCursor_ = 0;
                    pauseDetailOpen_ = false;
                    pauseQuestScroll_ = 0;
                    pauseNavCooldown_ = 0.18f;
                } else if (input.moveX > 0.5f) {
                    pauseTab_ = (pauseTab_ + 1) % 6;
                    pauseCursor_ = 0;
                    pauseDetailOpen_ = false;
                    pauseQuestScroll_ = 0;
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
        else if (pauseTab_ == 1) pauseCursor_ = std::clamp(pauseCursor_, 0, pauseDetailOpen_ ? std::max(0, static_cast<int>(inventory_.bag.size()) - 1) : 7);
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
            }
        }
        else if (pauseTab_ == 4) {
            size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
            pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(qCount) - 1));
        }
        else if (pauseTab_ == 5) pauseCursor_ = std::clamp(pauseCursor_, 0, 7);

        if (attackJust) {
            if (pauseTab_ == 0) {
                Entity& m = party_[ci];
                if (m.statPoints > 0) {
                    if (pauseCursor_ == 0) m.baseStats.str += 1;
                    else if (pauseCursor_ == 1) m.baseStats.dex += 1;
                    else if (pauseCursor_ == 2) m.baseStats.vit += 1;
                    else if (pauseCursor_ == 3) m.baseStats.intel += 1;
                    else m.baseStats.men += 1;
                    m.statPoints -= 1;
                    recomputePartyStats();
                }
            } else if (pauseTab_ == 1) {
                if (!pauseDetailOpen_) {
                    if (inventory_.equipped[ci][pauseCursor_] > 0) {
                        inventory_.unequipSlot(ci, pauseCursor_);
                        recomputePartyStats();
                    } else if (!inventory_.bag.empty()) {
                        pauseDetailOpen_ = true;
                        pauseCursor_ = 0;
                    }
                } else {
                    if (useOrEquipBagIndexForChar(pauseCursor_, ci)) {
                        pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                    }
                }
            } else if (pauseTab_ == 2) {
                const auto& skills = (pauseSkillPane_ == 0)
                    ? db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId))
                    : db_.passiveSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
                if (pauseCursor_ < static_cast<int>(skills.size())) {
                    const auto& sk = skills[pauseCursor_];
                    int curLv = party_[ci].skillLevel(sk.actId);
                    if (curLv == 0) {
                        if (!learnOrUpgradeSkill(ci, sk.actId)) {
                            int reqLv = db_.neededLevelForSkill(sk.actId, 1);
                            eventTipToast_ = (party_[ci].level < reqLv)
                                ? ("Requires Lv." + std::to_string(reqLv))
                                : "Need 1 SP to learn";
                            eventTipTimer_ = 1.8f;
                        }
                    } else if (party_[ci].skillPoints > 0 && curLv < sk.maxLevel &&
                               party_[ci].level >= db_.neededLevelForSkill(sk.actId, curLv + 1)) {
                        learnOrUpgradeSkill(ci, sk.actId);
                    } else if (sk.isPassive) {
                        eventTipToast_ = "Passive skill is always active";
                        eventTipTimer_ = 1.8f;
                    } else {
                        int bindSlot = pauseSubCursor_ % 6;
                        assignSkillToShortcut(sk.actId, bindSlot);
                        pauseSubCursor_ = (pauseSubCursor_ + 1) % 6;
                        eventTipToast_ = "Assigned " + sk.name + " to Slot " + std::to_string(bindSlot + 1);
                        eventTipTimer_ = 2.0f;
                    }
                }
            } else if (pauseTab_ == 3) {
                if (pauseMercPickerOpen_) {
                    const auto& rslots = mercenaries_.reserveSlots();
                    std::vector<int> occIdx;
                    for (int ri = 0; ri < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++ri) {
                        if (rslots[static_cast<size_t>(ri)].occupied) occIdx.push_back(ri);
                    }
                    if (!occIdx.empty() && pauseMercCursor_ < static_cast<int>(occIdx.size())) {
                        const int targetSlot = (pauseSubCursor_ % 2 == 0) ? 1 : 2;
                        if (swapReserveMercenary(occIdx[static_cast<size_t>(pauseMercCursor_)], targetSlot)) {
                            eventTipToast_ = "Swapped mercenary into Slot " + std::to_string(targetSlot + 1);
                            eventTipTimer_ = 1.8f;
                            pauseMercPickerOpen_ = false;
                        }
                    }
                } else if (pauseCursor_ == 3) {
                    pauseMercPickerOpen_ = true;
                    pauseMercCursor_ = 0;
                    pauseSubCursor_ = 0;
                } else if (partyPresent_[pauseCursor_] && party_[pauseCursor_].alive && party_[pauseCursor_].hp > 0) {
                    activePartyIdx_ = pauseCursor_;
                    menuCharIdx_ = pauseCursor_;
                    recomputePartyStats();
                } else if (partyPresent_[pauseCursor_]) {
                    eventTipToast_ = party_[pauseCursor_].name + " is fallen";
                    eventTipTimer_ = 1.6f;
                    playSfxById(2);
                }
            } else if (pauseTab_ == 4) {
                size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
                if (qCount > 0) {
                    pauseDetailOpen_ = !pauseDetailOpen_;
                    pauseQuestScroll_ = 0;
                }
            } else if (pauseTab_ == 5) {
                executeSystemMenuAction(pauseCursor_);
            }
        }
        return;
    }
    if (eventTipTimer_ > 0.0f) {
        eventTipTimer_ = std::max(0.0f, eventTipTimer_ - dt);
        if (eventTipTimer_ <= 0.0f) eventTipToast_.clear();
    }
    if (mode_ == AppMode::Cutscene) {
        map_.updateWeather(dt);
        bool anyActorMoving = false;
        auto stepCutsceneWalk = [&](Entity& e) {
            if (!e.hasCutsceneMove) return;
            float dx = e.cutsceneTarget.x - e.pos.x;
            float dy = e.cutsceneTarget.y - e.pos.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            float step = e.cutsceneMoveSpeed * dt;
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
            if (party_[i].actorActionTimer > 0.0f) party_[i].actorActionTimer = std::max(0.0f, party_[i].actorActionTimer - dt);
            party_[i].animTimer += dt;
        }
        for (auto& n : npcs_) {
            stepCutsceneWalk(n);
            if (n.actorActionTimer > 0.0f) n.actorActionTimer = std::max(0.0f, n.actorActionTimer - dt);
            n.animTimer += dt;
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
        map_.updateCamera(cameraOverrideActive_ ? cameraOverridePos_ : party_[activePartyIdx_].pos, vp_, dt);
        if (events_.waitingForTimer) {
            if (cutsceneWaitTimer_ > 0.0f) cutsceneWaitTimer_ = std::max(0.0f, cutsceneWaitTimer_ - dt);
            if (cutsceneWaitTimer_ <= 0.0f && !anyActorMoving) {
                auto cb = makeEventCallbacks();
                events_.resumeAfterWait(db_, cb);
                if (!events_.active) onCutsceneEnded(0.8f);
            } else if (attackJust) {
                snapCutsceneActorsToTargets();
                auto cb = makeEventCallbacks();
                events_.resumeAfterWait(db_, cb);
                if (!events_.active) onCutsceneEnded(0.8f);
            }
            return;
        }
        if (!events_.choices.empty()) {
            const int nChoices = static_cast<int>(events_.choices.size());
            if (input.moveY < -0.5f && portalCooldownSec_ <= 0.0f) {
                events_.selectedChoiceIdx = (events_.selectedChoiceIdx + nChoices - 1) % nChoices;
                portalCooldownSec_ = 0.18f;
            } else if (input.moveY > 0.5f && portalCooldownSec_ <= 0.0f) {
                events_.selectedChoiceIdx = (events_.selectedChoiceIdx + 1) % nChoices;
                portalCooldownSec_ = 0.18f;
            }
            if (attackJust) {
                auto cb = makeEventCallbacks();
                events_.selectChoice(events_.selectedChoiceIdx, db_, cb);
                if (!events_.active) onCutsceneEnded(0.8f);
            }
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
            const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
            if (node.targetMapId >= 0 && isMapVisited(node.targetMapId) && !prologueBlockActive_ && !eventCombatActive_) {
                if (map_.loadMap(resDir_, node.targetMapId, db_, audioMuted_ ? nullptr : audio_)) {
                    if (node.targetMapId < 256) worldMapVisited_[static_cast<size_t>(node.targetMapId)] = 1;
                    portalCooldownSec_ = 1.5f;
                    groundLoot_.clearMapDrops();
                    npcs_.clear();
                    monsters_.clear();
                    clearCombatPools();
                    eventCombatActive_ = false;
                    quests_.onEnterMap(node.targetMapId, db_);
                    Vec2 destPx = map_.collision().findNearestWalkable(party_[activePartyIdx_].pos);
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
                    int ntx = static_cast<int>(std::floor(party_[activePartyIdx_].pos.x / 16.0f));
                    int nty = static_cast<int>(std::floor(party_[activePartyIdx_].pos.y / 16.0f));
                    auto cb = makeEventCallbacks();
                    EventTriggerContext loadCtx{map_.mapId(), ntx, nty, false, false, -1};
                    loadCtx.triggerReason = 5;
                    EventTriggerContext pctx{map_.mapId(), ntx, nty, false, false, -1};
                    if (events_.checkAndTriggerEvents(db_, loadCtx, cb) ||
                        events_.checkAndTriggerEvents(db_, pctx, cb)) {
                        mode_ = AppMode::Cutscene;
                    } else {
                        mode_ = AppMode::Gameplay;
                    }
                }
            } else {
                eventTipToast_ = (prologueBlockActive_ || eventCombatActive_) ? "Locked during story event" : "Area not yet visited";
                eventTipTimer_ = 1.5f;
            }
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
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                }
            } else if (shop_.tabMode() == 1) {
                if (shop_.sellBagIndex(shop_.cursor(), inventory_, db_)) {
                    shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                }
            } else {
                shop_.repairBagIndex(shop_.cursor(), inventory_, db_);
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
                quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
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
        mode_ = AppMode::PauseMenu;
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
            if (partyPresent_[next] && party_[next].alive && party_[next].hp > 0) {
                activePartyIdx_ = next;
                break;
            }
        }
    }

    Entity& hero = party_[activePartyIdx_];
    hero.prevPos = hero.pos;
    map_.updateWeather(dt);
    groundLoot_.tick(dt);
    {
        GroundDrop picked{};
        while (groundLoot_.tryPickupNearest(hero.pos, 18.0f, picked)) {
            if (inventory_.addItem(picked.itemId, picked.count)) {
                const bool qDone = quests_.onItemChanged(picked.itemId, inventory_.itemCount(picked.itemId), db_);
                std::string nm = db_.itemName(picked.itemId);
                if (nm.empty()) nm = "Item";
                groundLoot_.pushPickupMsg("Got " + nm + (picked.count > 1 ? (" x" + std::to_string(picked.count)) : ""));
                if (qDone) {
                    eventTipToast_ = "Quest objective complete!";
                    eventTipTimer_ = 3.0f;
                }
            } else {
                // Bag full: return drop to ground so nothing is lost
                groundLoot_.spawnDrop(picked.itemId, picked.count, picked.pos, true);
                groundLoot_.pushPickupMsg("Bag is full!");
                break;
            }
        }
    }
    if (hero.atkCooldown > 0.0f) hero.atkCooldown = std::max(0.0f, hero.atkCooldown - dt);
    if (hero.stateTimer > 0.0f) {
        hero.stateTimer = std::max(0.0f, hero.stateTimer - dt);
        if (hero.stateTimer <= 0.0f &&
            (hero.state == CharState::Attack || hero.state == CharState::SkillCast ||
             hero.state == CharState::SkillChannel || hero.state == CharState::Hitstun)) {
            hero.state = CharState::Idle;
            hero.activeSkillActId = 0;
        }
    }

    if (pendingStrike_.active) {
        pendingStrike_.timer -= dt;
        if (pendingStrike_.timer <= 0.0f) {
            PendingStrike ps = pendingStrike_;
            pendingStrike_.active = false;
            Entity& atk = party_[std::clamp(ps.attackerPartyIdx, 0, 2)];
            ActSkillData meta = db_.actSkillMeta(ps.actId, ps.skillLv);
            if (meta.isProjectile) {
                int16_t projEff = (meta.castEffectId3 >= 0) ? meta.castEffectId3
                                : ((atk.classId == 4 || atk.classId == 5) ? static_cast<int16_t>(40) : static_cast<int16_t>(47));
                spawnProjectile(atk.pos, ps.targetMonsterId, ps.attackerPartyIdx, ps.actId, ps.skillLv, ps.isSkill, projEff);
            } else {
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
    updateSummon(dt);

    // 1:1 CHAR_ProcessStormSwhirl @0x7ecec: multi-tick spinning AoE channel (actId=20)
    for (int pi = 0; pi < 3; ++pi) {
        if (!partyPresent_[pi]) continue;
        Entity& pe = party_[pi];
        if (pe.whirlTimer <= 0.0f) continue;
        if (!pe.alive || pe.isImmobilized()) {
            pe.whirlTimer = 0.0f;
            pe.whirlTickAccum = 0.0f;
            continue;
        }
        pe.whirlTimer = std::max(0.0f, pe.whirlTimer - dt);
        pe.whirlTickAccum += dt;
        if (pe.whirlTickAccum >= 0.28f) {
            pe.whirlTickAccum -= 0.28f;
            pe.facing = (pe.facing + 1) & 3;
            std::array<uint32_t, 8> hitIds{};
            int hitCnt = 0;
            for (const auto& m : monsters_) {
                if (!m.alive || hitCnt >= 8) continue;
                const float dx = m.pos.x - pe.pos.x;
                const float dy = m.pos.y - pe.pos.y;
                if (dx * dx + dy * dy <= 64.0f * 64.0f) hitIds[static_cast<size_t>(hitCnt++)] = m.id;
            }
            for (int hi = 0; hi < hitCnt; ++hi) {
                for (auto& m : monsters_) {
                    if (m.id == hitIds[static_cast<size_t>(hi)] && m.alive) {
                        executeActUnitsOnTarget(pe, m, 20, pe.whirlSkillLv, true, true);
                        break;
                    }
                }
            }
        }
    }

    const bool moveLocked = (hero.state == CharState::SkillCast || hero.state == CharState::Hitstun ||
                             hero.state == CharState::Dead || hero.state == CharState::EventPose ||
                             hero.isImmobilized());
    const bool manualMove = (std::abs(input.moveX) > 0.15f || std::abs(input.moveY) > 0.15f);
    if (!moveLocked && manualMove) {
        float mx = input.moveX;
        float my = input.moveY;
        const float mag = std::sqrt(mx * mx + my * my);
        if (mag > 1.0f) { mx /= mag; my /= mag; }
        const float heroSpd = hero.moveSpeed * computeMoveSpeedPct(hero, db_);
        Vec2 delta{mx * heroSpd * dt, my * heroSpd * dt};
        hero.pos = map_.collision().moveWithSlide(hero.pos, delta);
        // 1:1 libgame.so facing: 0=DOWN, 1=LEFT, 2=UP, 3=RIGHT
        if (std::abs(mx) > std::abs(my)) hero.facing = (mx < 0.0f) ? 1 : 3;
        else hero.facing = (my < 0.0f) ? 2 : 0;
        if (hero.state != CharState::Attack) hero.state = CharState::Walk;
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
    } else if (!moveLocked && !manualMove && lockedTargetMonsterId_ != 0) {
        Entity* lockTgt = nullptr;
        for (auto& m : monsters_) {
            if (m.id == lockedTargetMonsterId_ && m.alive) { lockTgt = &m; break; }
        }
        if (lockTgt) {
            float dx = lockTgt->pos.x - hero.pos.x;
            float dy = lockTgt->pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 <= 175.0f * 175.0f) {
                const bool isRanged = (hero.classId == 3 || hero.classId == 4 || hero.classId == 5);
                const float desiredRange = isRanged ? 140.0f : 40.0f;
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (d2 > desiredRange * desiredRange) {
                    float d = std::sqrt(d2);
                    hero.pos = map_.collision().moveWithSlide(hero.pos, {(dx / d) * hero.moveSpeed * dt, (dy / d) * hero.moveSpeed * dt});
                    if (hero.state != CharState::Attack) hero.state = CharState::Walk;
                } else if (hero.atkCooldown <= 0.0f) {
                    triggerAttack();
                }
            } else {
                lockedTargetMonsterId_ = 0;
            }
        } else {
            lockedTargetMonsterId_ = 0;
        }
    } else if (!moveLocked && autoBattleEnabled_) {
        // Player Auto-Battle AI: detect nearest monster within 160px
        Entity* autoTgt = nullptr;
        float bestDSq = 160.0f * 160.0f;
        for (auto& m : monsters_) {
            if (!m.alive) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < bestDSq) { bestDSq = d2; autoTgt = &m; }
        }
        if (autoTgt) {
            const bool isRanged = (hero.classId == 3 || hero.classId == 4 || hero.classId == 5);
            const float desiredRange = isRanged ? 105.0f : 34.0f;
            float dx = autoTgt->pos.x - hero.pos.x;
            float dy = autoTgt->pos.y - hero.pos.y;
            float d2 = dx * dx + dy * dy;
            if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
            else hero.facing = (dy < 0.0f) ? 2 : 0;
            if (d2 > desiredRange * desiredRange) {
                float d = std::sqrt(d2);
                hero.pos = map_.collision().moveWithSlide(hero.pos, {(dx / d) * hero.moveSpeed * dt, (dy / d) * hero.moveSpeed * dt});
                hero.state = CharState::Walk;
            } else if (hero.atkCooldown <= 0.0f) {
                bool castOk = false;
                if (hero.mp * 100 >= hero.stats.maxMp * 35) {
                    for (int s = 0; s < 3; ++s) {
                        const auto& sc = inventory_.shortcuts[shortcutPage_ + s];
                        if (sc.kind == 1 && sc.cooldownSec <= 0.0f && hero.skillLevel(sc.id) > 0) {
                            castOk = castShortcutSlot(s);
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

        // Priest ally checks if a party member needs healing (< 55% HP, or < 70% in HealFocus)
        bool assisted = false;
        const int healThresholdPct = (ally.aiMode == PartyAiMode::HealFocus) ? 70 : 55;
        if (ally.classId == 4 && ally.atkCooldown <= 0.0f) {
            for (int p = 0; p < 3; ++p) {
                if (!partyPresent_[p] || !party_[p].alive) continue;
                if (party_[p].hp * 100 < party_[p].stats.maxHp * healThresholdPct && ally.mp >= 20) {
                    int heal = std::max(50, ally.stats.magDmg * 2);
                    ally.mp -= 20;
                    ally.atkCooldown = 2.0f;
                    ally.attackAnimTimer = 0.28f;
                    ally.state = CharState::SkillCast;
                    ally.stateTimer = 0.28f;
                    party_[p].hp = std::min(party_[p].stats.maxHp, party_[p].hp + heal);
                    addHealHateToCombatMonsters(ally, heal);
                    spawnFloatNum({party_[p].pos.x, party_[p].pos.y - 18.0f}, heal, false, true, 0.85f, false);
                    spawnEffectById(party_[p].pos, 49, false);
                    assisted = true;
                    break;
                }
            }
        }
        // Assist hero against nearest alive monster (respecting aiMode & ranged positioning)
        if (!assisted && ally.aiMode != PartyAiMode::Hold) {
            Entity* target = nullptr;
            const float detectRadius = (ally.aiMode == PartyAiMode::Aggressive) ? 176.0f : 128.0f;
            float bestDSq = detectRadius * detectRadius;
            for (auto& m : monsters_) {
                if (!m.alive) continue;
                float mdx = m.pos.x - hero.pos.x;
                float mdy = m.pos.y - hero.pos.y;
                float dSq = mdx * mdx + mdy * mdy;
                if (dSq < bestDSq) { bestDSq = dSq; target = &m; }
            }
            if (target) {
                const bool isRanged = (ally.classId == 3 || ally.classId == 4 || ally.classId == 5);
                const float desiredDist = isRanged ? 92.0f : 36.0f;
                float dx = target->pos.x - ally.pos.x;
                float dy = target->pos.y - ally.pos.y;
                float dSq = dx * dx + dy * dy;
                if (dSq > desiredDist * desiredDist) {
                    float d = std::sqrt(dSq);
                    ally.pos = map_.collision().moveWithSlide(ally.pos, {(dx / d) * 80.0f * dt, (dy / d) * 80.0f * dt});
                    if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                    else ally.facing = (dy < 0.0f) ? 2 : 0;
                } else if (ally.atkCooldown <= 0.0f) {
                    ally.atkCooldown = 0.95f;
                    ally.attackAnimTimer = 0.25f;
                    ally.state = CharState::Attack;
                    ally.stateTimer = 0.25f;
                    ally.animTimer = 0.0f;
                    dealDamageToMonster(ally, *target, nullptr, 1);
                }
                assisted = true;
            }
        }
        if (!assisted) {
            float dx = hero.pos.x - ally.pos.x;
            float dy = hero.pos.y - ally.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq > 34.0f * 34.0f) {
                float d = std::sqrt(dSq);
                ally.pos = map_.collision().moveWithSlide(ally.pos, {(dx / d) * 84.0f * dt, (dy / d) * 84.0f * dt});
                if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                else ally.facing = (dy < 0.0f) ? 2 : 0;
            }
        }
    }
    if (hero.invulnTimer > 0.0f) hero.invulnTimer = std::max(0.0f, hero.invulnTimer - dt);
    if (hero.hitstunTimer > 0.0f) hero.hitstunTimer = std::max(0.0f, hero.hitstunTimer - dt);

    if (attackJust) {
        if (!interactNearestNpc()) triggerAttack();
    } else if (input.attack && hero.atkCooldown <= 0.0f) {
        triggerAttack();
    }
    if (pageJust) toggleShortcutPage();
    for (int i = 0; i < 6; ++i) {
        if (input.castSlot[i]) castShortcutSlot(i);
    }

    // Monster chase, attack, stun, knockback & leash AI
    bool anyAlive = false;
    for (auto& m : monsters_) {
        if (!m.alive) continue;
        anyAlive = true;
        m.prevPos = m.pos;
        if (m.atkCooldown > 0.0f) m.atkCooldown = std::max(0.0f, m.atkCooldown - dt);
        if (m.attackAnimTimer > 0.0f) m.attackAnimTimer = std::max(0.0f, m.attackAnimTimer - dt);
        if (m.actorActionTimer > 0.0f) m.actorActionTimer = std::max(0.0f, m.actorActionTimer - dt);
        if (m.hitstunTimer > 0.0f) m.hitstunTimer = std::max(0.0f, m.hitstunTimer - dt);
        if (m.stunTimer > 0.0f) m.stunTimer = std::max(0.0f, m.stunTimer - dt);
        tickEntityStatesAndDots(m, dt, true);
        if (!m.alive || mode_ != AppMode::Gameplay) continue;
        if (std::abs(m.knockbackVel.x) > 1.0f || std::abs(m.knockbackVel.y) > 1.0f) {
            m.pos = map_.collision().moveWithSlide(m.pos, {m.knockbackVel.x * dt, m.knockbackVel.y * dt});
            m.knockbackVel.x *= std::max(0.0f, 1.0f - dt * 10.0f);
            m.knockbackVel.y *= std::max(0.0f, 1.0f - dt * 10.0f);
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
                    float sd = std::sqrt(spawnDistSq);
                    m.pos = map_.collision().moveWithSlide(m.pos, {(sdx / sd) * (m.moveSpeedPx * 1.25f) * dt, (sdy / sd) * (m.moveSpeedPx * 1.25f) * dt});
                    if (std::abs(sdx) > std::abs(sdy)) m.facing = (sdx < 0.0f) ? 1 : 3;
                    else m.facing = (sdy < 0.0f) ? 2 : 0;
                }
            } else if (target && distSq <= 28.0f * 28.0f) {
                m.targetId = target->id;
                float dx = target->pos.x - m.pos.x;
                float dy = target->pos.y - m.pos.y;
                if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                else m.facing = (dy < 0.0f) ? 2 : 0;
                if (m.atkCooldown <= 0.0f) {
                    resetOutOfCombatTimer();
                    m.atkCooldown = m.atkDelaySec;
                    m.attackAnimTimer = 0.30f;
                    m.animTimer = 0.0f;
                    if (target->invulnTimer <= 0.0f) {
                        const int baseRoll = rollAttackBaseDamage(m, false, rngSeed_);
                        const CombatResolveResult res = resolvePhysicalAttack(m, *target, baseRoll, 2, db_, rngSeed_);
                        if (res.outcome == CombatOutcome::Miss || res.outcome == CombatOutcome::Evade || res.outcome == CombatOutcome::PerfectEvade) {
                            spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, true, res.outcome);
                            applyCombatSideEffects(m, *target, res, false);
                        } else if (res.outcome == CombatOutcome::WeaponBlock) {
                            spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, false, CombatOutcome::WeaponBlock);
                            applyCombatSideEffects(m, *target, res, false);
                            if (res.counterDamage > 0 && m.alive) {
                                m.hp = std::max(0, m.hp - res.counterDamage);
                                spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, res.counterDamage, false, false, 0.75f, false);
                            }
                        } else {
                            target->invulnTimer = 0.25f;
                            applyCombatSideEffects(m, *target, res, false);
                            if (res.reflectDamage > 0 && m.alive) {
                                m.hp = std::max(0, m.hp - res.reflectDamage);
                                spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, res.reflectDamage, false, false, 0.75f, false);
                            }
                            if (applyDamageToPartyMember(m, *target, res.damage, res.outcome)) {
                                return;
                            }
                        }
                    }
                }
            } else {
                const bool passiveMob = (m.monFlags & 0x01u) != 0u;
                const int effHalfTiles = std::clamp(m.baseSightHalfTiles + (m.level - party_[activePartyIdx_].level),
                                                    4, m.baseSightHalfTiles + 8);
                const float manhattanPx = target ? (std::abs(target->pos.x - m.pos.x) + std::abs(target->pos.y - m.pos.y)) : 1e9f;
                const float maxSightPx = static_cast<float>(effHalfTiles) * 8.0f;
                const bool canAggro = m.aggroed || (!passiveMob && manhattanPx <= maxSightPx);
                if (target && canAggro && distSq < 260.0f * 260.0f) {
                    m.aggroed = true;
                    m.targetId = target->id;
                    bool handledByBoss = false;
                    if (m.isBoss && BossAi::isNamedBoss(m.refId)) {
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
                    }
                    if (!handledByBoss) {
                        float dx = target->pos.x - m.pos.x;
                        float dy = target->pos.y - m.pos.y;
                        float dist = std::sqrt(distSq);
                        const float mSpd = m.moveSpeedPx * computeMoveSpeedPct(m, db_);
                        m.pos = map_.collision().moveWithSlide(m.pos, {(dx / dist) * mSpd * dt, (dy / dist) * mSpd * dt});
                        if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                        else m.facing = (dy < 0.0f) ? 2 : 0;
                    }
                } else {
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
            if (!m.isMoving) { m.isMoving = true; m.animTimer = 0.0f; }
            m.moveGraceTimer = 0.06f;
        } else if (m.moveGraceTimer > 0.0f) {
            m.moveGraceTimer -= dt;
            if (m.moveGraceTimer <= 0.0f && m.isMoving) {
                m.isMoving = false;
                m.animTimer = 0.0f;
            }
        } else if (m.isMoving) {
            m.isMoving = false;
            m.animTimer = 0.0f;
        }
        m.animTimer += dt;
    }

    // Update per-entity animation timers for party members & NPCs (anti-flicker stop/wall)
    const bool heroHasInput = (std::abs(input.moveX) > 0.15f || std::abs(input.moveY) > 0.15f);
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        Entity& pe = party_[i];
        if (pe.attackAnimTimer > 0.0f) pe.attackAnimTimer = std::max(0.0f, pe.attackAnimTimer - dt);
        if (pe.actorActionTimer > 0.0f) pe.actorActionTimer = std::max(0.0f, pe.actorActionTimer - dt);
        float pdx = pe.pos.x - pe.prevPos.x;
        float pdy = pe.pos.y - pe.prevPos.y;
        bool pmoved = (pdx * pdx + pdy * pdy) > (0.08f * 0.08f);
        const bool inAction = (pe.state == CharState::Attack || pe.state == CharState::SkillCast ||
                               pe.state == CharState::SkillChannel || pe.attackAnimTimer > 0.0f);
        if (i == activePartyIdx_) {
            if (!heroHasInput) {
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
            if (pmoved != pe.isMoving) { pe.isMoving = pmoved; if (!inAction) pe.animTimer = 0.0f; }
        }
        pe.animTimer += dt;
    }
    for (auto& n : npcs_) {
        if (n.actorActionTimer > 0.0f) n.actorActionTimer = std::max(0.0f, n.actorActionTimer - dt);
        n.animTimer += dt;
    }

    int heroTx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
    int heroTy = static_cast<int>(std::floor(hero.pos.y / 16.0f));
    bool allEventDead = eventCombatActive_ && !anyAlive;
    auto cb = makeEventCallbacks();
    EventTriggerContext ctx{map_.mapId(), heroTx, heroTy, false, allEventDead, -1};
    if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
        if (allEventDead) eventCombatActive_ = false;
        mode_ = AppMode::Cutscene;
        return;
    }
    if (allEventDead) eventCombatActive_ = false;

    if (portalCooldownSec_ <= 0.0f) {
        MapPortal portal{};
        if (map_.checkPortal(hero.pos, hero.facing, portal) && portal.destMapId != map_.mapId()) {
            // 1:1 with GAMEPLAY_CheckMapLinkTile @0x6358c: guard/barrier NPC standing on portal tile blocks warp
            bool npcBlocksPortal = false;
            const float portalCx = static_cast<float>(portal.x) * 16.0f + 8.0f;
            const float portalCy = static_cast<float>(portal.y) * 16.0f + 8.0f;
            for (const auto& n : npcs_) {
                int ntx = static_cast<int>(std::floor(n.pos.x / 16.0f));
                int nty = static_cast<int>(std::floor(n.pos.y / 16.0f));
                if (ntx == static_cast<int>(portal.x) && nty == static_cast<int>(portal.y)) {
                    npcBlocksPortal = true;
                    break;
                }
                NpcDataInfo ni = db_.npcInfo(n.refId);
                if (ni.displayType == 0) {
                    float dx = n.pos.x - portalCx;
                    float dy = n.pos.y - portalCy;
                    if (dx * dx + dy * dy <= 16.0f * 16.0f) {
                        npcBlocksPortal = true;
                        break;
                    }
                }
            }
            if (!npcBlocksPortal) {
                // Check story-gate blocker events at hero tile AND portal source tile before warp
                EventTriggerContext gateCtx{map_.mapId(), heroTx, heroTy, false, allEventDead, -1};
                if (events_.checkAndTriggerEvents(db_, gateCtx, cb)) {
                    hero.pos = hero.prevPos;
                    mode_ = AppMode::Cutscene;
                    return;
                }
                if (static_cast<int>(portal.x) != heroTx || static_cast<int>(portal.y) != heroTy) {
                    EventTriggerContext portalCtx{map_.mapId(), static_cast<int>(portal.x), static_cast<int>(portal.y), false, allEventDead, -1};
                    if (events_.checkAndTriggerEvents(db_, portalCtx, cb)) {
                        hero.pos = hero.prevPos;
                        mode_ = AppMode::Cutscene;
                        return;
                    }
                }
                if (map_.loadMap(resDir_, portal.destMapId, db_, audioMuted_ ? nullptr : audio_)) {
                    if (portal.destMapId >= 0 && portal.destMapId < 256) {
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
                    }
                }
            }
        }
    }

    for (auto& ef : effectPool_) {
        if (!ef.active) continue;
        ef.age += dt;
        if (ef.age >= ef.duration) ef.active = false;
    }
    for (auto& pf : floatPool_) {
        if (!pf.active) continue;
        pf.fn.pos.y -= 24.0f * dt;
        pf.fn.ttl -= dt;
        if (pf.fn.ttl <= 0.0f) pf.active = false;
    }

    if (!cameraOverrideActive_) {
        map_.updateCamera(hero.pos, vp_, dt);
    }
}

void GameApp::onRenderContextLost(IRender2D* r) {
    map_.clearGpuCache(r);
    if (r) {
        if (titleTex_) r->destroyTexture(titleTex_);
        for (auto& kv : spriteTexCache_) {
            if (kv.second.tex) r->destroyTexture(kv.second.tex);
        }
        for (auto& kv : sheetTexCache_) {
            if (kv.second) r->destroyTexture(kv.second);
        }
    }
    titleTex_ = 0;
    titleW_ = titleH_ = 0;
    titleUploaded_ = false;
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
                                        cw, ch, fx, fy, costume, entityFlipH, isGlobalChunkIdx);
    }

    CachedSprite cs{};
    if (ok && img.valid()) {
        cs.tex = r.createTexture(img.width, img.height, img.rgba.data(), false);
        cs.w = img.width;
        cs.h = img.height;
        cs.ax = img.anchorX;
        cs.ay = img.anchorY;
        cs.additive = img.isAdditive;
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
        NpcDataInfo ni = db_.npcInfo(283);
        NpcAbilityData ab = db_.npcAbilityData(283);
        animTypeId = ni.animTypeId;
        cls = ab.classId;
        if (!wId) wId = ab.weaponId;
        if (!oId) oId = ab.offhandId;
        dispType = 4;
        dispInfo = ni.displayInfo;
    } else if (partyIdx > 0) {
        NpcDataInfo ni = db_.npcInfo(p.refId);
        NpcAbilityData ab = db_.npcAbilityData(p.refId);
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
        NpcDataInfo ni = db_.npcInfo(283);
        NpcAbilityData ab = db_.npcAbilityData(283);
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
    NpcDataInfo ni = db_.npcInfo(p.refId);
    NpcAbilityData ab = db_.npcAbilityData(p.refId);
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

void GameApp::render(IRender2D& r) const {
    if (!titleUploaded_) {
        titleUploaded_ = true;
        const RgbaImage& bg = sprites_.titleBg().valid() ? sprites_.titleBg() : sprites_.ui3Sheet();
        if (bg.valid()) {
            titleTex_ = r.createTexture(bg.width, bg.height, bg.rgba.data(), true);
            titleW_ = bg.width;
            titleH_ = bg.height;
        }
    }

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
        // 1:1 TITLE_Draw @0xbb154 & MAINMENU_DrawMenuButton @0xba488 using MainMenu.png [8] & Title.png [7]
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float sc = vh / 320.0f;
        const float bgSrcW = std::min(480.0f, vw / sc);
        const float bgSrcX = 2.0f + (480.0f - bgSrcW) * 0.5f;
        const float oy = 0.0f;
        const int txtSc = std::max(1, static_cast<int>(std::round(sc * 0.85f)));
        const TextureHandle tMain = getSheetTex(r, sprites_.mainMenuSheet());
        const TextureHandle tTitle = getSheetTex(r, sprites_.titleSheet());
        const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());

        if (tMain) {
            r.drawTexture(tMain, {bgSrcX, 2.0f, bgSrcW, 320.0f}, {0.0f, 0.0f, vw, vh}, false, {255, 255, 255, 255});
        } else if (titleTex_ && titleW_ > 0 && titleH_ > 0) {
            r.drawTexture(titleTex_, {0.0f, 0.0f, static_cast<float>(titleW_), static_cast<float>(titleH_)},
                          {0.0f, 0.0f, vw, vh}, false, {255, 255, 255, 255});
        } else {
            r.drawRect({0, 0, vw, vh}, {20, 17, 15, 255});
        }

        if (tTitle) {
            // Orbiting light glow (DrawTitleEffectLighten @0xbb0f4, additive blend)
            const float gx = vw * 0.5f + std::cos(animTime_ * 1.4f) * 24.0f * sc;
            const float gy = oy + (96.0f + std::sin(animTime_ * 1.4f) * 16.0f) * sc;
            r.drawTexture(tTitle, {308.0f, 2.0f, 201.0f, 187.0f},
                          {gx - 70.0f * sc, gy - 60.0f * sc, 140.0f * sc, 120.0f * sc},
                          false, {255, 240, 200, 110}, true);
            // Official Inotia 3 logo: Title.png [7][0] (1, 2, 304, 305) — 1:1 square aspect ratio
            const float lw = std::round(192.0f * sc);
            const float lh = std::round(192.0f * sc);
            r.drawTexture(tTitle, {1.0f, 2.0f, 304.0f, 305.0f},
                          {std::floor((vw - lw) * 0.5f), oy + 2.0f * sc, lw, lh},
                          false, {255, 255, 255, 255});
        } else {
            r.drawText(vw * 0.5f - 48.0f, oy + 40.0f * sc, txtSc, "INOTIA 3", {229, 169, 60, 255});
        }

        // Main Menu Buttons: New Game & Continue (exact 233x51 aspect, zero dead mobile buttons)
        const bool hasSave = anySaveExists();
        const float btnW = std::round(210.0f * sc);
        const float btnH = std::round(46.0f * sc);
        const float btnX = std::floor((vw - btnW) * 0.5f);
        for (int b = 0; b < 2; ++b) {
            const float btnY = std::floor(oy + (200.0f + static_cast<float>(b) * 52.0f) * sc);
            const bool focused = (titleCursor_ == b) && !titleSavePickerOpen_;
            const bool enabled = (b == 0) || hasSave;
            const Color tint = !enabled ? Color{135, 130, 125, 185} : Color{255, 255, 255, 255};
            if (tMain) {
                const Rect frameSrc = focused ? Rect{2.0f, 379.0f, 233.0f, 51.0f} : Rect{2.0f, 325.0f, 233.0f, 51.0f};
                r.drawTexture(tMain, frameSrc, {btnX, btnY, btnW, btnH}, false, tint);
                const Rect lblSrc = (b == 0)
                    ? (focused ? Rect{274.0f, 453.0f, 72.0f, 17.0f} : Rect{274.0f, 433.0f, 72.0f, 17.0f})
                    : (focused ? Rect{349.0f, 453.0f, 67.0f, 17.0f} : Rect{349.0f, 433.0f, 67.0f, 17.0f});
                const float lw = std::round(lblSrc.w * sc);
                const float lh = std::round(lblSrc.h * sc);
                r.drawTexture(tMain, lblSrc,
                              {std::floor(btnX + (btnW - lw) * 0.5f), std::floor(btnY + (btnH - lh) * 0.5f), lw, lh},
                              false, tint);
            } else {
                r.drawRect({btnX, btnY, btnW, btnH}, focused ? Color{229, 169, 60, 220} : Color{40, 34, 28, 220});
                r.drawBorder({btnX, btnY, btnW, btnH}, 1.5f, {229, 169, 60, 255});
                r.drawText(btnX + 54.0f * sc, btnY + 14.0f * sc, txtSc, b == 0 ? "NEW GAME" : "CONTINUE", tint);
            }
        }

        if (titleSavePickerOpen_) {
            r.drawRect({0.0f, 0.0f, vw, vh}, {8, 6, 5, 165});
            const float pw = std::round(316.0f * sc);
            const float ph = std::round(182.0f * sc);
            const float px = std::floor((vw - pw) * 0.5f);
            const float py = std::floor((vh - ph) * 0.5f);
            if (tUi1) {
                r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, {px, py, pw, ph}, false, {255, 255, 255, 255});
            } else {
                r.drawRect({px, py, pw, ph}, {33, 28, 24, 245});
                r.drawBorder({px, py, pw, ph}, 2.0f, {229, 169, 60, 255});
            }
            r.drawText(px + 20.0f * sc, py + 12.0f * sc, txtSc, "CONTINUE SAVE", {75, 57, 45, 255});
            for (int s = 0; s < 4; ++s) {
                const float sy = py + (34.0f + static_cast<float>(s) * 30.0f) * sc;
                const bool sel = (s == titleSaveSlot_);
                const SaveSlotSummary& sum = saveSlotSummaries_[static_cast<size_t>(s)];
                const bool ex = sum.exists || slotExists(s);
                if (sel) r.drawRect({px + 14.0f * sc, sy - 3.0f, pw - 28.0f * sc, 25.0f * sc}, {229, 169, 60, 118});
                if (sum.exists) {
                    const std::string heroNm = sum.heroName.empty() ? db_.className(sum.heroClassId) : sum.heroName;
                    const std::string mapNm = db_.mapName(static_cast<uint16_t>(sum.mapId));
                    const std::string line1 = "S" + std::to_string(s + 1) + " " + heroNm.substr(0, 10) +
                                              " Lv." + std::to_string(sum.heroLevel) + " " +
                                              db_.className(sum.heroClassId).substr(0, 8);
                    const std::string line2 = "   " + mapNm.substr(0, 20) + "  " + std::to_string(sum.gold) + "G";
                    r.drawText(px + 22.0f * sc, sy, txtSc, line1, sel ? Color{140, 28, 28, 255} : Color{75, 57, 45, 255});
                    r.drawText(px + 22.0f * sc, sy + 11.0f * sc, txtSc, line2, Color{102, 82, 64, 255});
                } else {
                    r.drawText(px + 22.0f * sc, sy + 4.0f * sc, txtSc,
                               "Slot " + std::to_string(s + 1) + (ex ? "  [SAVED]" : "  - Empty"),
                               ex ? (sel ? Color{140, 28, 28, 255} : Color{75, 57, 45, 255}) : Color{92, 74, 58, 255});
                }
            }
            r.drawText(px + 20.0f * sc, py + ph - 18.0f * sc, txtSc, "A: LOAD   B: BACK", {75, 57, 45, 255});
        }
        return;
    }

    if (mode_ == AppMode::ClassSelect) {
        // 1:1 with STATEMAINMENU_ProcessSelectClass @0xbca7c & SELECTCLASS_DrawGRP @0xbc438
        const float vw = static_cast<float>(vp_.logicalW);
        const float vh = static_cast<float>(vp_.logicalH);
        const float uiSc = vh / 320.0f;
        const float logW = vw / uiSc; // ~426.67 on 4:3, 480 on 3:2, ~568.89 on 16:9
        const float cxMid = logW * 0.5f;
        const int txtSc = std::max(1, static_cast<int>(std::floor(uiSc * 0.85f)));
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {x * uiSc, y * uiSc, w * uiSc, h * uiSc};
        };
        WorldView cwv{};
        if (classSelectMap_.mapId() == 134) {
            classSelectMap_.snapCamera({160.0f, 160.0f}, vp_);
            classSelectMap_.renderGroundLayers(r, sprites_, vp_);
            cwv = classSelectMap_.computeWorldView(vp_);
        } else if (titleTex_ && titleW_ > 0 && titleH_ > 0) {
            r.drawTexture(titleTex_, {0.0f, 0.0f, static_cast<float>(titleW_), static_cast<float>(titleH_)},
                          {0.0f, 0.0f, vw, vh}, false, {255, 255, 255, 255});
            cwv.scale = uiSc;
        }

        const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
        const TextureHandle tUi2 = getSheetTex(r, sprites_.ui2Sheet());
        const TextureHandle tMm = getSheetTex(r, sprites_.mainMenuSheet());
        const TextureHandle tSkill = getSheetTex(r, sprites_.skillIcons());
        const TextureHandle shadowTex = getSheetTex(r, sprites_.shadowSprite());

        auto drawRoundRect = [&](float x, float y, float w, float h) {
            // 1:1 TouchUIView_DrawRoundRect @0xc82e8
            r.drawRect(R(x + 12.0f, y + 12.0f, w - 24.0f, h - 24.0f), {20, 16, 13, 220});
            if (!tUi1) {
                r.drawBorder(R(x, y, w, h), 1.5f, {160, 140, 108, 255});
                return;
            }
            r.drawTexture(tUi1, {464.0f, 106.0f, 15.0f, 15.0f}, R(x, y, 15.0f, 15.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {482.0f, 106.0f, 15.0f, 15.0f}, R(x + w - 15.0f, y, 15.0f, 15.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {464.0f, 124.0f, 15.0f, 15.0f}, R(x, y + h - 15.0f, 15.0f, 15.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {482.0f, 124.0f, 15.0f, 15.0f}, R(x + w - 15.0f, y + h - 15.0f, 15.0f, 15.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {441.0f, 153.0f, 15.0f, 280.0f}, R(x, y + 15.0f, 15.0f, h - 30.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {441.0f, 153.0f, 15.0f, 280.0f}, R(x + w - 15.0f, y + 15.0f, 15.0f, h - 30.0f), true, {255, 255, 255, 255});
            r.drawTexture(tUi1, {250.0f, 396.0f, 180.0f, 15.0f}, R(x + 15.0f, y, w - 30.0f, 15.0f), false, {255, 255, 255, 255});
            r.drawTexture(tUi1, {250.0f, 396.0f, 180.0f, 15.0f}, R(x + 15.0f, y + h - 15.0f, w - 30.0f, 15.0f), false, {255, 255, 255, 255});
        };

        // Back row shadow band (SELECTCLASS_DrawGRP @0xbc50a)
        r.drawRect(R(0.0f, 92.0f, logW, 44.0f), {0, 0, 0, 72});
        const uint32_t selStep = static_cast<uint32_t>(animTime_ * 8.0f);
        for (int i = 0; i < 6; ++i) {
            if (i == selectedClassId_) continue;
            ClassStarterInfo sci = db_.classStarterInfo(i);
            CostumeSelection scost;
            scost.slotVariant = sci.defaultCostume;
            for (uint8_t g = 0; g < 20; ++g) {
                scost.slotPalette[g] = db_.costumePaletteId(g, scost.slotVariant[g], i, false, 0);
            }
            const float px = (cxMid - 62.5f + static_cast<float>(i) * 25.0f) * uiSc;
            const float py = 116.0f * uiSc;
            CachedSprite scs = getAnimSprite(r, 0, 0, i, sci.showcaseWeaponId, sci.showcaseOffhandId, 4, 0, 0, 0, -1, &scost);
            if (scs.tex && scs.w > 0 && scs.h > 0) {
                float sc = 0.9f * cwv.scale;
                r.drawTexture(scs.tex, {0.0f, 0.0f, static_cast<float>(scs.w), static_cast<float>(scs.h)},
                              {std::round(px - scs.ax * sc), std::round(py - scs.ay * sc),
                               std::round(scs.w * sc), std::round(scs.h * sc)}, false, {205, 200, 192, 225});
            }
        }
        // Selected class stepped forward with shadow & additive golden highlight
        ClassStarterInfo ci = db_.classStarterInfo(selectedClassId_);
        {
            CostumeSelection scost;
            scost.slotVariant = ci.defaultCostume;
            for (uint8_t g = 0; g < 20; ++g) {
                scost.slotPalette[g] = db_.costumePaletteId(g, scost.slotVariant[g], selectedClassId_, false, 0);
            }
            const float px = cxMid * uiSc;
            const float py = 166.0f * uiSc;
            if (tUi1) {
                r.drawTexture(tUi1, {245.0f, 2.0f, 66.0f, 66.0f},
                              R(cxMid - 33.0f, 118.0f, 66.0f, 66.0f), false, {255, 240, 180, 190}, true);
            }
            if (shadowTex) {
                r.drawTexture(shadowTex, {0.0f, 0.0f, 16.0f, 12.0f},
                              R(cxMid - 10.0f, 158.0f, 20.0f, 14.0f), false, {255, 255, 255, 130});
            }
            CachedSprite scs = getAnimSprite(r, 0, 1, selectedClassId_,
                                             ci.showcaseWeaponId, ci.showcaseOffhandId, 4, 0, 0, selStep, -1, &scost);
            if (scs.tex && scs.w > 0 && scs.h > 0) {
                float sc = 1.15f * cwv.scale;
                r.drawTexture(scs.tex, {0.0f, 0.0f, static_cast<float>(scs.w), static_cast<float>(scs.h)},
                              {std::round(px - scs.ax * sc), std::round(py - scs.ay * sc),
                               std::round(scs.w * sc), std::round(scs.h * sc)}, false, {255, 255, 255, 255});
            }
        }

        // DrawSelectClassTitle @0xbc910
        r.drawRect(R(cxMid - 90.0f, 7.0f, 180.0f, 30.0f), {0, 0, 0, 150});
        if (tUi2) r.drawTexture(tUi2, {3.0f, 431.0f, 170.0f, 16.0f}, R(cxMid - 85.0f, 2.0f, 170.0f, 16.0f), false, {255, 255, 255, 255});
        r.drawText((cxMid - static_cast<float>(ci.name.size()) * 3.0f * (static_cast<float>(txtSc) / uiSc)) * uiSc, 14.0f * uiSc, txtSc, ci.name, {255, 255, 255, 255});

        // DrawSelectClassBackIcon @0xbca28
        if (tUi2) r.drawTexture(tUi2, {370.0f, 153.0f, 42.0f, 40.0f}, R(logW - 46.0f, 4.0f, 42.0f, 40.0f), false, {255, 255, 255, 255});

        // Left: DrawSelectClassExplain @0xbc99c (clamped inside viewport)
        const float leftW = std::min(156.0f, logW * 0.34f);
        drawRoundRect(4.0f, 53.0f, leftW, 124.0f);
        r.drawText(14.0f * uiSc, 63.0f * uiSc, txtSc, ci.weaponTypeLabel, {229, 169, 60, 255});
        if (tSkill) {
            int aidx = db_.skillAtlasIndexForAct(ci.starterActId);
            if (aidx >= 0) {
                drawSkillIconScaled(r, aidx, R(14.0f, 78.0f, 16.0f, 16.0f));
            }
        }
        r.drawText(34.0f * uiSc, 82.0f * uiSc, txtSc, db_.actName(ci.starterActId).substr(0, 14), {140, 220, 245, 255});
        r.setClip(R(12.0f, 98.0f, leftW - 18.0f, 70.0f));
        auto dlines = wrapDialogLines(ci.desc, 22, 6);
        for (size_t li = 0; li < dlines.size(); ++li) {
            r.drawText(14.0f * uiSc, (100.0f + static_cast<float>(li) * 11.0f) * uiSc, txtSc, dlines[li], {230, 220, 200, 255});
        }
        r.clearClip();

        // Right: DrawSelectClassStatus @0xbc9ac (6 raw stats, clamped inside viewport)
        const float rightW = 98.0f;
        const float rightX = logW - rightW - 4.0f;
        drawRoundRect(rightX, 53.0f, rightW, 124.0f);
        static const char* kStatLbl[6] = {"STR", "DEX", "VIT", "INT", "MEN", "LUK"};
        const int sVals[6] = {ci.str, ci.dex, ci.vit, ci.intel, ci.men, ci.luk};
        for (int s = 0; s < 6; ++s) {
            const float sy = 64.0f + static_cast<float>(s) * 17.0f;
            r.drawText((rightX + 11.0f) * uiSc, sy * uiSc, txtSc, std::string(kStatLbl[s]) + " " + std::to_string(sVals[s]), {245, 236, 216, 255});
            const float frac = std::clamp(static_cast<float>(sVals[s]) / 40.0f, 0.0f, 1.0f);
            if (tUi1) {
                r.drawTexture(tUi1, {2.0f, 499.0f, 185.0f, 6.0f}, R(rightX + 11.0f, sy + 10.0f, 76.0f, 4.0f), false, {255, 255, 255, 255});
                if (frac > 0.0f) {
                    r.drawTexture(tUi1, {250.0f, 492.0f, 183.0f * frac, 4.0f}, R(rightX + 12.0f, sy + 11.0f, 74.0f * frac, 2.0f), false, {255, 255, 255, 255});
                }
            }
        }

        // Center: DrawSelectClassContinueButton @0xbc9fc (UI1[63] already contains original cyan CONTINUE art)
        if (tUi1) r.drawTexture(tUi1, {246.0f, 73.0f, 64.0f, 20.0f}, R(cxMid - 38.0f, 196.0f, 76.0f, 22.0f), false, {255, 255, 255, 255});

        // Bottom: DrawSelectClassLowerFrame @0xbc9c0 + 6 class portrait cards flush across full viewport
        r.drawRect(R(0.0f, 237.0f, logW, 83.0f), {12, 10, 8, 210});
        if (tMm) {
            r.drawTexture(tMm, {2.0f, 474.0f, 480.0f, 19.0f}, R(0.0f, 222.0f, logW, 19.0f), false, {255, 255, 255, 255});
            r.drawTexture(tMm, {2.0f, 474.0f, 480.0f, 19.0f}, R(0.0f, 301.0f, logW, 19.0f), false, {255, 255, 255, 255});
        }
        const float slotStep = (logW - 36.0f) / 6.0f;
        for (int i = 0; i < 6; ++i) {
            ClassStarterInfo pci = db_.classStarterInfo(i);
            const float bx = 18.0f + static_cast<float>(i) * slotStep + (slotStep - 52.0f) * 0.5f;
            const bool isSel = (i == selectedClassId_);
            if (isSel && tUi1) {
                r.drawTexture(tUi1, {245.0f, 2.0f, 66.0f, 66.0f}, R(bx - 7.0f, 236.0f, 66.0f, 66.0f), false, {255, 240, 180, 220}, true);
            }
            if (tUi2) {
                r.drawTexture(tUi2, isSel ? Rect{144.0f, 2.0f, 39.0f, 36.0f} : Rect{102.0f, 2.0f, 39.0f, 36.0f},
                              R(bx, 244.0f, 52.0f, 50.0f), false, {255, 255, 255, 255});
            }
            const RgbaImage* psheet = nullptr;
            PngiRecord prect{};
            if (sprites_.getMiniPortraitSlice(pci.portraitIdx, psheet, prect) && psheet) {
                TextureHandle pt = getSheetTex(r, *psheet);
                if (pt) {
                    r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                       static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                  R(bx + 6.0f, 248.0f, 40.0f, 42.0f), false,
                                  isSel ? Color{255, 255, 255, 255} : Color{180, 175, 165, 210});
                }
            }
        }
        return;
    }

    map_.renderGroundLayers(r, sprites_, vp_);
    const WorldView wv = map_.computeWorldView(vp_);

    // Target ring under locked monster (1:1 GAMEPLAY_DrawFocus @ 0x063964: i_ui chunk 69)
    if (lockedTargetMonsterId_ != 0) {
        for (const auto& m : monsters_) {
            if (!m.alive || m.id != lockedTargetMonsterId_) continue;
            float mx = std::round((m.pos.x - wv.camX) * wv.scale);
            float my = std::round((m.pos.y - wv.camY) * wv.scale);
            CachedSprite fcs = getEntitySprite(r, 19, 69, 0, nullptr, -1, false, false);
            if (fcs.tex && fcs.w > 0 && fcs.h > 0) {
                r.drawTexture(fcs.tex, {0.0f, 0.0f, static_cast<float>(fcs.w), static_cast<float>(fcs.h)},
                              {std::round(mx - fcs.ax * wv.scale), std::round(my - fcs.ay * wv.scale),
                               std::round(fcs.w * wv.scale), std::round(fcs.h * wv.scale)},
                              false, {255, 255, 255, 235}, fcs.additive);
            } else {
                r.drawBorder({mx - 10.0f * wv.scale, my - 5.0f * wv.scale, 20.0f * wv.scale, 10.0f * wv.scale},
                             1.5f, {229, 169, 60, 230});
            }
            break;
        }
    }

    // Ground-layer VFX (EFFECTINFOBASE layer == 0)
    for (const auto& ef : effectPool_) {
        if (!ef.active || ef.layer != 0) continue;
        uint32_t step = static_cast<uint32_t>((ef.age / std::max(0.01f, ef.duration)) * static_cast<float>(ef.frameCount));
        if (ef.frameCount > 0 && step >= ef.frameCount) step = ef.frameCount - 1u;
        CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + ef.packId), ef.animChunkIdx, step, nullptr, -1, ef.flipH, true);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            float cx = (ef.pos.x - wv.camX) * wv.scale;
            float cy = (ef.pos.y - wv.camY) * wv.scale;
            const bool add = cs.additive || ((ef.flags & 0x04u) != 0u);
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 220}, add);
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i]) drawEntityOngoingAuras(r, party_[i], wv, true);
    }
    if (summonActive_ && summon_.alive) drawEntityOngoingAuras(r, summon_, wv, true);
    for (const auto& m : monsters_) {
        if (m.alive) drawEntityOngoingAuras(r, m, wv, true);
    }

    renderProps_.clear();
    map_.collectYProps(r, sprites_, vp_, renderProps_);
    auto& props = renderProps_;

    drawList_.clear();
    auto& drawList = drawList_;
    if (drawList.capacity() < props.size() + npcs_.size() + monsters_.size() + 3) {
        drawList.reserve(props.size() + npcs_.size() + monsters_.size() + 3);
    }

    for (const auto& pr : props) {
        int sk = pr.sortKey != 0 ? pr.sortKey : ((static_cast<int>(std::lround(pr.sortY)) << 8) | 1);
        drawList.push_back({sk, pr.tex, {0.0f, 0.0f, pr.srcW, pr.srcH},
                            {pr.dstX, pr.dstY, pr.dstW, pr.dstH}, pr.flipH, false, 0.0f, 0.0f, -1.0f, {255, 255, 255, 255}});
    }

    for (const auto& n : npcs_) {
        NpcDataInfo ni = db_.npcInfo(n.refId);
        // 1:1 CHAR_DrawEx @0x077be0: negative displayType is invisible trigger/blocker (draw nothing)
        if (ni.displayType < 0) continue;
        uint8_t actKind = (n.actorActionTimer > 0.0f) ? n.actorActionOverride : (n.isMoving ? 1 : 0);
        uint32_t step = static_cast<uint32_t>(n.animTimer * (n.isMoving ? 8.0f : 3.0f));
        CachedSprite cs{};
        if (ni.displayType == 0) {
            const auto& np = sprites_.npcs();
            const uint32_t base2 = static_cast<uint32_t>(np.counts[0]) + np.counts[1];
            const uint32_t end3 = base2 + np.counts[2] + np.counts[3];
            if (ni.animTypeId != 0xFFFFu && ni.animTypeId >= base2 && ni.animTypeId < end3) {
                cs = getEntitySprite(r, 7, ni.animTypeId, step, nullptr, ni.paletteId, false, true);
            }
        } else {
            NpcAbilityData ab = db_.npcAbilityData(n.refId);
            CostumeSelection cost;
            cost.slotVariant = ni.costume;
            if (ni.displayType == 4) {
                for (uint8_t g = 0; g < 20; ++g) {
                    cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], ab.classId, true, ni.flags);
                }
            }
            cs = getAnimSprite(r, ni.animTypeId, actKind, ab.classId, ab.weaponId, ab.offhandId,
                               ni.displayType, ni.displayInfo, n.facing, step, ni.paletteId,
                               (ni.displayType == 4 || ni.displayType == 1) ? &cost : nullptr);
        }
        float cx = (n.pos.x - wv.camX) * wv.scale;
        float cy = (n.pos.y - wv.camY) * wv.scale;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(n.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), -1.0f, {255, 255, 255, 255}});
        }
    }

    for (const auto& m : monsters_) {
        if (!m.alive) continue;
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
        if (m.isBoss && BossAi::classify(m.refId) == BossArchetype::DarkDevil && m.bossTetherTargetId != 0) {
            drawBossInternalDarkness(r, m, wv);
        }
        // Original Inotia 3 has NO raw red overhead HP bars on monsters (uses top-center target panel UI2[44]).
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(m.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), -1.0f, computeEntityColorFilter(m)});
        } else {
            r.drawRect({cx - 8.0f * wv.scale, cy - 16.0f * wv.scale, 16.0f * wv.scale, 16.0f * wv.scale}, {198, 56, 48, 255});
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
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
        const bool inAtkOrSkill = (p.state == CharState::Attack || p.state == CharState::SkillCast ||
                                   p.state == CharState::SkillChannel || p.attackAnimTimer > 0.0f);
        uint32_t step = static_cast<uint32_t>(p.animTimer * (inAtkOrSkill ? 14.0f : (p.isMoving ? 9.0f : 4.0f)));
        if (inAtkOrSkill) {
            AnimTypeInfo ai{};
            uint8_t effAct = actKind;
            resolvePartyAnimParams(i, actKind, ai, effAct);
            static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
            uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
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
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), -1.0f, computeEntityColorFilter(p)});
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
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), hpFrac, computeEntityColorFilter(summon_)});
        } else {
            r.drawRect({cx - 10.0f * wv.scale, cy - 22.0f * wv.scale, 20.0f * wv.scale, 22.0f * wv.scale}, {110, 145, 195, 255});
        }
    }

    const TextureHandle shadowTex = getSheetTex(r, sprites_.shadowSprite());
    std::stable_sort(drawList.begin(), drawList.end(),
                     [](const YDrawable& a, const YDrawable& b) { return a.sortKey < b.sortKey; });
    for (const auto& d : drawList) {
        if (d.hasShadow) {
            if (shadowTex) {
                // 1:1 MAP_DrawLayer @0x09090a: i_ui chunk 154 (16x12, ax=7, ay=6)
                r.drawTexture(shadowTex, {0.0f, 0.0f, 16.0f, 12.0f},
                              {std::round(d.shadowCx - 7.0f * wv.scale), std::round(d.shadowCy - 6.0f * wv.scale),
                               std::round(16.0f * wv.scale), std::round(12.0f * wv.scale)},
                              false, {255, 255, 255, 128});
            } else {
                r.drawRect({d.shadowCx - 7.0f * wv.scale, d.shadowCy + 1.0f * wv.scale, 14.0f * wv.scale, 5.0f * wv.scale}, {0, 0, 0, 100});
            }
        }
        r.drawTexture(d.tex, d.src, d.dst, d.flipH, d.tint);
        if (d.hpFrac >= 0.0f) {
            r.drawRect({d.shadowCx - 9.0f * wv.scale, d.dst.y - 4.0f, 18.0f * wv.scale, 3.0f}, {20, 17, 15, 200});
            r.drawRect({d.shadowCx - 9.0f * wv.scale, d.dst.y - 4.0f, 18.0f * wv.scale * d.hpFrac, 3.0f}, {255, 90, 80, 255});
        }
    }

    // Ground loot drops & dead mercenary tombstones (1:1 MAPITEMSYSTEM_Draw @ 0x093c40)
    for (const auto& gd : groundLoot_.drops()) {
        if (!gd.active) continue;
        const float dx = std::round((gd.pos.x - wv.camX) * wv.scale);
        const float dy = std::round((gd.pos.y - wv.camY) * wv.scale);
        const float isz = std::round(16.0f * wv.scale);
        drawItemIconScaled(r, gd.itemId, {dx - isz * 0.5f, dy - isz * 0.5f, isz, isz});
    }
    for (const auto& tb : groundLoot_.tombstones()) {
        if (!tb.active || tb.mapId != map_.mapId()) continue;
        const float tx = std::round((tb.pos.x - wv.camX) * wv.scale);
        const float ty = std::round((tb.pos.y - wv.camY) * wv.scale);
        r.drawRect({tx - 6.0f * wv.scale, ty - 10.0f * wv.scale, 12.0f * wv.scale, 12.0f * wv.scale}, {90, 86, 82, 230});
        r.drawBorder({tx - 6.0f * wv.scale, ty - 10.0f * wv.scale, 12.0f * wv.scale, 12.0f * wv.scale}, 1.0f, {210, 200, 185, 255});
    }

    map_.renderOverlayLayers(r, sprites_, vp_);
    map_.renderWeather(r, sprites_, vp_);

    if (mapEffectMode_ == 1) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {18, 22, 38, 42});
    }

    // Overhead NPC quest indicators (! gold = ready to accept, ? gold = ready to turn in, ? silver = in progress)
    // Cached per map/quest state hash to avoid per-frame QUESTINFOBASE full-table scans on RK3566.
    uint64_t badgeHash = 14695981039346656037ULL;
    auto hmix = [&](uint64_t v) { badgeHash ^= v; badgeHash *= 1099511628211ULL; };
    hmix(static_cast<uint64_t>(map_.mapId()));
    hmix(static_cast<uint64_t>(npcs_.size()));
    hmix(static_cast<uint64_t>(quests_.active.size()));
    hmix(static_cast<uint64_t>(quests_.completed.size()));
    for (const auto& aq : quests_.active) {
        hmix(aq.questId);
        hmix(aq.complete);
        hmix(aq.progress);
    }
    if (badgeHash != cachedNpcBadgeStateHash_) {
        cachedNpcBadgeStateHash_ = badgeHash;
        cachedNpcQuestBadge_.clear();
        auto getQs = [this](uint16_t q) { return quests_.questState(q); };
        for (const auto& n : npcs_) {
            if (cachedNpcQuestBadge_.count(n.refId) > 0) continue;
            bool hasTurnIn = false;
            bool hasInProgress = false;
            for (const auto& aq : quests_.active) {
                QuestMetaInfo meta = db_.questMeta(aq.questId);
                if (meta.endNpcId == static_cast<int16_t>(n.refId)) {
                    if (quests_.canTurnIn(aq.questId) || (meta.completeType == 0 && meta.objectives.empty())) {
                        hasTurnIn = true;
                        break;
                    }
                    hasInProgress = true;
                }
            }
            uint8_t code = 0;
            if (hasTurnIn) code = 2;
            else if (db_.hasQuestOfferedByNpc(n.refId, getQs)) code = 1;
            else if (hasInProgress) code = 3;
            cachedNpcQuestBadge_[n.refId] = code;
        }
    }
    for (const auto& n : npcs_) {
        auto bit = cachedNpcQuestBadge_.find(n.refId);
        uint8_t code = (bit != cachedNpcQuestBadge_.end()) ? bit->second : 0;
        if (code == 0) continue;
        // 1:1 CHARSYSTEM_GetInfoStateFromQuest @ 0x0849cc + UI_GetInfoStateSpriteID @ 0x0a76c8
        const uint8_t infoState = (code == 1) ? 3u : ((code == 2) ? 5u : 2u);
        const int sprId = SpritePack::infoStateSpriteId(infoState);
        float nx = std::round((n.pos.x - wv.camX) * wv.scale);
        float ny = std::round((n.pos.y - wv.camY) * wv.scale - 34.0f * wv.scale);
        CachedSprite bcs = (sprId >= 0) ? getEntitySprite(r, 19, static_cast<uint16_t>(sprId), 0, nullptr, -1, false, false) : CachedSprite{};
        if (mode_ == AppMode::Cutscene) continue;
        const int headH = std::max(db_.faceOffsetForChar(2, n.refId, 0) + 20,
                                   static_cast<int>(n.lastSpriteAnchorY) + 14);
        ny = std::round((n.pos.y - wv.camY) * wv.scale - headH * wv.scale +
                        std::sin(animTime_ * 4.5f) * 2.0f * wv.scale);
        if (bcs.tex && bcs.w > 0 && bcs.h > 0) {
            r.drawTexture(bcs.tex, {0.0f, 0.0f, static_cast<float>(bcs.w), static_cast<float>(bcs.h)},
                          {std::round(nx - bcs.ax * wv.scale), std::round(ny - bcs.ay * wv.scale),
                           std::round(bcs.w * wv.scale), std::round(bcs.h * wv.scale)},
                          false, {255, 255, 255, 255}, bcs.additive);
        } else {
            const char* glyph = (code == 1) ? "!" : "?";
            Color glyphCol = (code == 3) ? Color{195, 205, 215, 255} : Color{255, 215, 64, 255};
            r.drawRect({nx - 5.0f * wv.scale, ny - 1.0f * wv.scale, 10.0f * wv.scale, 12.0f * wv.scale}, {18, 14, 12, 210});
            const int gScale = std::max(1, static_cast<int>(std::lround(wv.scale)));
            r.drawText(nx - 3.0f * static_cast<float>(gScale), ny, gScale, glyph, glyphCol);
        }
    }

    // Active projectiles (1:1 ACTTRANSSYSTEM_Draw @0x70ed4: rotated i_ui sprites + animated effects)
    for (const auto& pr : projectilePool_) {
        if (!pr.active) continue;
        const float px = std::round((pr.pos.x - wv.camX) * wv.scale);
        const float py = std::round((pr.pos.y - wv.camY) * wv.scale);
        bool drew = false;
        if ((pr.transmitFlags & 0x01u) != 0u && pr.transmitVisualId > 0) {
            const CachedSprite cs = getEntitySprite(r, 19, pr.transmitVisualId, 0, nullptr, -1, false, false);
            if (cs.tex && cs.w > 0 && cs.h > 0) {
                const float angle = std::atan2(pr.vel.y, pr.vel.x);
                const bool glow = ((pr.transmitFlags & 0x04u) != 0u) || cs.additive;
                r.drawTextureRotated(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                     px, py, cs.w * wv.scale, cs.h * wv.scale, angle, {255, 255, 255, 245}, glow);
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
                        const bool add = cs.additive || ((ei.flags & 0x04u) != 0u);
                        r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                      {std::round(px - cs.ax * wv.scale), std::round(py - cs.ay * wv.scale),
                                       cs.w * wv.scale, cs.h * wv.scale}, false, {255, 255, 255, 240}, add);
                        drew = true;
                    }
                }
            }
        }
        if (!drew) {
            r.drawRect({px - 3.0f * wv.scale, py - 2.0f * wv.scale, 6.0f * wv.scale, 4.0f * wv.scale},
                       pr.isSkill ? Color{140, 220, 255, 255} : Color{255, 225, 120, 255});
        }
    }

    // Top-layer VFX (EFFECTINFOBASE layer != 0) + ongoing buff/state auras
    for (int i = 0; i < 3; ++i) {
        if (partyPresent_[i]) drawEntityOngoingAuras(r, party_[i], wv, false);
    }
    if (summonActive_ && summon_.alive) drawEntityOngoingAuras(r, summon_, wv, false);
    for (const auto& m : monsters_) {
        if (m.alive) drawEntityOngoingAuras(r, m, wv, false);
    }
    for (const auto& ef : effectPool_) {
        if (!ef.active || ef.layer == 0) continue;
        uint32_t step = static_cast<uint32_t>((ef.age / std::max(0.01f, ef.duration)) * static_cast<float>(ef.frameCount));
        if (ef.frameCount > 0 && step >= ef.frameCount) step = ef.frameCount - 1u;
        CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + ef.packId), ef.animChunkIdx, step, nullptr, -1, ef.flipH, true);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            float cx = (ef.pos.x - wv.camX) * wv.scale;
            float cy = (ef.pos.y - wv.camY) * wv.scale;
            const bool add = cs.additive || ((ef.flags & 0x04u) != 0u);
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(cx - cs.ax * wv.scale), std::round(cy - (cs.ay + 6.0f) * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 230}, add);
        }
    }

    // 1:1 EFFECTDAMAGE_Draw @0x8608c + i_imgfont.dat.jpg (SY=104, BY=84, SR=94)
    for (const auto& pf : floatPool_) {
        if (!pf.active) continue;
        const auto& fn = pf.fn;
        const float fx = std::round((fn.pos.x - wv.camX) * wv.scale);
        const float fy = std::round((fn.pos.y - wv.camY) * wv.scale);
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
            r.drawText(fx, fy, 1, txt, col);
            continue;
        }

        const int style = fn.crit ? 1 : (fn.isPartyHit ? 2 : 0);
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
            r.drawText(fx, fy, 1, std::to_string(fn.value), col);
        }
    }

    {
        float my = 10.0f;
        for (const auto& lm : groundLoot_.messages()) {
            if (!lm.active) continue;
            r.drawRect({8.0f, my - 1.0f, static_cast<float>(lm.text.size()) * 6.0f + 8.0f, 11.0f}, {16, 12, 10, 185});
            r.drawText(12.0f, my, 1, lm.text, {255, 224, 128, 255});
            my += 12.0f;
        }
    }
    if (fadeAlpha_ > 0.02f) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)},
                   {10, 8, 7, static_cast<uint8_t>(std::clamp(fadeAlpha_ * 255.0f, 0.0f, 255.0f))});
    }

    if (eventTipTimer_ > 0.0f && !eventTipToast_.empty()) {
        float tw = std::min(static_cast<float>(vp_.logicalW) - 24.0f,
                            std::max(160.0f, static_cast<float>(eventTipToast_.size()) * 6.5f + 24.0f));
        float tx = (static_cast<float>(vp_.logicalW) - tw) * 0.5f;
        r.drawRect({tx, 8.0f, tw, 22.0f}, {20, 17, 15, 220});
        r.drawBorder({tx, 8.0f, tw, 22.0f}, 1.5f, {229, 169, 60, 255});
        r.drawText(tx + 10.0f, 14.0f, 1, eventTipToast_, {245, 236, 216, 255});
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
            const float sc = std::min((vw - 24.0f) / std::max(1.0f, mw), (vh - 54.0f) / std::max(1.0f, mh));
            const float dw = std::round(mw * sc);
            const float dh = std::round(mh * sc);
            const float dx = std::floor((vw - dw) * 0.5f);
            const float dy = std::floor(24.0f + (vh - 50.0f - dh) * 0.5f);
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
                const bool vis = isMapVisited(node.targetMapId);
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
        r.drawText(vw - 118.0f, 6.0f, 1, "Green:Open  Gray:Lock", {196, 181, 155, 255});
        const WorldMapNodeInfo foc = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
        const std::string title = foc.name.empty() ? ("Region " + std::to_string(worldMapFocusNode_)) : foc.name;
        const bool canWarp = isMapVisited(foc.targetMapId) && !prologueBlockActive_ && !eventCombatActive_;
        r.drawRect({0.0f, vh - 24.0f, vw, 24.0f}, {28, 22, 18, 242});
        r.drawBorder({0.0f, vh - 24.0f, vw, 24.0f}, 1.0f, {212, 168, 76, 220});
        r.drawText(12.0f, vh - 17.0f, 1, title.substr(0, 26), {245, 236, 216, 255});
        r.drawRect({vw - 148.0f, vh - 21.0f, 70.0f, 18.0f}, canWarp ? Color{78, 58, 34, 255} : Color{36, 30, 26, 255});
        r.drawBorder({vw - 148.0f, vh - 21.0f, 70.0f, 18.0f}, 1.0f, canWarp ? Color{229, 169, 60, 255} : Color{96, 84, 72, 255});
        r.drawText(vw - 138.0f, vh - 16.0f, 1, canWarp ? "A: WARP" : "LOCKED", canWarp ? Color{255, 228, 136, 255} : Color{160, 146, 130, 255});
        r.drawRect({vw - 72.0f, vh - 21.0f, 64.0f, 18.0f}, {56, 38, 34, 255});
        r.drawBorder({vw - 72.0f, vh - 21.0f, 64.0f, 18.0f}, 1.0f, {168, 140, 108, 255});
        r.drawText(vw - 64.0f, vh - 16.0f, 1, "B: CLOSE", {245, 236, 216, 255});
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
        if (tUi1) r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(36.0f, 20.0f, 408.0f, 280.0f), false, {255, 255, 255, 255});
        else r.drawRect(R(36.0f, 20.0f, 408.0f, 280.0f), {33, 28, 24, 245});
        r.drawBorder(R(36.0f, 20.0f, 408.0f, 280.0f), 1.5f, {229, 169, 60, 255});

        const bool isStor = shop_.isStorageMode();
        const int tab = shop_.tabMode();
        const std::string hdr = isStor
            ? ("STORAGE  Bag:" + std::to_string(inventory_.bag.size()) + "/40  Box:" + std::to_string(inventory_.storage.size()) + "/40")
            : db_.npcName(shop_.npcId()).substr(0, 24);
        r.drawText(ox + 52.0f * sc, oy + 30.0f * sc, 1, hdr, {140, 28, 28, 255});
        if (!isStor) {
            r.drawText(ox + 332.0f * sc, oy + 30.0f * sc, 1, "GOLD: " + std::to_string(inventory_.gold), {75, 57, 45, 255});
        }

        // Visual Tab Strip
        const int tabCount = isStor ? 2 : 3;
        static const char* kShopTabs[3] = {"BUY", "SELL", "REPAIR/ENCH"};
        static const char* kStorTabs[2] = {"DEPOSIT", "WITHDRAW"};
        const float tabW = isStor ? 184.0f : 122.0f;
        for (int t = 0; t < tabCount; ++t) {
            const float tx = 50.0f + static_cast<float>(t) * (tabW + 6.0f);
            const bool active = (tab == t);
            r.drawRect(R(tx, 46.0f, tabW, 18.0f), active ? Color{78, 56, 32, 245} : Color{214, 198, 174, 230});
            r.drawBorder(R(tx, 46.0f, tabW, 18.0f), 1.0f, active ? Color{229, 169, 60, 255} : Color{120, 96, 72, 255});
            r.drawText(ox + (tx + 12.0f) * sc, oy + 51.0f * sc, 1,
                       isStor ? kStorTabs[t] : kShopTabs[t],
                       active ? Color{255, 228, 136, 255} : Color{62, 46, 34, 255});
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
            r.drawText(ox + 168.0f * sc, oy + 128.0f * sc, 1, emptyMsg, {92, 74, 58, 255});
        } else {
            for (int i = start; i < end; ++i) {
                const float iy = 72.0f + static_cast<float>(i - start) * 26.0f;
                const bool sel = (i == shop_.cursor());
                if (sel) {
                    r.drawRect(R(50.0f, iy - 2.0f, 380.0f, 24.0f), {78, 58, 36, 220});
                    r.drawBorder(R(50.0f, iy - 2.0f, 380.0f, 24.0f), 1.0f, {229, 169, 60, 255});
                }
                ItemStack st{};
                std::string rightTxt;
                Color rightCol = sel ? Color{255, 228, 136, 255} : Color{118, 68, 22, 255};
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
                    rightTxt = std::to_string(db_.itemSellPrice(st.itemId, st.optionCount, st.enchantLevel)) + "G";
                } else {
                    st = inventory_.bag[static_cast<size_t>(i)];
                    if (st.itemId == 34u) {
                        rightTxt = std::to_string(ShopSession::kRepairFlatPrice) + "G REPAIR";
                    } else {
                        rightTxt = "ENCH +" + std::to_string(st.enchantLevel);
                    }
                }
                if (sel) { selStack = st; hasSel = true; }
                if (tUi1) {
                    r.drawTexture(tUi1, {101.0f, 2.0f, 37.0f, 34.0f}, R(54.0f, iy, 20.0f, 20.0f), false, {255, 255, 255, 255});
                }
                drawItemIconScaled(r, st.itemId, R(56.0f, iy + 2.0f, 16.0f, 16.0f));
                std::string dispNm = formatItemDisplayName(st, db_);
                if (!isStor && tab != 0 && st.count > 1) dispNm += " x" + std::to_string(st.count);
                Color nameCol = sel ? itemGradeColor(st.grade, false) : itemGradeColor(st.grade, true);
                r.drawText(ox + 80.0f * sc, oy + (iy + 5.0f) * sc, 1, dispNm.substr(0, 28), nameCol);
                r.drawText(ox + 336.0f * sc, oy + (iy + 5.0f) * sc, 1, rightTxt, rightCol);
            }
        }

        // Inspection & Stat Compare Strip (UI_DrawValueCompareEx @0x64da9)
        r.drawRect(R(50.0f, 232.0f, 380.0f, 30.0f), {42, 32, 24, 235});
        r.drawBorder(R(50.0f, 232.0f, 380.0f, 30.0f), 1.0f, {168, 136, 92, 220});
        if (hasSel && selStack.itemId > 0) {
            int eqSlot = db_.itemEquipSlot(selStack.itemId);
            std::string insp = formatItemDisplayName(selStack, db_);
            if (eqSlot >= 0 && eqSlot < 8) {
                int nd = 0, nmd = 0, od = 0, omd = 0;
                int np = db_.itemBasePower(selStack.itemId, nd, nmd);
                uint16_t oid = inventory_.equipped[activePartyIdx_][eqSlot];
                int op = oid > 0 ? db_.itemBasePower(oid, od, omd) : 0;
                insp += "  Lv." + std::to_string(db_.itemReqLevel(selStack.itemId));
                if (np - op != 0) insp += " DMG" + std::string(np >= op ? "+" : "") + std::to_string(np - op);
                if (nd - od != 0) insp += " DEF" + std::string(nd >= od ? "+" : "") + std::to_string(nd - od);
                if (nmd - omd != 0) insp += " MDF" + std::string(nmd >= omd ? "+" : "") + std::to_string(nmd - omd);
            }
            if (selStack.optionCount > 0) insp += " [Opt:" + std::to_string(selStack.optionCount) + "]";
            r.drawText(ox + 58.0f * sc, oy + 242.0f * sc, 1, insp.substr(0, 56), {245, 236, 216, 255});
        } else {
            r.drawText(ox + 58.0f * sc, oy + 242.0f * sc, 1, "Select an item to inspect.", {196, 181, 155, 255});
        }

        const char* hint = isStor ? "L/R: TAB   A: MOVE   B: CLOSE"
            : (tab == 2 ? "L1/R1: TAB  A: REPAIR  X: ENCHANT  B: CLOSE"
                        : "L/R: TAB   A: CONFIRM   B: CLOSE");
        r.drawText(ox + 52.0f * sc, oy + 272.0f * sc, 1, hint, {75, 57, 45, 255});
        r.drawRect(R(372.0f, 267.0f, 58.0f, 19.0f), {56, 38, 34, 255});
        r.drawBorder(R(372.0f, 267.0f, 58.0f, 19.0f), 1.0f, {168, 140, 108, 255});
        r.drawText(ox + 382.0f * sc, oy + 272.0f * sc, 1, "CLOSE", {245, 236, 216, 255});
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
        if (tUi1) r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(36.0f, 20.0f, 408.0f, 280.0f), false, {255, 255, 255, 255});
        else r.drawRect(R(36.0f, 20.0f, 408.0f, 280.0f), {33, 28, 24, 245});
        r.drawBorder(R(36.0f, 20.0f, 408.0f, 280.0f), 1.5f, {229, 169, 60, 255});
        r.drawText(ox + 52.0f * sc, oy + 32.0f * sc, 1, "FUSION MACHINE", {140, 28, 28, 255});

        const int total = static_cast<int>(mixture_.recipeCount());
        if (total == 0) {
            r.drawText(ox + 150.0f * sc, oy + 126.0f * sc, 1, "No fusion recipes unlocked.", {92, 74, 58, 255});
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
                const MixtureRecipeInfo rec = db_.mixtureRecipe(mixture_.recipeIdAt(static_cast<size_t>(i)));
                const bool ok = mixture_.canCraft(i, inventory_, db_);
                if (tUi1) {
                    r.drawTexture(tUi1, {101.0f, 2.0f, 37.0f, 34.0f}, R(54.0f, iy, 18.0f, 18.0f), false, {255, 255, 255, 255});
                }
                drawItemIconScaled(r, rec.resultItemId, R(55.0f, iy + 1.0f, 16.0f, 16.0f));
                r.drawText(ox + 78.0f * sc, oy + (iy + 4.0f) * sc, 1,
                           db_.itemName(rec.resultItemId).substr(0, 26) + (rec.isSpecial ? " [SP]" : ""),
                           sel ? Color{245, 236, 216, 255} : Color{75, 57, 45, 255});
                r.drawText(ox + 372.0f * sc, oy + (iy + 4.0f) * sc, 1,
                           ok ? "READY" : "NEED",
                           ok ? (sel ? Color{130, 240, 155, 255} : Color{18, 96, 44, 255})
                              : (sel ? Color{255, 160, 148, 255} : Color{140, 38, 32, 255}));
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
                r.drawText(ox + (sx + 4.0f) * sc, oy + 238.0f * sc, 1,
                           db_.itemName(static_cast<uint16_t>(ing.itemId)).substr(0, 10),
                           {220, 210, 195, 255});
            }
        }
        r.drawRect(R(52.0f, 268.0f, 82.0f, 19.0f), {42, 82, 48, 255});
        r.drawBorder(R(52.0f, 268.0f, 82.0f, 19.0f), 1.0f, {130, 225, 150, 255});
        r.drawText(ox + 64.0f * sc, oy + 273.0f * sc, 1, "A: CRAFT", {245, 236, 216, 255});
        r.drawRect(R(366.0f, 268.0f, 64.0f, 19.0f), {56, 38, 34, 255});
        r.drawBorder(R(366.0f, 268.0f, 64.0f, 19.0f), 1.0f, {168, 140, 108, 255});
        r.drawText(ox + 374.0f * sc, oy + 273.0f * sc, 1, "B: CLOSE", {245, 236, 216, 255});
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
        const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
        if (tUi1) {
            r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, {px, py, pw, ph}, false, {255, 255, 255, 255});
        } else {
            r.drawRect({px, py, pw, ph}, {33, 28, 24, 245});
            r.drawBorder({px, py, pw, ph}, 2.0f, {229, 169, 60, 255});
        }
        const int scrolls = inventory_.itemCount(kResurrectionScrollItemId);
        const int txtSc = std::max(1, static_cast<int>(std::round(sc * 0.85f)));
        r.drawText(px + 24.0f * sc, py + 16.0f * sc, txtSc, "PARTY WIPED OUT", {140, 28, 28, 255});
        for (int o = 0; o < 2; ++o) {
            const float oy = py + (48.0f + static_cast<float>(o) * 30.0f) * sc;
            const bool sel = (wipeOutCursor_ == o);
            if (sel) r.drawRect({px + 18.0f * sc, oy - 4.0f, pw - 36.0f * sc, 22.0f * sc}, {229, 169, 60, 110});
            const std::string lbl = (o == 0) ? "Game Over (Title)" : ("Resurrect (Scroll x" + std::to_string(scrolls) + ")");
            const Color col = (o == 1 && scrolls <= 0) ? Color{140, 130, 120, 200}
                            : (sel ? Color{140, 28, 28, 255} : Color{75, 57, 45, 255});
            r.drawText(px + 26.0f * sc, oy, txtSc, lbl, col);
        }
        r.drawText(px + 24.0f * sc, py + ph - 20.0f * sc, txtSc, "A: SELECT   B: TITLE", {75, 57, 45, 255});
        return;
    }
    if (mode_ == AppMode::Cutscene) {
        if (!events_.choices.empty()) {
            // Unified Bubble Choice Dialog (uses original UI1 9-slice bubble frame)
            size_t maxLen = 18;
            for (const auto& c : events_.choices) maxLen = std::max(maxLen, c.size());
            const float cw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 32.0f, 160.0f, static_cast<float>(vp_.logicalW) - 32.0f));
            const float ch = std::floor(18.0f * static_cast<float>(events_.choices.size()) + 18.0f);
            const float cx = std::floor((static_cast<float>(vp_.logicalW) - cw) * 0.5f);
            const float cy = std::floor((static_cast<float>(vp_.logicalH) - ch) * 0.45f);
            drawBubbleFrame(r, cx, cy, cw, ch, false, 0.0f);
            for (size_t i = 0; i < events_.choices.size(); ++i) {
                bool sel = (static_cast<int>(i) == events_.selectedChoiceIdx);
                float iy = cy + 9.0f + static_cast<float>(i) * 18.0f;
                if (sel) {
                    r.drawRect({cx + 6.0f, iy - 2.0f, cw - 12.0f, 16.0f}, {229, 169, 60, 88});
                    r.drawBorder({cx + 6.0f, iy - 2.0f, cw - 12.0f, 16.0f}, 1.0f, {176, 98, 22, 255});
                }
                r.drawText(cx + 14.0f, iy + 2.0f, 1, events_.choices[i],
                           sel ? Color{110, 69, 24, 255} : Color{20, 17, 15, 255});
            }
            return;
        }
        if (!events_.waitingForTimer && !events_.dialogText.empty()) {
            drawStoryDialog(r, wv);
        }
        return;
    }

    if (mode_ == AppMode::PauseMenu) {
        renderPauseMenu(r);
    }
}

bool GameApp::findSpeakerWorldPos(uint8_t spkType, uint16_t spkId, Vec2& outPos) const {
    if (spkType == 0 || (spkType == 2 && spkId == 283 && prologueBlockActive_)) {
        outPos = party_[activePartyIdx_].pos;
        return true;
    }
    if (spkType == 2) {
        for (const auto& n : npcs_) {
            if (n.refId == spkId) { outPos = n.pos; return true; }
        }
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

void GameApp::drawBubbleFrame(IRender2D& r, float bx, float by, float bw, float bh,
                              bool showTail, float tailX) const {
    // 1:1 DrawSpeechBubble @0x0ab69c using UI1.png IMGSYS[2][55..60], pixel-snapped
    bx = std::floor(bx);
    by = std::floor(by);
    bw = std::floor(bw);
    bh = std::floor(bh);
    tailX = std::floor(tailX);
    r.drawRect({bx + 4.0f, by + 4.0f, std::max(0.0f, bw - 8.0f), std::max(0.0f, bh - 8.0f)}, {252, 248, 238, 246});
    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    if (tUi1) {
        const float midW = std::max(0.0f, bw - 14.0f);
        const float midSrcW = std::min(240.0f, midW);
        r.drawTexture(tUi1, {256.0f, 142.0f, midSrcW, 7.0f}, {bx + 7.0f, by, midW, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {256.0f, 142.0f, midSrcW, 7.0f}, {bx + 7.0f, by + bh - 7.0f, midW, 7.0f}, false, {255, 255, 255, 255});
        r.drawRect({bx, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {74, 58, 44, 255});
        r.drawRect({bx + 1.0f, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {214, 198, 174, 255});
        r.drawRect({bx + bw - 2.0f, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {214, 198, 174, 255});
        r.drawRect({bx + bw - 1.0f, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {74, 58, 44, 255});
        r.drawTexture(tUi1, {192.0f, 2.0f, 7.0f, 7.0f}, {bx, by, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {225.0f, 2.0f, 7.0f, 7.0f}, {bx + bw - 7.0f, by, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {192.0f, 26.0f, 7.0f, 7.0f}, {bx, by + bh - 7.0f, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {225.0f, 26.0f, 7.0f, 7.0f}, {bx + bw - 7.0f, by + bh - 7.0f, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        if (showTail) {
            r.drawTexture(tUi1, {212.0f, 26.0f, 10.0f, 14.0f}, {tailX, by + bh - 4.0f, 10.0f, 14.0f}, false, {255, 255, 255, 255});
            r.drawRect({tailX + 2.0f, by + bh - 5.0f, 6.0f, 3.0f}, {252, 248, 238, 246});
        }
    } else {
        r.drawBorder({bx, by, bw, bh}, 1.5f, {74, 58, 44, 255});
    }
}

void GameApp::drawSpeechBubble(IRender2D& r, float anchorX, float anchorY,
                               const std::string& speakerName,
                               const std::vector<std::string>& lines,
                               bool showNextIndicator,
                               float maxBottomY,
                               bool showTail,
                               int miniPortraitIdx) const {
    const bool hasPortrait = (miniPortraitIdx >= 0);
    const float portraitW = hasPortrait ? 28.0f : 0.0f;
    size_t maxLen = speakerName.size();
    for (const auto& ln : lines) maxLen = std::max(maxLen, ln.size());
    const float maxBw = std::min(312.0f, static_cast<float>(vp_.logicalW) - 20.0f);
    const float bw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 30.0f + portraitW, 92.0f, maxBw));
    const float headerH = speakerName.empty() ? 0.0f : 14.0f;
    const float bodyH = static_cast<float>(std::max<size_t>(1, lines.size())) * 12.0f;
    const float contentH = std::max(hasPortrait ? 26.0f : 0.0f, headerH + bodyH);
    const float bh = std::floor(contentH + 18.0f);

    const float rawBx = anchorX - bw * 0.5f;
    const float rawBy = showTail ? (anchorY - 38.0f - bh - 12.0f) : anchorY;
    const float bx = std::floor(std::clamp(rawBx, 10.0f, std::max(10.0f, static_cast<float>(vp_.logicalW) - bw - 10.0f)));
    const float maxBy = std::max(10.0f, maxBottomY - bh - (showTail ? 14.0f : 6.0f));
    const float by = std::floor(std::clamp(rawBy, 10.0f, maxBy));
    const float tailX = std::floor(std::clamp(anchorX - 5.0f, bx + 12.0f, bx + bw - 22.0f));

    drawBubbleFrame(r, bx, by, bw, bh, showTail, tailX);

    if (hasPortrait) {
        const RgbaImage* psheet = nullptr;
        PngiRecord prect{};
        if (sprites_.getMiniPortraitSlice(miniPortraitIdx, psheet, prect) && psheet) {
            TextureHandle pt = getSheetTex(r, *psheet);
            if (pt) {
                const float py = std::floor(by + (bh - 24.0f) * 0.5f);
                r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                   static_cast<float>(prect.w), static_cast<float>(prect.h)},
                              {bx + 9.0f, py, 24.0f, 24.0f}, false, {255, 255, 255, 255});
                r.drawBorder({bx + 9.0f, py, 24.0f, 24.0f}, 1.0f, {120, 96, 72, 200});
            }
        }
    }

    const float tx = bx + 11.0f + portraitW;
    float ly = by + 9.0f;
    if (!speakerName.empty()) {
        r.drawText(tx, ly, 1, speakerName, {118, 68, 22, 255});
        ly += 14.0f;
    }
    for (const auto& ln : lines) {
        r.drawText(tx, ly, 1, ln, {26, 20, 16, 255});
        ly += 12.0f;
    }
    if (showNextIndicator) {
        float bob = std::floor(std::sin(animTime_ * 6.0f) * 1.5f);
        r.drawText(bx + bw - 13.0f, by + bh - 12.0f + bob, 1, "v", {176, 98, 22, 255});
    }
}

void GameApp::drawStoryDialog(IRender2D& r, const WorldView& wv) const {
    // 100% Unified Bubble Renderer for ALL dialog types (cutscene, NPC chat, narration, monologue)
    const int maxCols = std::max(20, std::min(42, (vp_.logicalW - 76) / 6));
    auto lines = wrapDialogLines(events_.dialogText, maxCols, 6);

    if (events_.isCenterNarration) {
        drawSpeechBubble(r, static_cast<float>(vp_.logicalW) * 0.5f, 28.0f, "", lines,
                         true, static_cast<float>(vp_.logicalH) - 12.0f, false, -1);
        return;
    }

    Vec2 spkWorld{};
    const bool hasSpkPos = findSpeakerWorldPos(events_.activeSpeakerType, events_.activeSpeakerId, spkWorld);
    const float spkSx = (spkWorld.x - wv.camX) * wv.scale;
    const float spkSy = (spkWorld.y - wv.camY) * wv.scale;
    const bool spkVisible = hasSpkPos && spkSx >= -16.0f && spkSx <= static_cast<float>(vp_.logicalW) + 16.0f &&
                            spkSy >= -16.0f && spkSy <= static_cast<float>(vp_.logicalH) + 16.0f;

    const int miniPort = (events_.activePortraitIdx >= 0) ? events_.activePortraitIdx : -1;
    if (spkVisible) {
        drawSpeechBubble(r, spkSx, spkSy, events_.speaker, lines, true,
                         static_cast<float>(vp_.logicalH) - 12.0f, true, miniPort);
    } else {
        drawSpeechBubble(r, static_cast<float>(vp_.logicalW) * 0.5f, 22.0f, events_.speaker, lines, true,
                         static_cast<float>(vp_.logicalH) - 12.0f, false, miniPort);
    }
}

void GameApp::executeSystemMenuAction(int idx) {
    if (idx == 0) {
        bool ok = saveSlot(pauseSaveSlot_);
        eventTipToast_ = ok ? ("Saved Slot " + std::to_string(pauseSaveSlot_ + 1)) : "Save failed";
        eventTipTimer_ = 2.0f;
        playSfxById(ok ? 1 : 2);
    } else if (idx == 1) {
        bool ok = loadSlot(pauseSaveSlot_);
        eventTipToast_ = ok ? ("Loaded Slot " + std::to_string(pauseSaveSlot_ + 1)) : ("No save in Slot " + std::to_string(pauseSaveSlot_ + 1));
        eventTipTimer_ = 2.0f;
        playSfxById(ok ? 1 : 2);
    } else if (idx == 2) {
        setGameSpeed((gameSpeed_ >= 3) ? 1 : (gameSpeed_ + 1));
        eventTipToast_ = "Speed " + std::to_string(gameSpeed_) + "x";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 3) {
        pauseDisplayCycleRequested_ = true;
        eventTipToast_ = "Display preset cycled";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 4) {
        setLanguage((languageId_ + 1) % 2);
        eventTipToast_ = (languageId_ == 0) ? "Language: English" : "Language: Francais";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 5) {
        audioMuted_ = !audioMuted_;
        if (audio_) {
            if (audioMuted_) {
                audio_->stopBgm();
                audio_->stopAmbient();
            } else {
                const MapInfo& mi = db_.mapInfo(static_cast<uint16_t>(map_.mapId()));
                if (mi.bgmId != 255) {
                    std::string bgm = db_.bgmFilename(mi.bgmId);
                    if (!bgm.empty()) audio_->playBgm(bgm, true);
                }
            }
        }
        eventTipToast_ = audioMuted_ ? "Audio: OFF" : "Audio: ON";
        eventTipTimer_ = 1.5f;
        playSfxById(1);
    } else if (idx == 6) {
        pauseHelpRequested_ = true;
        eventTipToast_ = "Opened Help Guide on 2nd Screen";
        eventTipTimer_ = 1.8f;
        playSfxById(1);
    } else if (idx == 7) {
        pauseDetailOpen_ = false;
        titleSavePickerOpen_ = false;
        titleCursor_ = 0;
        mode_ = AppMode::Title;
        if (audio_ && !audioMuted_) audio_->playBgm("Title.ogg", true);
    }
}

namespace {
// Single Source of Truth 480x320 layout constants for Pause Menu (render, cursor overlay, and touch)
struct PauseUiRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
inline PauseUiRect pauseCloseBtn() { return {442.0f, 0.0f, 34.0f, 28.0f}; }
inline PauseUiRect pauseTabHitRect(int t) {
    const float bx = 38.0f + static_cast<float>(t) * 67.0f;
    return {bx - 10.0f, 262.0f, 66.0f, 54.0f};
}
inline PauseUiRect pausePartyTabRect(int i) {
    static const float kTabY[3] = {32.0f, 102.0f, 172.0f};
    return {396.0f, kTabY[i], 67.0f, 80.0f};
}
inline PauseUiRect pauseStatRowRect(int s) {
    return {54.0f, 166.0f + static_cast<float>(s) * 16.0f, 122.0f, 15.0f};
}
inline PauseUiRect pauseStatPlusRect(int s) {
    return {154.0f, 166.0f + static_cast<float>(s) * 16.0f, 20.0f, 15.0f};
}
inline PauseUiRect pauseEquipSlotRect(int s) {
    return {52.0f + static_cast<float>(s % 2) * 42.0f, 44.0f + static_cast<float>(s / 2) * 38.0f, 37.0f, 34.0f};
}
inline PauseUiRect pauseBagCellRect(int local0to15) {
    return {222.0f + static_cast<float>(local0to15 % 4) * 40.0f,
            46.0f + static_cast<float>(local0to15 / 4) * 36.0f,
            37.0f, 33.0f};
}
inline PauseUiRect pauseSkillSlotRect(int pane0or1, int i0to7) {
    const float baseX = (pane0or1 == 0) ? 56.0f : 226.0f;
    return {baseX + static_cast<float>(i0to7 % 2) * 76.0f,
            56.0f + static_cast<float>(i0to7 / 2) * 34.0f,
            72.0f, 30.0f};
}
inline PauseUiRect pauseSysRowRect(int s) {
    return {60.0f, 36.0f + static_cast<float>(s) * 22.0f, 322.0f, 20.0f};
}
} // namespace

void GameApp::renderPauseMenu(IRender2D& r) const {
    // 1:1 TouchUIView Pause Menu using verified original atlas rects from libgame.so IMGSYS_GetLoc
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
    // WCAG AA >= 4.5:1 inks on original parchment
    const Color kInkDark{44, 30, 20, 255};
    const Color kInkCrimson{135, 22, 22, 255};
    const Color kInkMuted{72, 52, 36, 255};
    const Color kInkLight{245, 236, 216, 255};
    const Color kInkGold{229, 169, 60, 255};

    r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {8, 6, 5, 175});

    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    const TextureHandle tUi2 = getSheetTex(r, sprites_.ui2Sheet());
    const TextureHandle tQuest = getSheetTex(r, sprites_.questSheet());
    const TextureHandle tSkill = getSheetTex(r, sprites_.skillIcons());

    auto drawRoundRect = [&](float x, float y, float w, float h) {
        r.drawRect(R(x + 12.0f, y + 12.0f, w - 24.0f, h - 24.0f), {28, 22, 18, 226});
        if (!tUi1) {
            r.drawBorder(R(x, y, w, h), 1.5f, {160, 140, 108, 255});
            return;
        }
        r.drawTexture(tUi1, {464.0f, 106.0f, 15.0f, 15.0f}, R(x, y, 15.0f, 15.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {482.0f, 106.0f, 15.0f, 15.0f}, R(x + w - 15.0f, y, 15.0f, 15.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {464.0f, 124.0f, 15.0f, 15.0f}, R(x, y + h - 15.0f, 15.0f, 15.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {482.0f, 124.0f, 15.0f, 15.0f}, R(x + w - 15.0f, y + h - 15.0f, 15.0f, 15.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {441.0f, 153.0f, 15.0f, 280.0f}, R(x, y + 15.0f, 15.0f, h - 30.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {441.0f, 153.0f, 15.0f, 280.0f}, R(x + w - 15.0f, y + 15.0f, 15.0f, h - 30.0f), true, {255, 255, 255, 255});
        r.drawTexture(tUi1, {250.0f, 396.0f, 180.0f, 15.0f}, R(x + 15.0f, y, w - 30.0f, 15.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {250.0f, 396.0f, 180.0f, 15.0f}, R(x + 15.0f, y + h - 15.0f, w - 30.0f, 15.0f), false, {255, 255, 255, 255});
    };

    const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
    const Entity& m = party_[ci];

    auto drawPartyTab = [&](int idx, bool active) {
        const PauseUiRect tr = pausePartyTabRect(idx);
        if (tUi1) {
            r.drawTexture(tUi1, {314.0f, 2.0f, 67.0f, 85.0f}, RP(tr), false,
                          active ? Color{255, 255, 255, 255} : Color{175, 165, 150, 220});
        }
        if (partyPresent_[idx]) {
            const RgbaImage* psheet = nullptr;
            PngiRecord prect{};
            if (sprites_.getMiniPortraitSlice(party_[idx].portraitIdx, psheet, prect) && psheet) {
                TextureHandle pt = getSheetTex(r, *psheet);
                if (pt) {
                    const bool alive = (party_[idx].alive && party_[idx].hp > 0);
                    r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                       static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                  R(tr.x + 15.0f, tr.y + 18.0f, 40.0f, 42.0f), false,
                                  !alive ? Color{120, 90, 90, 190}
                                         : (active ? Color{255, 255, 255, 255} : Color{160, 155, 145, 210}));
                }
            }
        }
    };

    for (int i = 0; i < 3; ++i) {
        if (i != ci) drawPartyTab(i, false);
    }

    if (tUi1) {
        r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(40.0f, 20.0f, 385.0f, 240.0f), false, {255, 255, 255, 255});
    } else {
        r.drawRect(R(40.0f, 20.0f, 385.0f, 240.0f), {33, 28, 24, 245});
        r.drawBorder(R(40.0f, 20.0f, 385.0f, 240.0f), 2.0f, kInkGold);
    }

    drawPartyTab(ci, true);
    // Close / Back icon (UI2[29] 325,153,42,40) positioned clear of Party Tab 0
    if (tUi2) r.drawTexture(tUi2, {325.0f, 153.0f, 42.0f, 40.0f}, RP(pauseCloseBtn()), false, {255, 255, 255, 255});

    // Bottom 6-Tab Bar
    if (tUi1) {
        r.drawTexture(tUi1, {2.0f, 51.0f, 240.0f, 62.0f}, R(0.0f, 260.0f, 240.0f, 60.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {2.0f, 396.0f, 245.0f, 62.0f}, R(240.0f, 260.0f, 240.0f, 60.0f), false, {255, 255, 255, 255});
    } else {
        r.drawRect(R(0.0f, 260.0f, 480.0f, 60.0f), {24, 20, 17, 245});
    }
    static const Rect kTabSrc[6] = {
        {246.0f, 96.0f, 48.0f, 20.0f},
        {297.0f, 96.0f, 39.0f, 20.0f},
        {339.0f, 96.0f, 37.0f, 20.0f},
        {246.0f, 119.0f, 43.0f, 20.0f},
        {292.0f, 119.0f, 42.0f, 20.0f},
        {337.0f, 119.0f, 54.0f, 20.0f},
    };
    static const char* kTabNames[6] = {"STATUS", "EQUIP", "SKILL", "PARTY", "QUEST", "SYSTEM"};
    for (int t = 0; t < 6; ++t) {
        const bool sel = (t == pauseTab_);
        const PauseUiRect thr = pauseTabHitRect(t);
        const float bx = thr.x + 10.0f;
        if (sel && tUi1) {
            r.drawTexture(tUi1, {245.0f, 2.0f, 66.0f, 66.0f}, RP(thr), false, {255, 255, 255, 205});
        }
        if (tUi1) {
            r.drawTexture(tUi1, kTabSrc[t], R(bx, 278.0f, kTabSrc[t].w, kTabSrc[t].h), false,
                          sel ? Color{255, 242, 188, 255} : Color{185, 175, 160, 225});
        } else {
            r.drawText(ox + bx * uiScale, oy + 282.0f * uiScale, 1, kTabNames[t],
                       sel ? kInkGold : kInkLight);
        }
    }

    auto drawGauge = [&](float gx, float gy, float w, float frac, float srcY) {
        frac = std::clamp(frac, 0.0f, 1.0f);
        if (tUi1) {
            r.drawTexture(tUi1, {2.0f, 499.0f, 185.0f, 6.0f}, R(gx, gy, w, 6.0f), false, {255, 255, 255, 255});
            if (frac > 0.0f) {
                r.drawTexture(tUi1, {250.0f, srcY, 183.0f * frac, 4.0f}, R(gx + 1.0f, gy + 1.0f, (w - 2.0f) * frac, 4.0f),
                              false, {255, 255, 255, 255});
            }
        } else {
            r.drawRect(R(gx, gy, w, 6.0f), {20, 17, 15, 255});
            r.drawRect(R(gx + 1.0f, gy + 1.0f, (w - 2.0f) * frac, 4.0f), kInkGold);
        }
    };

    auto drawItemIcon = [&](uint16_t itemId, float dx, float dy, float sz) {
        drawItemIconScaled(r, itemId, R(dx, dy, sz, sz));
    };

    auto drawHeroPreview = [&](float cx, float cy) {
        CachedSprite cs = getPartySprite(r, ci, 0, 0, static_cast<uint32_t>(animTime_ * 4.0f));
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          R(cx - cs.ax * 1.15f, cy - cs.ay * 1.15f, cs.w * 1.15f, cs.h * 1.15f), false, {255, 255, 255, 255});
        }
    };

    if (pauseTab_ == 0) {
        // STATUS (1:1 TouchUIView_DrawStatus @0xc7d18)
        if (tUi2) r.drawTexture(tUi2, {102.0f, 108.0f, 132.0f, 79.0f}, R(56.0f, 52.0f, 118.0f, 94.0f), false, {255, 255, 255, 255});
        drawHeroPreview(115.0f, 126.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 36.0f * uiScale, 1, m.name + "  Lv." + std::to_string(m.level), kInkCrimson);
        r.drawText(ox + 186.0f * uiScale, oy + 52.0f * uiScale, 1, db_.className(m.classId), kInkMuted);

        r.drawText(ox + 186.0f * uiScale, oy + 76.0f * uiScale, 1, "HP " + std::to_string(m.hp) + "/" + std::to_string(m.stats.maxHp), kInkDark);
        drawGauge(186.0f, 89.0f, 185.0f, static_cast<float>(m.hp) / std::max(1, m.stats.maxHp), 506.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 98.0f * uiScale, 1, "MP " + std::to_string(m.mp) + "/" + std::to_string(m.stats.maxMp), kInkDark);
        drawGauge(186.0f, 111.0f, 185.0f, static_cast<float>(m.mp) / std::max(1, m.stats.maxMp), 499.0f);
        const uint32_t nextExp = std::max(1u, nextExpForLevel(m.level, &db_));
        r.drawText(ox + 186.0f * uiScale, oy + 120.0f * uiScale, 1, "EXP " + std::to_string(m.exp) + "/" + std::to_string(nextExp), kInkDark);
        drawGauge(186.0f, 133.0f, 185.0f, static_cast<float>(m.exp) / static_cast<float>(nextExp), 492.0f);

        static const char* kStatNames[5] = {"STR", "DEX", "VIT", "INT", "MEN"};
        const BaseStats& ep = (m.stats.effectivePrimary.str > 0 || m.stats.effectivePrimary.vit > 0)
            ? m.stats.effectivePrimary
            : BaseStats{m.baseStats.str + m.bonusStats.str, m.baseStats.dex + m.bonusStats.dex,
                        m.baseStats.vit + m.bonusStats.vit, m.baseStats.intel + m.bonusStats.intel,
                        m.baseStats.men + m.bonusStats.men, m.baseStats.luk + m.bonusStats.luk};
        const int statVals[5] = {ep.str, ep.dex, ep.vit, ep.intel, ep.men};
        r.drawText(ox + 58.0f * uiScale, oy + 152.0f * uiScale, 1, "PTS: " + std::to_string(m.statPoints), kInkCrimson);
        for (int s = 0; s < 5; ++s) {
            const PauseUiRect sr = pauseStatRowRect(s);
            const bool sel = (s == pauseCursor_);
            if (sel) {
                r.drawRect(RP(sr), {52, 36, 24, 225});
                r.drawBorder(RP(sr), 1.0f, kInkGold);
            }
            r.drawText(ox + (sr.x + 6.0f) * uiScale, oy + (sr.y + 3.0f) * uiScale, 1,
                       std::string(kStatNames[s]) + "  " + std::to_string(statVals[s]),
                       sel ? kInkLight : kInkDark);
            if (m.statPoints > 0) {
                const PauseUiRect pr = pauseStatPlusRect(s);
                if (tUi1) {
                    r.drawTexture(tUi1, {2.0f, 2.0f, 30.0f, 30.0f}, R(pr.x + 3.0f, pr.y + 1.0f, 13.0f, 13.0f), false, {255, 255, 255, 255});
                } else {
                    r.drawRect(R(pr.x + 2.0f, pr.y + 1.0f, 14.0f, 13.0f), kInkCrimson);
                    r.drawText(ox + (pr.x + 6.0f) * uiScale, oy + (pr.y + 3.0f) * uiScale, 1, "+", kInkLight);
                }
            }
        }
        // Full 2-column derived grid (TouchUIView_DrawStatus @0xc7d18)
        r.drawText(ox + 186.0f * uiScale, oy + 156.0f * uiScale, 1,
                   "DMG " + std::to_string(m.stats.minPhysDmg) + "-" + std::to_string(m.stats.physDmg), kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 156.0f * uiScale, 1,
                   "M.DMG " + std::to_string(m.stats.magDmg), kInkDark);
        r.drawText(ox + 186.0f * uiScale, oy + 170.0f * uiScale, 1,
                   "DEF " + std::to_string(m.stats.physDef), kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 170.0f * uiScale, 1,
                   "M.DEF " + std::to_string(m.stats.magDef), kInkDark);
        r.drawText(ox + 186.0f * uiScale, oy + 184.0f * uiScale, 1,
                   "CRT " + std::to_string(m.stats.critPct) + "%", kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 184.0f * uiScale, 1,
                   "M.CRT " + std::to_string(m.stats.magCritPct) + "%", kInkDark);
        r.drawText(ox + 186.0f * uiScale, oy + 198.0f * uiScale, 1,
                   "EVD " + std::to_string(m.stats.evadePct) + "%", kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 198.0f * uiScale, 1,
                   "HIT " + std::to_string(m.stats.hitPermille / 10) + "%", kInkDark);
        r.drawText(ox + 186.0f * uiScale, oy + 220.0f * uiScale, 1,
                   "GOLD: " + std::to_string(inventory_.gold), kInkCrimson);
    } else if (pauseTab_ == 1) {
        // EQUIP (1:1 TouchUIView_DrawEquip @0xc8f64 — 8 slots left, 4x4=16 bag grid right w/ page switcher)
        if (tUi1) r.drawTexture(tUi1, {390.0f, 153.0f, 47.0f, 231.0f}, R(196.0f, 26.0f, 22.0f, 220.0f), false, {255, 255, 255, 220});
        static const Rect kEquipBg[8] = {
            {394.0f, 2.0f, 32.0f, 32.0f}, {429.0f, 2.0f, 32.0f, 32.0f},
            {394.0f, 37.0f, 32.0f, 32.0f}, {429.0f, 37.0f, 32.0f, 32.0f},
            {394.0f, 72.0f, 32.0f, 32.0f}, {429.0f, 72.0f, 32.0f, 32.0f},
            {394.0f, 107.0f, 32.0f, 32.0f}, {429.0f, 107.0f, 32.0f, 32.0f},
        };
        for (int s = 0; s < 8; ++s) {
            const PauseUiRect er = pauseEquipSlotRect(s);
            const bool sel = (!pauseDetailOpen_ && s == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              RP(er), false, {255, 255, 255, 255});
            }
            uint16_t eid = inventory_.equipped[ci][s];
            if (eid > 0) drawItemIcon(eid, er.x + 4.0f, er.y + 3.0f, 28.0f);
            else if (tUi1) r.drawTexture(tUi1, kEquipBg[s], R(er.x + 3.0f, er.y + 2.0f, 30.0f, 30.0f), false, {200, 190, 175, 190});
            if (sel && tUi1) r.drawTexture(tUi1, {464.0f, 39.0f, 43.0f, 40.0f}, R(er.x - 3.0f, er.y - 3.0f, 43.0f, 40.0f), false, {255, 255, 255, 255});
        }
        // Character preview neatly placed between equip grid (max x=131) and divider (x=196)
        drawHeroPreview(163.0f, 130.0f);

        // Bag Header + 3-page switcher covering all 40 slots (16 slots per page)
        const int bagPage = pauseDetailOpen_ ? std::clamp(pauseCursor_ / 16, 0, 2) : std::clamp(pauseBagPage_, 0, 2);
        r.drawText(ox + 222.0f * uiScale, oy + 31.0f * uiScale, 1,
                   "BAG " + std::to_string(inventory_.bag.size()) + "/" + std::to_string(Inventory::kMaxBagSlots),
                   kInkCrimson);
        // Page < P > buttons
        r.drawRect(R(318.0f, 28.0f, 18.0f, 14.0f), {44, 32, 22, 235});
        r.drawText(ox + 324.0f * uiScale, oy + 31.0f * uiScale, 1, "<", kInkLight);
        r.drawText(ox + 339.0f * uiScale, oy + 31.0f * uiScale, 1,
                   std::to_string(bagPage + 1) + "/3", kInkDark);
        r.drawRect(R(362.0f, 28.0f, 18.0f, 14.0f), {44, 32, 22, 235});
        r.drawText(ox + 368.0f * uiScale, oy + 31.0f * uiScale, 1, ">", kInkLight);

        const int bagStart = bagPage * 16;
        for (int b = 0; b < 16; ++b) {
            const int bagIdx = bagStart + b;
            const PauseUiRect br = pauseBagCellRect(b);
            const bool sel = (pauseDetailOpen_ && bagIdx == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              RP(br), false, {255, 255, 255, 255});
            }
            if (bagIdx < static_cast<int>(inventory_.bag.size())) {
                const auto& st = inventory_.bag[static_cast<size_t>(bagIdx)];
                const int eslot = db_.itemEquipSlot(st.itemId);
                const bool locked = (eslot >= 0 && !db_.canEquipItem(st.itemId, m.level, m.classId, nullptr));
                drawItemIconScaled(r, st.itemId, R(br.x + 4.0f, br.y + 2.0f, 28.0f, 28.0f),
                                   locked ? Color{220, 110, 110, 220} : Color{255, 255, 255, 255});
                if (st.count > 1) {
                    r.drawText(ox + (br.x + 19.0f) * uiScale, oy + (br.y + 22.0f) * uiScale, 1,
                               std::to_string(st.count), {255, 240, 140, 255});
                }
            }
            if (sel && tUi1) r.drawTexture(tUi1, {464.0f, 39.0f, 43.0f, 40.0f}, R(br.x - 3.0f, br.y - 3.0f, 43.0f, 40.0f), false, {255, 255, 255, 255});
        }

        // Rich 2-line inspection footer + clickable USE/EQ & DROP buttons
        ItemStack inspStack{};
        if (!pauseDetailOpen_) {
            inspStack = inventory_.equippedItems[ci][pauseCursor_];
            if (inspStack.itemId == 0) inspStack.itemId = inventory_.equipped[ci][pauseCursor_];
        } else if (pauseCursor_ < static_cast<int>(inventory_.bag.size())) {
            inspStack = inventory_.bag[static_cast<size_t>(pauseCursor_)];
        }
        const uint16_t inspId = inspStack.itemId;
        std::string line1 = inspId > 0 ? formatItemDisplayName(inspStack, db_) : "Empty Slot";
        static const char* kGradeTag[5] = {"", " [Magic]", " [Rare]", " [Epic]", " [Unique]"};
        if (inspId > 0 && inspStack.grade > 0 && inspStack.grade < 5) line1 += kGradeTag[inspStack.grade];
        if (inspId > 0 && inspStack.optionCount > 0) line1 += " Opt:" + std::to_string(inspStack.optionCount);

        std::string line2 = "GOLD: " + std::to_string(inventory_.gold);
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
                    if (nDef - oDef != 0) line2 += "DEF" + std::string(nDef >= oDef ? "+" : "") + std::to_string(nDef - oDef) + " ";
                    if (nMdf - oMdf != 0) line2 += "MDF" + std::string(nMdf >= oMdf ? "+" : "") + std::to_string(nMdf - oMdf);
                } else {
                    if (nMax > 0) line2 += "DMG:" + std::to_string(nMin) + "-" + std::to_string(nMax) + " ";
                    if (nDef > 0) line2 += "DEF:" + std::to_string(nDef) + " ";
                    if (nMdf > 0) line2 += "MDF:" + std::to_string(nMdf);
                }
            }
        }
        r.drawText(ox + 54.0f * uiScale, oy + 200.0f * uiScale, 1, line1.substr(0, 44), itemGradeColor(inspStack.grade, true));
        r.drawText(ox + 54.0f * uiScale, oy + 216.0f * uiScale, 1, line2.substr(0, 46), kInkDark);
        // Working action buttons inside Equip footer
        r.drawRect(R(54.0f, 232.0f, 76.0f, 18.0f), {48, 34, 24, 240});
        r.drawBorder(R(54.0f, 232.0f, 76.0f, 18.0f), 1.0f, kInkGold);
        r.drawText(ox + 64.0f * uiScale, oy + 237.0f * uiScale, 1,
                   pauseDetailOpen_ ? "USE / EQ" : "UNEQUIP", kInkLight);
        if (pauseDetailOpen_ && inspId > 0) {
            r.drawRect(R(136.0f, 232.0f, 54.0f, 18.0f), {108, 28, 24, 240});
            r.drawBorder(R(136.0f, 232.0f, 54.0f, 18.0f), 1.0f, {220, 120, 110, 255});
            r.drawText(ox + 150.0f * uiScale, oy + 237.0f * uiScale, 1, "DROP", kInkLight);
        }
        r.drawText(ox + 224.0f * uiScale, oy + 237.0f * uiScale, 1,
                   "GOLD: " + std::to_string(inventory_.gold), kInkCrimson);
    } else if (pauseTab_ == 2) {
        // SKILL (clean 2x4 icon+Lv sockets per pane — zero 7-char truncation/overflow)
        const auto& activeSkills = db_.activeSkillsForClass(static_cast<uint8_t>(m.classId));
        const auto& passiveSkills = db_.passiveSkillsForClass(static_cast<uint8_t>(m.classId));
        r.drawText(ox + 56.0f * uiScale, oy + 30.0f * uiScale, 1,
                   db_.className(m.classId) + " Skills", kInkCrimson);
        r.drawText(ox + 316.0f * uiScale, oy + 30.0f * uiScale, 1,
                   "SP: " + std::to_string(m.skillPoints), kInkCrimson);

        auto drawSkillPane = [&](int paneIdx, const std::vector<SkillInfo>& list, float baseX, const char* header) {
            const bool isPaneFocused = (pauseSkillPane_ == paneIdx);
            r.drawText(ox + baseX * uiScale, oy + 44.0f * uiScale, 1, header,
                       isPaneFocused ? kInkCrimson : kInkMuted);
            const size_t cnt = std::min<size_t>(list.size(), 8);
            for (size_t i = 0; i < cnt; ++i) {
                const PauseUiRect sr = pauseSkillSlotRect(paneIdx, static_cast<int>(i));
                const bool sel = (isPaneFocused && static_cast<int>(i) == pauseCursor_);
                const int curLv = m.skillLevel(list[i].actId);
                if (tUi2) {
                    r.drawTexture(tUi2, sel ? Rect{144.0f, 2.0f, 39.0f, 36.0f} : Rect{102.0f, 2.0f, 39.0f, 36.0f},
                                  R(sr.x, sr.y, 32.0f, 30.0f), false,
                                  curLv > 0 ? Color{255, 255, 255, 255} : Color{160, 150, 140, 200});
                    if (sel) {
                        r.drawTexture(tUi2, {102.0f, 41.0f, 48.0f, 46.0f}, R(sr.x - 3.0f, sr.y - 3.0f, 38.0f, 36.0f),
                                      false, {255, 255, 255, 255});
                    }
                }
                if (tSkill) {
                    int aidx = db_.skillAtlasIndexForAct(list[i].actId);
                    if (aidx >= 0) {
                        drawSkillIconScaled(r, aidx, R(sr.x + 2.0f, sr.y + 1.0f, 28.0f, 28.0f),
                                            curLv > 0 ? Color{255, 255, 255, 255} : Color{110, 105, 100, 180});
                    }
                }
                // Compact Lv badge + short non-overlapping tag inside sr (72px wide)
                r.drawText(ox + (sr.x + 35.0f) * uiScale, oy + (sr.y + 4.0f) * uiScale, 1,
                           "Lv." + std::to_string(curLv), curLv > 0 ? kInkCrimson : kInkMuted);
                r.drawText(ox + (sr.x + 35.0f) * uiScale, oy + (sr.y + 16.0f) * uiScale, 1,
                           "/" + std::to_string(list[i].maxLevel), kInkDark);
            }
        };

        drawSkillPane(0, activeSkills, 56.0f, "ACTIVE");
        drawSkillPane(1, passiveSkills, 226.0f, "PASSIVE");

        const auto& curList = (pauseSkillPane_ == 0) ? activeSkills : passiveSkills;
        if (pauseCursor_ < static_cast<int>(curList.size())) {
            const auto& sk = curList[pauseCursor_];
            const int curLv = m.skillLevel(sk.actId);
            const int reqLv = db_.neededLevelForSkill(sk.actId, curLv + 1);
            const std::string tag = sk.isPassive ? " [PASSIVE]" : (" MP:" + std::to_string(sk.mpCost));
            r.drawText(ox + 56.0f * uiScale, oy + 196.0f * uiScale, 1,
                       (sk.name + tag + " Req:" + std::to_string(reqLv)).substr(0, 48), kInkDark);
            const bool canLearnOrUp = (curLv == 0)
                ? (m.skillPoints > 0 && m.level >= reqLv)
                : (m.skillPoints > 0 && curLv < sk.maxLevel && m.level >= reqLv);
            const std::string btnLbl = canLearnOrUp ? (curLv == 0 ? "LEARN (1 SP)" : "UPGRADE (1 SP)")
                : (sk.isPassive ? "PASSIVE" : ("BIND SLOT " + std::to_string((pauseSubCursor_ % 6) + 1)));
            r.drawRect(R(56.0f, 214.0f, 128.0f, 20.0f), {48, 34, 24, 240});
            r.drawBorder(R(56.0f, 214.0f, 128.0f, 20.0f), 1.0f, kInkGold);
            r.drawText(ox + 64.0f * uiScale, oy + 220.0f * uiScale, 1, btnLbl, kInkLight);
        }
    } else if (pauseTab_ == 3) {
        // PARTY (TouchUIView_DrawParty with UI1/UI2 assets, [DEAD] badge & clickable AI pill)
        for (int i = 0; i < 3; ++i) {
            const float cy = 32.0f + static_cast<float>(i) * 64.0f;
            const bool sel = (!pauseMercPickerOpen_ && i == pauseCursor_);
            drawRoundRect(56.0f, cy, 326.0f, 58.0f);
            if (sel) r.drawBorder(R(56.0f, cy, 326.0f, 58.0f), 1.5f, kInkGold);
            if (!partyPresent_[i]) {
                r.drawText(ox + 120.0f * uiScale, oy + (cy + 23.0f) * uiScale, 1, "Empty Party Slot", {176, 162, 144, 255});
                continue;
            }
            const Entity& pm = party_[i];
            const bool alive = (pm.alive && pm.hp > 0);
            const RgbaImage* psheet = nullptr;
            PngiRecord prect{};
            if (sprites_.getMiniPortraitSlice(pm.portraitIdx, psheet, prect) && psheet) {
                TextureHandle pt = getSheetTex(r, *psheet);
                if (pt) {
                    r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                       static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                  R(64.0f, cy + 8.0f, 40.0f, 42.0f), false,
                                  alive ? Color{255, 255, 255, 255} : Color{120, 90, 90, 190});
                }
            }
            static const char* kAiNames[4] = {"< AI: AGGR >", "< AI: ASST >", "< AI: HEAL >", "< AI: HOLD >"};
            const std::string statusTag = !alive ? " [DEAD]" : (i == activePartyIdx_ ? " [LEADER]" : "");
            r.drawText(ox + 114.0f * uiScale, oy + (cy + 8.0f) * uiScale, 1,
                       pm.name + "  Lv." + std::to_string(pm.level) + statusTag,
                       !alive ? Color{255, 138, 122, 255} : (i == activePartyIdx_ ? kInkGold : kInkLight));
            drawGauge(114.0f, cy + 24.0f, 150.0f, static_cast<float>(pm.hp) / std::max(1, pm.stats.maxHp), 506.0f);
            drawGauge(114.0f, cy + 34.0f, 150.0f, static_cast<float>(pm.mp) / std::max(1, pm.stats.maxMp), 499.0f);
            r.drawText(ox + 114.0f * uiScale, oy + (cy + 43.0f) * uiScale, 1,
                       kAiNames[static_cast<int>(pm.aiMode) & 3], {150, 220, 245, 255});
            if (tUi2) {
                r.drawTexture(tUi2, (i == activePartyIdx_) ? Rect{186.0f, 49.0f, 102.0f, 26.0f} : Rect{186.0f, 20.0f, 102.0f, 26.0f},
                              R(276.0f, cy + 16.0f, 96.0f, 26.0f), false, {255, 255, 255, 255});
            }
            r.drawText(ox + 292.0f * uiScale, oy + (cy + 25.0f) * uiScale, 1,
                       !alive ? "FALLEN" : ((i == activePartyIdx_) ? "ACTIVE" : "LEAD (A)"),
                       {255, 245, 220, 255});
        }
        const bool wrSel = (!pauseMercPickerOpen_ && pauseCursor_ == 3);
        if (tQuest) {
            r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(56.0f, 226.0f, 326.0f, 24.0f), false,
                          wrSel ? Color{255, 240, 190, 255} : Color{210, 195, 175, 235});
        } else {
            r.drawRect(R(56.0f, 226.0f, 326.0f, 24.0f), wrSel ? Color{78, 58, 36, 235} : Color{36, 28, 22, 220});
        }
        if (wrSel) r.drawBorder(R(56.0f, 226.0f, 326.0f, 24.0f), 1.5f, kInkGold);
        r.drawText(ox + 68.0f * uiScale, oy + 234.0f * uiScale, 1,
                   "Wait Room: " + std::to_string(mercenaries_.occupiedCount()) + "/" +
                   std::to_string(MercenaryManager::kMaxReserveSlots) + "  [Manage Reserve]",
                   wrSel ? Color{255, 228, 136, 255} : kInkLight);
        if (pauseMercPickerOpen_) {
            drawRoundRect(56.0f, 32.0f, 326.0f, 218.0f);
            const int targetSlot = (pauseSubCursor_ % 2 == 0) ? 1 : 2;
            r.drawText(ox + 70.0f * uiScale, oy + 42.0f * uiScale, 1,
                       "RESERVE MERCENARIES", kInkGold);
            // Clickable Slot 2/3 toggle + Close button
            r.drawRect(R(226.0f, 38.0f, 84.0f, 18.0f), {48, 34, 24, 240});
            r.drawBorder(R(226.0f, 38.0f, 84.0f, 18.0f), 1.0f, kInkGold);
            r.drawText(ox + 234.0f * uiScale, oy + 43.0f * uiScale, 1,
                       "Slot " + std::to_string(targetSlot + 1) + " <>", kInkLight);
            r.drawRect(R(316.0f, 38.0f, 52.0f, 18.0f), {98, 32, 28, 240});
            r.drawBorder(R(316.0f, 38.0f, 52.0f, 18.0f), 1.0f, {220, 120, 110, 255});
            r.drawText(ox + 325.0f * uiScale, oy + 43.0f * uiScale, 1, "CLOSE", kInkLight);

            const auto& rslots = mercenaries_.reserveSlots();
            std::vector<int> occIdx;
            for (int ri = 0; ri < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++ri) {
                if (rslots[static_cast<size_t>(ri)].occupied) occIdx.push_back(ri);
            }
            if (occIdx.empty()) {
                r.drawText(ox + 82.0f * uiScale, oy + 120.0f * uiScale, 1, "No mercenaries in Wait Room.", kInkLight);
                r.drawText(ox + 82.0f * uiScale, oy + 136.0f * uiScale, 1, "Use a Mercenary Seal from Bag.", {196, 181, 155, 255});
            } else {
                const int start = std::max(0, pauseMercCursor_ - 3);
                const int end = std::min(static_cast<int>(occIdx.size()), start + 5);
                for (int row = start; row < end; ++row) {
                    const int ri = occIdx[static_cast<size_t>(row)];
                    const auto& rm = rslots[static_cast<size_t>(ri)];
                    const float ry = 62.0f + static_cast<float>(row - start) * 32.0f;
                    const bool sel = (row == pauseMercCursor_);
                    if (sel && tQuest) {
                        r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(68.0f, ry, 302.0f, 28.0f), false, {255, 240, 195, 255});
                    } else {
                        r.drawRect(R(68.0f, ry, 302.0f, 28.0f), {32, 24, 19, 225});
                    }
                    r.drawBorder(R(68.0f, ry, 302.0f, 28.0f), 1.0f, sel ? kInkGold : Color{118, 96, 72, 180});
                    const RgbaImage* psheet = nullptr;
                    PngiRecord prect{};
                    if (sprites_.getMiniPortraitSlice(rm.entity.portraitIdx, psheet, prect) && psheet) {
                        TextureHandle pt = getSheetTex(r, *psheet);
                        if (pt) {
                            r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                               static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                          R(72.0f, ry + 2.0f, 22.0f, 24.0f), false, {255, 255, 255, 255});
                        }
                    }
                    std::string nm = rm.entity.name.substr(0, 14) + " Lv." + std::to_string(rm.entity.level) +
                                     " " + db_.className(rm.entity.classId).substr(0, 9);
                    if (rm.blessed) nm += " [B]";
                    r.drawText(ox + 100.0f * uiScale, oy + (ry + 9.0f) * uiScale, 1, nm,
                               sel ? Color{255, 228, 136, 255} : kInkLight);
                }
            }
            r.drawText(ox + 70.0f * uiScale, oy + 228.0f * uiScale, 1, "A: SWAP  L/R: SLOT  B: CLOSE", {196, 181, 155, 255});
        }
    } else if (pauseTab_ == 4) {
        // QUEST (dark backing under translucent Quest.png detail popup + scroll buttons + rewards)
        drawRoundRect(52.0f, 30.0f, 338.0f, 216.0f);
        r.drawText(ox + 68.0f * uiScale, oy + 34.0f * uiScale, 1,
                   "ACTIVE (" + std::to_string(quests_.active.size()) + ")",
                   !pauseQuestShowCompleted_ ? kInkGold : Color{180, 168, 150, 255});
        r.drawText(ox + 188.0f * uiScale, oy + 34.0f * uiScale, 1,
                   "COMPLETED (" + std::to_string(quests_.completed.size()) + ") [L/R]",
                   pauseQuestShowCompleted_ ? kInkGold : Color{180, 168, 150, 255});
        auto drawQuestDetailBox = [&](const QuestMetaInfo& meta, const std::vector<std::string>& objLines, bool isComp) {
            r.drawRect(R(62.0f, 32.0f, 318.0f, 212.0f), {34, 24, 16, 232});
            if (tQuest) r.drawTexture(tQuest, {173.0f, 168.0f, 332.0f, 266.0f}, R(62.0f, 32.0f, 318.0f, 212.0f), false, {255, 255, 255, 200});
            r.drawText(ox + 78.0f * uiScale, oy + 44.0f * uiScale, 1, meta.title.substr(0, 36), kInkGold);
            float yCursor = 62.0f;
            if (isComp) {
                r.drawText(ox + 78.0f * uiScale, oy + yCursor * uiScale, 1, "[COMPLETED]", {120, 235, 145, 255});
                yCursor += 16.0f;
            } else {
                for (const auto& ol : objLines) {
                    r.drawText(ox + 78.0f * uiScale, oy + yCursor * uiScale, 1, ol, kInkLight);
                    yCursor += 13.0f;
                }
            }
            const QuestRewardInfo rw = db_.questRewards(meta.questId);
            r.drawText(ox + 78.0f * uiScale, oy + yCursor * uiScale, 1,
                       "Reward: " + std::to_string(rw.gold) + "G  " + std::to_string(rw.exp) + " EXP",
                       {240, 208, 128, 255});
            const float clipTop = yCursor + 15.0f;
            const float clipH = 200.0f - clipTop;
            auto qlines = wrapDialogLines(meta.summary, 42, 16);
            r.setClip(R(76.0f, clipTop, 268.0f, clipH));
            for (size_t li = static_cast<size_t>(pauseQuestScroll_); li < qlines.size(); ++li) {
                float ly = clipTop + 3.0f + static_cast<float>(li - static_cast<size_t>(pauseQuestScroll_)) * 12.0f;
                if (ly > 196.0f) break;
                r.drawText(ox + 78.0f * uiScale, oy + ly * uiScale, 1, qlines[li], kInkLight);
            }
            r.clearClip();
            // Touch scroll arrows
            r.drawRect(R(348.0f, 108.0f, 20.0f, 22.0f), {48, 34, 24, 235});
            r.drawBorder(R(348.0f, 108.0f, 20.0f, 22.0f), 1.0f, kInkGold);
            r.drawText(ox + 355.0f * uiScale, oy + 115.0f * uiScale, 1, "^", kInkLight);
            r.drawRect(R(348.0f, 168.0f, 20.0f, 22.0f), {48, 34, 24, 235});
            r.drawBorder(R(348.0f, 168.0f, 20.0f, 22.0f), 1.0f, kInkGold);
            r.drawText(ox + 355.0f * uiScale, oy + 175.0f * uiScale, 1, "v", kInkLight);
            if (tUi2) r.drawTexture(tUi2, {186.0f, 20.0f, 102.0f, 26.0f}, R(210.0f, 210.0f, 72.0f, 24.0f), false, {255, 255, 255, 255});
            r.drawText(ox + 238.0f * uiScale, oy + 217.0f * uiScale, 1, "OK", {255, 245, 220, 255});
        };
        if (!pauseQuestShowCompleted_) {
            if (quests_.active.empty()) {
                r.drawText(ox + 150.0f * uiScale, oy + 128.0f * uiScale, 1, "No active quests.", kInkLight);
            } else {
                const int qStart = std::max(0, pauseCursor_ - 5);
                const size_t qEnd = std::min(quests_.active.size(), static_cast<size_t>(qStart) + 6u);
                for (size_t i = static_cast<size_t>(qStart); i < qEnd; ++i) {
                    const auto& q = quests_.active[i];
                    QuestMetaInfo meta = db_.questMeta(q.questId);
                    const float qy = 52.0f + static_cast<float>(i - static_cast<size_t>(qStart)) * 28.0f;
                    const bool sel = (static_cast<int>(i) == pauseCursor_);
                    if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(58.0f, qy - 4.0f, 326.0f, 26.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 68.0f * uiScale, oy + (qy + 4.0f) * uiScale, 1,
                               meta.title.substr(0, 34) + (q.complete ? " [DONE]" : ""),
                               q.complete ? Color{120, 235, 145, 255} : kInkLight);
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(quests_.active.size())) {
                    const auto& q = quests_.active[pauseCursor_];
                    QuestMetaInfo meta = db_.questMeta(q.questId);
                    std::vector<std::string> objs;
                    for (size_t oi = 0; oi < std::min<size_t>(meta.objectives.size(), 3); ++oi) {
                        const auto& obj = meta.objectives[oi];
                        std::string nm = (meta.completeType == 4) ? db_.monsterName(obj.targetId) : db_.itemName(obj.targetId);
                        if (nm.empty()) nm = meta.title;
                        uint16_t cur = (meta.completeType == 4) ? q.objProgress[oi] : static_cast<uint16_t>(inventory_.itemCount(obj.targetId));
                        objs.push_back(nm.substr(0, 24) + " " + std::to_string(cur) + "/" + std::to_string(std::max<int>(1, obj.requiredCount)));
                    }
                    drawQuestDetailBox(meta, objs, false);
                }
            }
        } else {
            completedQuestScratch_.assign(quests_.completed.begin(), quests_.completed.end());
            std::sort(completedQuestScratch_.begin(), completedQuestScratch_.end());
            const auto& comp = completedQuestScratch_;
            if (comp.empty()) {
                r.drawText(ox + 138.0f * uiScale, oy + 128.0f * uiScale, 1, "No completed quests.", kInkLight);
            } else {
                const int qStart = std::max(0, pauseCursor_ - 5);
                const size_t qEnd = std::min(comp.size(), static_cast<size_t>(qStart) + 6u);
                for (size_t i = static_cast<size_t>(qStart); i < qEnd; ++i) {
                    QuestMetaInfo meta = db_.questMeta(comp[i]);
                    const float qy = 52.0f + static_cast<float>(i - static_cast<size_t>(qStart)) * 28.0f;
                    const bool sel = (static_cast<int>(i) == pauseCursor_);
                    if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(58.0f, qy - 4.0f, 326.0f, 26.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 68.0f * uiScale, oy + (qy + 4.0f) * uiScale, 1,
                               meta.title.substr(0, 30) + " [DONE]", {120, 235, 145, 255});
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(comp.size())) {
                    QuestMetaInfo meta = db_.questMeta(comp[pauseCursor_]);
                    drawQuestDetailBox(meta, {}, true);
                }
            }
        }
    } else {
        // SYSTEM (with < Slot N > touch switcher + slot summary preview)
        drawRoundRect(52.0f, 30.0f, 338.0f, 216.0f);
        const std::string slotNum = std::to_string(pauseSaveSlot_ + 1);
        const SaveSlotSummary& sum = saveSlotSummaries_[static_cast<size_t>(std::clamp(pauseSaveSlot_, 0, 3))];
        const std::string sumLabel = sum.exists
            ? ("Lv." + std::to_string(sum.heroLevel) + " " + db_.mapName(static_cast<uint16_t>(sum.mapId)).substr(0, 12))
            : "Empty";
        const std::string sysItems[8] = {
            "Save (Slot " + slotNum + ": " + sumLabel + ")",
            "Load (Slot " + slotNum + ": " + sumLabel + ")",
            (gameSpeed_ == 1) ? "Game Speed: 1x" : (gameSpeed_ == 2 ? "Game Speed: 2x" : "Game Speed: 3x"),
            "Display: Cycle Preset",
            (languageId_ == 0) ? "Language: English" : "Language: Francais",
            audioMuted_ ? "Audio: OFF" : "Audio: ON",
            "Help Guide",
            "Return to Title",
        };
        for (int s = 0; s < 8; ++s) {
            const PauseUiRect sr = pauseSysRowRect(s);
            const bool sel = (s == pauseCursor_);
            if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, RP(sr), false, {255, 255, 255, 255});
            r.drawText(ox + (sr.x + 14.0f) * uiScale, oy + (sr.y + 5.0f) * uiScale, 1,
                       sysItems[s].substr(0, 38), sel ? kInkGold : kInkLight);
            if (s == 0 || s == 1) {
                r.drawRect(R(324.0f, sr.y + 2.0f, 22.0f, 16.0f), {48, 34, 24, 235});
                r.drawText(ox + 332.0f * uiScale, oy + (sr.y + 6.0f) * uiScale, 1, "<", kInkLight);
                r.drawRect(R(352.0f, sr.y + 2.0f, 22.0f, 16.0f), {48, 34, 24, 235});
                r.drawText(ox + 360.0f * uiScale, oy + (sr.y + 6.0f) * uiScale, 1, ">", kInkLight);
            }
        }
        r.drawText(ox + 68.0f * uiScale, oy + 220.0f * uiScale, 1, "A: OK  L1/R1: TAB  L2: CHAR  B: BACK", {215, 205, 190, 255});
    }
}

bool GameApp::saveSlot(int slot0to3) {
    NativeSaveState st;
    st.mapId = map_.mapId();
    st.heroX = party_[activePartyIdx_].pos.x;
    st.heroY = party_[activePartyIdx_].pos.y;
    st.gold = inventory_.gold;
    st.shortcutPage = shortcutPage_;
    st.activePartyIdx = activePartyIdx_;
    st.party = party_;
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
    bool ok = NativeSave::saveAtomic(slotPath(slot0to3), st);
    // Also export 1:1 encrypted save%d.dat for original-binary interoperability
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    NativeSave::saveOriginalSaveDat(legacy, st, static_cast<uint8_t>(std::clamp(slot0to3, 0, 3)));
    refreshSaveSlotSummaries();
    return ok;
}

bool GameApp::loadSlot(int slot0to3) {
    NativeSaveState st;
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    if (!NativeSave::load(slotPath(slot0to3), st) && !NativeSave::loadOriginalSaveDat(legacy, st)) return false;
    map_.loadMap(resDir_, st.mapId, db_, audioMuted_ ? nullptr : audio_);
    party_ = st.party;
    partyPresent_ = st.partyPresent;
    inventory_ = st.inventory;
    shortcutPage_ = st.shortcutPage;
    activePartyIdx_ = std::clamp(st.activePartyIdx, 0, 2);
    if (!partyPresent_[activePartyIdx_]) activePartyIdx_ = 0;
    quests_.active = st.quests;
    quests_.completed.clear();
    for (uint16_t q : st.completedQuests) quests_.completed.insert(q);
    events_.reset();
    for (uint16_t f : st.storyFlags) events_.flags.insert(f);
    for (uint16_t ev : st.completedEvents) events_.completedEvents.insert(ev);
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
    persistentNpcs_ = st.persistentNpcs;
    hiddenMapActors_.clear();
    defeatedEventMonsters_.clear();
    npcs_.clear();
    monsters_.clear();
    clearCombatPools();
    groundLoot_.clearAll();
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
    prologueBlockActive_ = false;
    hasSavedMainHero_ = false;
    resetOutOfCombatTimer();
    savedMainHero_ = Entity{};
    cameraOverrideActive_ = false;
    mapEffectMode_ = 0;
    fadeAlpha_ = 0.0f;
    fadeTarget_ = 0.0f;
    party_[activePartyIdx_].pos = map_.collision().findNearestWalkable({st.heroX, st.heroY});
    party_[activePartyIdx_].prevPos = party_[activePartyIdx_].pos;
    for (int i = 0; i < 3; ++i) {
        if (i != activePartyIdx_ && partyPresent_[i]) {
            party_[i].pos = party_[activePartyIdx_].pos;
            party_[i].prevPos = party_[i].pos;
        }
    }
    recomputePartyStats();
    populateMapEntities(map_.mapId());
    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
    mode_ = AppMode::Gameplay;
    return true;
}

bool GameApp::deleteSlot(int slot0to3) {
    std::error_code ec;
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    bool a = std::filesystem::remove(slotPath(slot0to3), ec);
    bool b = std::filesystem::remove(legacy, ec);
    refreshSaveSlotSummaries();
    return a || b;
}

FocusOverlayRect GameApp::getTopCursorOverlay() const {
    FocusOverlayRect fo{};
    const float vw = static_cast<float>(vp_.logicalW);
    const float vh = static_cast<float>(vp_.logicalH);
    if (mode_ == AppMode::Title) {
        const float sc = vh / 320.0f;
        if (titleSavePickerOpen_) {
            const float pw = std::round(260.0f * sc);
            const float ph = std::round(170.0f * sc);
            const float px = std::floor((vw - pw) * 0.5f);
            const float py = std::floor((vh - ph) * 0.5f);
            const float sy = py + (36.0f + static_cast<float>(titleSaveSlot_) * 26.0f) * sc - 3.0f;
            return {true, px + pw * 0.5f, sy + 10.0f * sc, pw - 32.0f * sc, 20.0f * sc};
        }
        const float btnW = std::round(210.0f * sc);
        const float btnH = std::round(46.0f * sc);
        const float btnY = std::floor((200.0f + static_cast<float>(titleCursor_) * 52.0f) * sc);
        return {true, vw * 0.5f, btnY + btnH * 0.5f, btnW, btnH};
    }
    if (mode_ == AppMode::ClassSelect) {
        const float uiSc = vh / 320.0f;
        const float logW = vw / uiSc;
        const float slotStep = (logW - 36.0f) / 6.0f;
        const float bx = 18.0f + static_cast<float>(selectedClassId_) * slotStep + (slotStep - 52.0f) * 0.5f;
        return {true, (bx + 26.0f) * uiSc, (244.0f + 25.0f) * uiSc, 52.0f * uiSc, 50.0f * uiSc};
    }
    if (mode_ == AppMode::Cutscene && !events_.choices.empty()) {
        size_t maxLen = 18;
        for (const auto& c : events_.choices) maxLen = std::max(maxLen, c.size());
        const float cw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 32.0f, 160.0f, vw - 32.0f));
        const float ch = std::floor(18.0f * static_cast<float>(events_.choices.size()) + 18.0f);
        const float cx = std::floor((vw - cw) * 0.5f);
        const float cy = std::floor((vh - ch) * 0.45f);
        const float iy = cy + 9.0f + static_cast<float>(events_.selectedChoiceIdx) * 18.0f;
        return {true, cx + cw * 0.5f, iy + 6.0f, cw - 12.0f, 16.0f};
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
    if (pauseTab_ == 0) {
        return makeF(pauseStatRowRect(pauseCursor_));
    }
    if (pauseTab_ == 1) {
        if (!pauseDetailOpen_) {
            return makeF(pauseEquipSlotRect(pauseCursor_));
        }
        const int bagPage = std::clamp(pauseCursor_ / 16, 0, 2);
        const int localIdx = std::clamp(pauseCursor_ - bagPage * 16, 0, 15);
        return makeF(pauseBagCellRect(localIdx));
    }
    if (pauseTab_ == 2) {
        return makeF(pauseSkillSlotRect(pauseSkillPane_, std::clamp(pauseCursor_, 0, 7)));
    }
    if (pauseTab_ == 3) {
        if (pauseMercPickerOpen_) {
            const int start = std::max(0, pauseMercCursor_ - 3);
            const int row = std::clamp(pauseMercCursor_ - start, 0, 4);
            return makeF({68.0f, 62.0f + static_cast<float>(row) * 32.0f, 302.0f, 28.0f});
        }
        if (pauseCursor_ == 3) return makeF({56.0f, 226.0f, 326.0f, 24.0f});
        return makeF({56.0f, 32.0f + static_cast<float>(pauseCursor_) * 64.0f, 326.0f, 58.0f});
    }
    if (pauseTab_ == 4) {
        if (pauseDetailOpen_) return makeF({210.0f, 210.0f, 72.0f, 24.0f});
        const size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
        if (qCount == 0) return fo;
        const int qStart = std::max(0, pauseCursor_ - 5);
        const float qy = 52.0f + static_cast<float>(pauseCursor_ - qStart) * 28.0f;
        return makeF({58.0f, qy - 4.0f, 326.0f, 26.0f});
    }
    return makeF(pauseSysRowRect(std::clamp(pauseCursor_, 0, 7)));
}

void GameApp::setWorldMapFocus(int nodeId) {
    const int nCnt = static_cast<int>(db_.worldMapNodeCount());
    if (nCnt <= 0) { worldMapFocusNode_ = 0; return; }
    worldMapFocusNode_ = std::clamp(nodeId, 0, nCnt - 1);
}

bool GameApp::triggerWorldMapWarp() {
    const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
    if (node.targetMapId >= 0 && isMapVisited(node.targetMapId) && !prologueBlockActive_ && !eventCombatActive_) {
        if (map_.loadMap(resDir_, node.targetMapId, db_, audioMuted_ ? nullptr : audio_)) {
            if (node.targetMapId < 256) worldMapVisited_[static_cast<size_t>(node.targetMapId)] = 1;
            portalCooldownSec_ = 1.5f;
            groundLoot_.clearMapDrops();
            npcs_.clear();
            monsters_.clear();
            clearCombatPools();
            eventCombatActive_ = false;
            quests_.onEnterMap(node.targetMapId, db_);
            Vec2 destPx = map_.collision().findNearestWalkable(party_[activePartyIdx_].pos);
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
            mode_ = AppMode::Gameplay;
            return true;
        }
    } else {
        eventTipToast_ = (prologueBlockActive_ || eventCombatActive_) ? "Locked during story event" : "Area not yet visited";
        eventTipTimer_ = 1.5f;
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
        if (ok) quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
    } else if (shop_.tabMode() == 1) {
        ok = shop_.sellBagIndex(shop_.cursor(), inventory_, db_);
        if (ok) {
            shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
        }
    } else {
        ok = shop_.repairBagIndex(shop_.cursor(), inventory_, db_);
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
    if (ok) quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
    if (!mixture_.statusMessage().empty()) {
        eventTipToast_ = mixture_.statusMessage();
        eventTipTimer_ = 1.8f;
    }
    return ok;
}

void GameApp::closeActiveOverlayMode() {
    if (mode_ == AppMode::Shop) { shop_.close(); mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::Mixture) { mixture_.close(); mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::WorldMap) { mode_ = AppMode::Gameplay; }
    else if (mode_ == AppMode::PauseMenu) {
        pauseMercPickerOpen_ = false;
        pauseDetailOpen_ = false;
        mode_ = AppMode::Gameplay;
    }
}

void GameApp::onCutsceneEnded(float portalGraceSec) {
    snapCutsceneActorsToTargets();
    cameraOverrideActive_ = false;
    fadeTarget_ = 0.0f;
    portalCooldownSec_ = portalGraceSec;
    mode_ = AppMode::Gameplay;
    populateMapEntities(map_.mapId());
    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
}

void GameApp::advanceCutsceneDialog() {
    if (mode_ != AppMode::Cutscene) return;
    snapCutsceneActorsToTargets();
    auto cb = makeEventCallbacks();
    events_.advanceDialog(db_, cb);
    if (!events_.active) onCutsceneEnded(1.0f);
}

void GameApp::skipCutscene() {
    if (mode_ != AppMode::Cutscene) return;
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
    fonts_.loadLanguage(resDir_, langId);
    monsterInfoCache_.clear();
    cachedNpcBadgeStateHash_ = 0;
    cachedNpcQuestBadge_.clear();
}

bool GameApp::handleScreenTouch(float lx, float ly, int action) {
    if (action != 0) return false;
    const float vw = static_cast<float>(vp_.logicalW);
    const float vh = static_cast<float>(vp_.logicalH);

    if (mode_ == AppMode::Title) {
        const float sc = vh / 320.0f;
        if (titleSavePickerOpen_) {
            const float pw = std::round(316.0f * sc);
            const float ph = std::round(182.0f * sc);
            const float px = std::floor((vw - pw) * 0.5f);
            const float py = std::floor((vh - ph) * 0.5f);
            if (!Rect{px, py, pw, ph}.contains(lx, ly)) {
                titleSavePickerOpen_ = false;
                return true;
            }
            for (int s = 0; s < 4; ++s) {
                const float sy = py + (34.0f + static_cast<float>(s) * 30.0f) * sc - 3.0f;
                if (Rect{px + 14.0f * sc, sy, pw - 28.0f * sc, 25.0f * sc}.contains(lx, ly)) {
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
        const float btnW = std::round(210.0f * sc);
        const float btnH = std::round(46.0f * sc);
        const float btnX = std::floor((vw - btnW) * 0.5f);
        for (int b = 0; b < 2; ++b) {
            const float btnY = std::floor((200.0f + static_cast<float>(b) * 52.0f) * sc);
            if (Rect{btnX, btnY, btnW, btnH}.contains(lx, ly)) {
                titleCursor_ = b;
                if (b == 1 && anySaveExists()) {
                    titleSavePickerOpen_ = true;
                    titleSaveSlot_ = 0;
                    for (int i = 0; i < 4; ++i) {
                        if (slotExists(i)) { titleSaveSlot_ = i; break; }
                    }
                } else {
                    selectedClassId_ = 0;
                    mode_ = AppMode::ClassSelect;
                }
                return true;
            }
        }
        return false;
    }

    if (mode_ == AppMode::ClassSelect) {
        const float uiSc = vh / 320.0f;
        const float logW = vw / uiSc;
        const float cxMid = logW * 0.5f;
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {x * uiSc, y * uiSc, w * uiSc, h * uiSc};
        };
        if (R(logW - 46.0f, 4.0f, 42.0f, 40.0f).contains(lx, ly)) {
            titleSavePickerOpen_ = false;
            mode_ = AppMode::Title;
            return true;
        }
        if (R(cxMid - 38.0f, 196.0f, 76.0f, 22.0f).contains(lx, ly)) {
            startNewGame(selectedClassId_);
            return true;
        }
        const float slotStep = (logW - 36.0f) / 6.0f;
        for (int i = 0; i < 6; ++i) {
            const float bx = 18.0f + static_cast<float>(i) * slotStep + (slotStep - 52.0f) * 0.5f;
            if (R(bx, 244.0f, 52.0f, 50.0f).contains(lx, ly)) {
                selectClass(i);
                return true;
            }
        }
        return false;
    }

    if (mode_ == AppMode::Cutscene) {
        if (events_.waitingForTimer) {
            snapCutsceneActorsToTargets();
            auto cb = makeEventCallbacks();
            events_.resumeAfterWait(db_, cb);
            if (!events_.active) onCutsceneEnded(0.8f);
            return true;
        }
        if (!events_.choices.empty()) {
            size_t maxLen = 18;
            for (const auto& c : events_.choices) maxLen = std::max(maxLen, c.size());
            const float cw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 32.0f, 160.0f, vw - 32.0f));
            const float ch = std::floor(18.0f * static_cast<float>(events_.choices.size()) + 18.0f);
            const float cx = std::floor((vw - cw) * 0.5f);
            const float cy = std::floor((vh - ch) * 0.45f);
            for (size_t i = 0; i < events_.choices.size(); ++i) {
                const float iy = cy + 9.0f + static_cast<float>(i) * 18.0f - 2.0f;
                if (Rect{cx + 6.0f, iy, cw - 12.0f, 16.0f}.contains(lx, ly)) {
                    events_.selectedChoiceIdx = static_cast<int>(i);
                    auto cb = makeEventCallbacks();
                    events_.selectChoice(events_.selectedChoiceIdx, db_, cb);
                    if (!events_.active) onCutsceneEnded(0.8f);
                    return true;
                }
            }
            return true;
        }
        advanceCutsceneDialog();
        return true;
    }

    if (mode_ == AppMode::WorldMap) {
        if (Rect{vw - 72.0f, vh - 21.0f, 64.0f, 18.0f}.contains(lx, ly)) {
            mode_ = AppMode::Gameplay;
            return true;
        }
        if (Rect{vw - 148.0f, vh - 21.0f, 70.0f, 18.0f}.contains(lx, ly)) {
            const WorldMapNodeInfo node = db_.worldMapNode(static_cast<uint8_t>(worldMapFocusNode_));
            if (node.targetMapId >= 0 && isMapVisited(node.targetMapId) && !prologueBlockActive_ && !eventCombatActive_) {
                if (map_.loadMap(resDir_, node.targetMapId, db_, audioMuted_ ? nullptr : audio_)) {
                    if (node.targetMapId < 256) worldMapVisited_[static_cast<size_t>(node.targetMapId)] = 1;
                    portalCooldownSec_ = 1.5f;
                    groundLoot_.clearMapDrops();
                    npcs_.clear();
                    monsters_.clear();
                    clearCombatPools();
                    eventCombatActive_ = false;
                    quests_.onEnterMap(node.targetMapId, db_);
                    Vec2 destPx = map_.collision().findNearestWalkable(party_[activePartyIdx_].pos);
                    for (int i = 0; i < 3; ++i) {
                        if (!partyPresent_[i]) continue;
                        party_[i].pos = destPx;
                        party_[i].prevPos = destPx;
                        party_[i].state = CharState::Idle;
                        party_[i].hasCutsceneMove = false;
                        party_[i].isMoving = false;
                    }
                    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
                    populateMapEntities(node.targetMapId);
                    mode_ = AppMode::Gameplay;
                }
            } else {
                eventTipToast_ = (prologueBlockActive_ || eventCombatActive_) ? "Locked during story event" : "Area not yet visited";
                eventTipTimer_ = 1.5f;
            }
            return true;
        }
        if (sprites_.worldMap().valid()) {
            const float mw = static_cast<float>(sprites_.worldMap().width);
            const float mh = static_cast<float>(sprites_.worldMap().height);
            const float sc = std::min((vw - 24.0f) / std::max(1.0f, mw), (vh - 54.0f) / std::max(1.0f, mh));
            const float dw = std::round(mw * sc);
            const float dh = std::round(mh * sc);
            const float dx = std::floor((vw - dw) * 0.5f);
            const float dy = std::floor(24.0f + (vh - 50.0f - dh) * 0.5f);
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
        if (R(372.0f, 267.0f, 58.0f, 19.0f).contains(lx, ly) || !R(36.0f, 20.0f, 408.0f, 280.0f).contains(lx, ly)) {
            shop_.close();
            mode_ = AppMode::Gameplay;
            return true;
        }
        const bool isStor = shop_.isStorageMode();
        const int tabCount = isStor ? 2 : 3;
        const float tabW = isStor ? 184.0f : 122.0f;
        for (int t = 0; t < tabCount; ++t) {
            const float tx = 50.0f + static_cast<float>(t) * (tabW + 6.0f);
            if (R(tx, 46.0f, tabW, 18.0f).contains(lx, ly)) {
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
                if (shop_.cursor() == i) {
                    if (isStor) {
                        if (tab == 0) inventory_.depositToStorage(i);
                        else inventory_.withdrawFromStorage(i);
                    } else if (tab == 0) {
                        if (shop_.buySelected(inventory_, db_, rngSeed_)) {
                            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                        }
                    } else if (tab == 1) {
                        if (shop_.sellBagIndex(i, inventory_, db_)) {
                            quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                        }
                    } else {
                        shop_.repairBagIndex(i, inventory_, db_);
                    }
                    if (!shop_.statusMessage().empty()) {
                        eventTipToast_ = shop_.statusMessage();
                        eventTipTimer_ = 1.6f;
                    }
                } else {
                    shop_.setCursor(i, total);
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
                quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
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
        const float uiScale = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * uiScale) * 0.5f);
        const float oy = std::floor((vh - 320.0f * uiScale) * 0.5f);
        auto R = [&](float x, float y, float w, float h) -> Rect {
            return {ox + x * uiScale, oy + y * uiScale, w * uiScale, h * uiScale};
        };
        auto RP = [&](const PauseUiRect& pr) -> Rect {
            return R(pr.x, pr.y, pr.w, pr.h);
        };
        if (RP(pauseCloseBtn()).contains(lx, ly)) {
            pauseMercPickerOpen_ = false;
            pauseDetailOpen_ = false;
            mode_ = AppMode::Gameplay;
            playSfxById(1);
            return true;
        }
        for (int t = 0; t < 6; ++t) {
            if (RP(pauseTabHitRect(t)).contains(lx, ly)) {
                setPauseTab(t);
                playSfxById(0);
                return true;
            }
        }
        for (int i = 0; i < 3; ++i) {
            const PauseUiRect tr = pausePartyTabRect(i);
            if (partyPresent_[i] && R(tr.x + 12.0f, tr.y + 8.0f, 52.0f, 62.0f).contains(lx, ly)) {
                menuCharIdx_ = i;
                playSfxById(0);
                return true;
            }
        }
        const int ci = (menuCharIdx_ >= 0 && menuCharIdx_ < 3 && partyPresent_[menuCharIdx_]) ? menuCharIdx_ : activePartyIdx_;
        if (pauseTab_ == 0) {
            for (int s = 0; s < 5; ++s) {
                if (RP(pauseStatPlusRect(s)).contains(lx, ly)) {
                    pauseCursor_ = s;
                    Entity& m = party_[ci];
                    if (m.statPoints > 0) {
                        if (s == 0) m.baseStats.str += 1;
                        else if (s == 1) m.baseStats.dex += 1;
                        else if (s == 2) m.baseStats.vit += 1;
                        else if (s == 3) m.baseStats.intel += 1;
                        else m.baseStats.men += 1;
                        m.statPoints -= 1;
                        recomputePartyStats();
                        playSfxById(1);
                    }
                    return true;
                }
                if (RP(pauseStatRowRect(s)).contains(lx, ly)) {
                    pauseCursor_ = s;
                    playSfxById(0);
                    return true;
                }
            }
        } else if (pauseTab_ == 1) {
            // Bag page < / > arrows
            if (R(314.0f, 24.0f, 24.0f, 20.0f).contains(lx, ly)) {
                pauseBagPage_ = (pauseBagPage_ + 2) % 3;
                if (pauseDetailOpen_) pauseCursor_ = std::clamp(pauseBagPage_ * 16, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                playSfxById(0);
                return true;
            }
            if (R(358.0f, 24.0f, 24.0f, 20.0f).contains(lx, ly)) {
                pauseBagPage_ = (pauseBagPage_ + 1) % 3;
                if (pauseDetailOpen_) pauseCursor_ = std::clamp(pauseBagPage_ * 16, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                playSfxById(0);
                return true;
            }
            // Footer action buttons
            if (R(54.0f, 232.0f, 76.0f, 18.0f).contains(lx, ly)) {
                if (pauseDetailOpen_) {
                    if (useOrEquipBagIndexForChar(pauseCursor_, ci)) {
                        pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                    }
                } else if (inventory_.equipped[ci][pauseCursor_] > 0) {
                    inventory_.unequipSlot(ci, pauseCursor_);
                    recomputePartyStats();
                    playSfxById(12);
                }
                return true;
            }
            if (pauseDetailOpen_ && R(136.0f, 232.0f, 54.0f, 18.0f).contains(lx, ly)) {
                if (discardBagIndex(pauseCursor_)) {
                    pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                }
                return true;
            }
            for (int s = 0; s < 8; ++s) {
                if (RP(pauseEquipSlotRect(s)).contains(lx, ly)) {
                    if (!pauseDetailOpen_ && pauseCursor_ == s && inventory_.equipped[ci][s] > 0) {
                        inventory_.unequipSlot(ci, s);
                        recomputePartyStats();
                        playSfxById(12);
                    } else {
                        pauseDetailOpen_ = false;
                        pauseCursor_ = s;
                        playSfxById(0);
                    }
                    return true;
                }
            }
            const int bagPage = pauseDetailOpen_ ? std::clamp(pauseCursor_ / 16, 0, 2) : std::clamp(pauseBagPage_, 0, 2);
            const int bagStart = bagPage * 16;
            for (int b = 0; b < 16; ++b) {
                const int bagIdx = bagStart + b;
                if (RP(pauseBagCellRect(b)).contains(lx, ly)) {
                    if (bagIdx < static_cast<int>(inventory_.bag.size())) {
                        if (pauseDetailOpen_ && pauseCursor_ == bagIdx) {
                            if (useOrEquipBagIndexForChar(bagIdx, ci)) {
                                pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(inventory_.bag.size()) - 1));
                            }
                        } else {
                            pauseDetailOpen_ = true;
                            pauseCursor_ = bagIdx;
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
            // Action button (LEARN / UPGRADE / BIND)
            if (R(56.0f, 214.0f, 128.0f, 20.0f).contains(lx, ly)) {
                const auto& curList = (pauseSkillPane_ == 0) ? activeSkills : passiveSkills;
                if (pauseCursor_ < static_cast<int>(curList.size())) {
                    const auto& sk = curList[static_cast<size_t>(pauseCursor_)];
                    const int curLv = party_[ci].skillLevel(sk.actId);
                    const int reqLv = db_.neededLevelForSkill(sk.actId, curLv + 1);
                    if (curLv == 0 || (party_[ci].skillPoints > 0 && curLv < sk.maxLevel && party_[ci].level >= reqLv)) {
                        if (learnOrUpgradeSkill(ci, sk.actId)) playSfxById(16);
                        else playSfxById(2);
                    } else if (!sk.isPassive) {
                        const int bindSlot = pauseSubCursor_ % 6;
                        assignSkillToShortcut(sk.actId, bindSlot);
                        pauseSubCursor_ = (pauseSubCursor_ + 1) % 6;
                        eventTipToast_ = "Assigned " + sk.name + " to Slot " + std::to_string(bindSlot + 1);
                        eventTipTimer_ = 2.0f;
                        playSfxById(1);
                    }
                }
                return true;
            }
            for (int p = 0; p < 2; ++p) {
                const auto& list = (p == 0) ? activeSkills : passiveSkills;
                const int cnt = std::min(8, static_cast<int>(list.size()));
                for (int i = 0; i < cnt; ++i) {
                    if (RP(pauseSkillSlotRect(p, i)).contains(lx, ly)) {
                        pauseSkillPane_ = p;
                        pauseCursor_ = i;
                        playSfxById(0);
                        return true;
                    }
                }
            }
        } else if (pauseTab_ == 3) {
            if (pauseMercPickerOpen_) {
                if (R(316.0f, 38.0f, 52.0f, 18.0f).contains(lx, ly) || !R(56.0f, 32.0f, 326.0f, 218.0f).contains(lx, ly)) {
                    pauseMercPickerOpen_ = false;
                    playSfxById(0);
                    return true;
                }
                if (R(226.0f, 38.0f, 84.0f, 18.0f).contains(lx, ly)) {
                    pauseSubCursor_ = (pauseSubCursor_ + 1) % 2;
                    playSfxById(0);
                    return true;
                }
                const auto& rslots = mercenaries_.reserveSlots();
                std::vector<int> occIdx;
                for (int ri = 0; ri < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++ri) {
                    if (rslots[static_cast<size_t>(ri)].occupied) occIdx.push_back(ri);
                }
                const int start = std::max(0, pauseMercCursor_ - 3);
                const int end = std::min(static_cast<int>(occIdx.size()), start + 5);
                for (int row = start; row < end; ++row) {
                    const float ry = 62.0f + static_cast<float>(row - start) * 32.0f;
                    if (R(68.0f, ry, 302.0f, 28.0f).contains(lx, ly)) {
                        if (pauseMercCursor_ == row) {
                            const int targetSlot = (pauseSubCursor_ % 2 == 0) ? 1 : 2;
                            if (swapReserveMercenary(occIdx[static_cast<size_t>(row)], targetSlot)) {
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
            if (R(56.0f, 226.0f, 326.0f, 24.0f).contains(lx, ly)) {
                pauseCursor_ = 3;
                pauseMercPickerOpen_ = true;
                pauseMercCursor_ = 0;
                playSfxById(1);
                return true;
            }
            for (int i = 0; i < 3; ++i) {
                const float cy = 32.0f + static_cast<float>(i) * 64.0f;
                // Clickable < AI > pill cycles AI mode directly
                if (partyPresent_[i] && R(110.0f, cy + 40.0f, 100.0f, 16.0f).contains(lx, ly)) {
                    pauseCursor_ = i;
                    int nextAi = (static_cast<int>(party_[i].aiMode) + 1) % 4;
                    party_[i].aiMode = static_cast<PartyAiMode>(nextAi);
                    playSfxById(0);
                    return true;
                }
                if (R(56.0f, cy, 326.0f, 58.0f).contains(lx, ly)) {
                    if (partyPresent_[i]) {
                        pauseCursor_ = i;
                        if (party_[i].alive && party_[i].hp > 0) {
                            activePartyIdx_ = i;
                            menuCharIdx_ = i;
                            recomputePartyStats();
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
                if (R(344.0f, 104.0f, 28.0f, 28.0f).contains(lx, ly)) {
                    pauseQuestScroll_ = std::max(0, pauseQuestScroll_ - 2);
                    return true;
                }
                if (R(344.0f, 164.0f, 28.0f, 28.0f).contains(lx, ly)) {
                    pauseQuestScroll_ = std::min(12, pauseQuestScroll_ + 2);
                    return true;
                }
                if (R(210.0f, 210.0f, 72.0f, 24.0f).contains(lx, ly)) {
                    pauseDetailOpen_ = false;
                    playSfxById(0);
                    return true;
                }
                return true;
            }
            if (R(64.0f, 30.0f, 112.0f, 16.0f).contains(lx, ly)) {
                pauseQuestShowCompleted_ = false;
                pauseCursor_ = 0;
                playSfxById(0);
                return true;
            }
            if (R(184.0f, 30.0f, 160.0f, 16.0f).contains(lx, ly)) {
                pauseQuestShowCompleted_ = true;
                pauseCursor_ = 0;
                playSfxById(0);
                return true;
            }
            const size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
            const int qStart = std::max(0, pauseCursor_ - 5);
            const size_t qEnd = std::min(qCount, static_cast<size_t>(qStart) + 6u);
            for (size_t i = static_cast<size_t>(qStart); i < qEnd; ++i) {
                const float qy = 52.0f + static_cast<float>(i - static_cast<size_t>(qStart)) * 28.0f;
                if (R(58.0f, qy - 4.0f, 326.0f, 26.0f).contains(lx, ly)) {
                    if (pauseCursor_ == static_cast<int>(i)) pauseDetailOpen_ = true;
                    else pauseCursor_ = static_cast<int>(i);
                    playSfxById(0);
                    return true;
                }
            }
        } else if (pauseTab_ == 5) {
            for (int s = 0; s < 8; ++s) {
                const PauseUiRect sr = pauseSysRowRect(s);
                if ((s == 0 || s == 1) && R(320.0f, sr.y, 28.0f, 20.0f).contains(lx, ly)) {
                    pauseCursor_ = s;
                    pauseSaveSlot_ = (pauseSaveSlot_ + 3) % 4;
                    playSfxById(0);
                    return true;
                }
                if ((s == 0 || s == 1) && R(349.0f, sr.y, 28.0f, 20.0f).contains(lx, ly)) {
                    pauseCursor_ = s;
                    pauseSaveSlot_ = (pauseSaveSlot_ + 1) % 4;
                    playSfxById(0);
                    return true;
                }
                if (RP(sr).contains(lx, ly)) {
                    pauseCursor_ = s;
                    executeSystemMenuAction(s);
                    return true;
                }
            }
        }
        return true;
    }

    return false;
}

HudSnapshot GameApp::exportHudSnapshot() const {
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
    s.resurrectionScrolls = inventory_.itemCount(kResurrectionScrollItemId);

    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        const Entity& e = party_[i];
        s.party[i] = {true, i == activePartyIdx_, e.classId, e.portraitIdx, e.level, e.hp, e.stats.maxHp,
                      e.mp, e.stats.maxMp, e.exp, nextExpForLevel(e.level), e.name,
                      static_cast<int>(e.pos.x), static_cast<int>(e.pos.y)};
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
            v.label = db_.actName(sc.id);
        } else if (sc.kind == 2) {
            v.iconAtlasIdx = static_cast<int16_t>(db_.itemIconId(sc.id));
            v.itemCount = inventory_.itemCount(sc.id);
            v.label = db_.itemName(sc.id);
        }
        s.slots[i] = std::move(v);
    }
    for (const auto& b : party_[activePartyIdx_].buffs) {
        if (b.remainingSec <= 0.0f) continue;
        const int remSec = static_cast<int>(std::ceil(b.remainingSec));
        const float ratio = (b.durationSec > 0.0f) ? std::clamp(b.remainingSec / b.durationSec, 0.0f, 1.0f) : 0.0f;
        s.activeBuffs.push_back({b.name, b.isDebuff, remSec, ratio});
    }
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
        s.skills.push_back({sk.actId, static_cast<int16_t>(sk.iconId), sk.unlockLevel, sk.mpCost, sk.name});
    }
    const auto& rslots = mercenaries_.reserveSlots();
    for (int ri = 0; ri < static_cast<int>(MercenaryManager::kMaxReserveSlots); ++ri) {
        const auto& rm = rslots[static_cast<size_t>(ri)];
        if (!rm.occupied) continue;
        s.reserveMercs.push_back({ri, rm.entity.classId, rm.entity.portraitIdx, rm.entity.level,
                                  rm.blessed, rm.entity.name, db_.className(rm.entity.classId)});
    }
    for (const auto& q : quests_.active) {
        QuestMetaInfo meta = db_.questMeta(q.questId);
        std::string dropSrc;
        if ((meta.completeType == 1 || meta.completeType == 2) && !meta.objectives.empty()) {
            const auto& drops = db_.questDropMonstersForItem(meta.objectives[0].targetId);
            if (!drops.empty()) dropSrc = db_.monsterName(drops[0]);
        }
        s.quests.push_back({q.questId, q.complete != 0, meta.title,
                            meta.targetMapId >= 0 ? db_.mapName(static_cast<uint16_t>(meta.targetMapId)) : "",
                            meta.endNpcId >= 0 ? db_.npcName(static_cast<uint16_t>(meta.endNpcId)) : "",
                            meta.title, std::move(dropSrc), q.progress,
                            meta.objectives.empty() ? 1 : meta.objectives[0].requiredCount,
                            meta.summary});
    }
    for (const auto& p : map_.data().portals) {
        s.markers.push_back({0, p.x, p.y, db_.mapName(p.destMapId)});
    }
    s.cutsceneSkippable = events_.skippable;
    s.dialogPortraitIdx = events_.activePortraitIdx;
    s.dialogSpeaker = events_.speaker;
    s.dialogText = events_.dialogText;
    s.choices = events_.choices;
    return s;
}

} // namespace inotia3::native
