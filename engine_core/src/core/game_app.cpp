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
    const float speed = 240.0f;
    ActiveProjectile& pr = projectilePool_[bestIdx];
    pr.active = true;
    pr.pos = {start.x, start.y - 10.0f};
    pr.vel = {(dx / d) * speed, (dy / d) * speed};
    pr.targetMonsterId = targetId;
    pr.attackerPartyIdx = std::clamp(attackerIdx, 0, 2);
    pr.actId = actId;
    pr.skillLv = std::max(1, skillLv);
    pr.isSkill = isSkill;
    pr.effectId = effectId;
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
                const int hits = pr.isSkill ? std::clamp<int>(sk.hitCount, 1, 5) : 1;
                Vec2 hitPos = tgt->pos;
                for (int h = 0; h < hits; ++h) {
                    tgt = nullptr;
                    for (auto& m : monsters_) {
                        if (m.id == pr.targetMonsterId && m.alive) { tgt = &m; break; }
                    }
                    if (!tgt) break;
                    dealDamageToMonster(atk, *tgt, pr.isSkill ? &sk : nullptr, pr.skillLv);
                }
                if (pr.isSkill && tgt && tgt->alive && sk.stunSec > 0.0f) {
                    tgt->stunTimer = std::max(tgt->stunTimer, sk.stunSec);
                }
                if (pr.isSkill && sk.hitEffectId >= 0) {
                    spawnEffectById(hitPos, sk.hitEffectId, pr.flipH);
                } else if (pr.effectId >= 0) {
                    spawnEffectById(hitPos, pr.effectId, pr.flipH);
                }
                pr.active = false;
                continue;
            }
            const float speed = 240.0f;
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
    ef.layer = (ei.layer == 0) ? 0u : 1u;
    ef.frameCount = fc;
    ef.flipH = flipH;
    ef.age = 0.0f;
    ef.duration = std::max(0.32f, static_cast<float>(fc) / 14.0f);
}

void GameApp::spawnFloatNum(Vec2 pos, int value, bool crit, bool heal, float ttl, bool evade) {
    size_t bestIdx = 0;
    float minTtl = 1e9f;
    for (size_t i = 0; i < kMaxFloatNums; ++i) {
        if (!floatPool_[i].active) { bestIdx = i; break; }
        if (floatPool_[i].fn.ttl < minTtl) { minTtl = floatPool_[i].fn.ttl; bestIdx = i; }
    }
    floatPool_[bestIdx].active = true;
    floatPool_[bestIdx].fn = {pos, value, crit, heal, ttl, evade};
}

void GameApp::enterLasielPrologue() {
    prologueBlockActive_ = true;
    if (!hasSavedMainHero_) {
        savedMainHero_ = party_[0];
        savedHeroEquip_ = inventory_.equipped[0];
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
    if (hasSavedMainHero_) {
        party_[0] = savedMainHero_;
        inventory_.equipped[0] = savedHeroEquip_;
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
        if (map_.loadMap(resDir_, mapId, db_, audioMuted_ ? nullptr : audio_)) {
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
        auto faceToward = [](Entity& e, const Vec2& d) {
            float dx = d.x - e.pos.x;
            float dy = d.y - e.pos.y;
            if (std::abs(dx) > 0.1f || std::abs(dy) > 0.1f) {
                if (std::abs(dx) > std::abs(dy)) e.facing = (dx < 0.0f) ? 1 : 3;
                else e.facing = (dy < 0.0f) ? 2 : 0;
            }
            e.prevPos = d;
            e.pos = d;
        };
        if (actorType == 0 || (actorType == 2 && actorId == 283 && prologueBlockActive_)) {
            faceToward(party_[activePartyIdx_], dest);
            if (!cameraOverrideActive_) map_.snapCamera(party_[activePartyIdx_].pos, vp_);
            return;
        }
        for (auto& m : monsters_) if (m.refId == actorId) { faceToward(m, dest); return; }
        for (auto& n : npcs_) if (n.refId == actorId) { faceToward(n, dest); return; }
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
        for (auto& m : monsters_) m.alive = true;
    };
    cb.onActorHeal = [this](uint8_t, uint16_t, int deltaHp) {
        Entity& hero = party_[activePartyIdx_];
        hero.hp = std::clamp(hero.hp + deltaHp, 0, hero.stats.maxHp);
    };
    cb.onPartyBuff = [this](uint16_t buffId, uint8_t level) {
        BuffMetaInfo bm = db_.buffMeta(buffId);
        uint8_t slv = std::max<uint8_t>(1u, level);
        BuffEffectSummary eff = db_.evalBuffEffect(buffId, slv);
        float dur = eff.durationSec > 0.0f ? eff.durationSec : 15.0f;
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            party_[i].buffs.push_back({buffId, slv, bm.name, bm.isDebuff, dur, dur});
        }
        recomputePartyStats();
    };
    cb.onActorSetLevel = [this](uint8_t, uint16_t, int level) {
        if (level <= 0) return;
        party_[activePartyIdx_].level = level;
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
    hero.baseStats = {ci.str, ci.dex, ci.vit, ci.intel, ci.men};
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
    cameraOverrideActive_ = false;
    mapEffectMode_ = 0;
    hiddenMapActors_.clear();
    pauseCursor_ = 0;
    pauseSubCursor_ = 0;
    pauseDetailOpen_ = false;
    portalCooldownSec_ = 1.5f;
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
    map_.snapCamera(hero.pos, vp_);
}

void GameApp::recomputePartyStats() {
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        int gd = 0, gf = 0, gm = 0;
        inventory_.computeGearBonuses(i, db_, gd, gf, gm);
        int buffAtkPct = 0, buffDefPct = 0, buffCritBonus = 0;
        int buffEvadeBonus = 0, buffFlatHp = 0, buffFlatMp = 0;
        for (const auto& b : party_[i].buffs) {
            BuffEffectSummary eff = db_.evalBuffEffect(b.buffId, b.skillLevel);
            buffAtkPct += eff.atkPct;
            buffDefPct += eff.defPct;
            buffCritBonus += eff.critBonus;
            buffEvadeBonus += eff.evadeBonus;
            buffFlatHp += eff.flatHp;
            buffFlatMp += eff.flatMp;
        }
        party_[i].stats = computeStats(party_[i].classId, party_[i].level,
                                       party_[i].baseStats, party_[i].bonusStats,
                                       gd, gf, gm, buffAtkPct, buffDefPct, buffCritBonus,
                                       buffEvadeBonus, buffFlatHp, buffFlatMp);
        party_[i].hp = std::min(party_[i].hp, party_[i].stats.maxHp);
        party_[i].mp = std::min(party_[i].mp, party_[i].stats.maxMp);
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
            m.pos = map_.collision().findNearestWalkable({sp.x * 16.0f + 8.0f, sp.y * 16.0f + 8.0f});
            m.prevPos = m.pos;
            m.spawnPos = m.pos;
            monsters_.push_back(std::move(m));
            ++idx;
        }
        return;
    }

    const MapInfo& mi = db_.mapInfo(static_cast<uint16_t>(mapId));
    int baseMonId = (mapId == 10) ? 6 : static_cast<int>((mi.field5 * 3 + mapId) % 20);
    for (int i = 0; i < 4; ++i) {
        uint16_t monId = static_cast<uint16_t>(baseMonId + (i % 3));
        MonsterDataInfo ms = db_.monsterStats(monId);
        Entity m;
        m.id = static_cast<uint32_t>(200 + i);
        m.kind = EntityKind::Monster;
        m.refId = monId;
        m.name = ms.name;
        m.level = ms.level;
        m.exp = static_cast<uint32_t>(ms.exp);
        m.stats.maxHp = ms.maxHp;
        m.hp = m.stats.maxHp;
        m.stats.physDmg = ms.physDmg;
        m.stats.physDef = ms.physDef;
        float sx = static_cast<float>(std::clamp(map_.data().width / 2 + (i - 2) * 3, 2, std::max(2, map_.data().width - 3))) * 16.0f;
        float sy = static_cast<float>(std::clamp(map_.data().height / 2 + (i % 2) * 4, 2, std::max(2, map_.data().height - 3))) * 16.0f;
        m.pos = map_.collision().findNearestWalkable({sx, sy});
        m.prevPos = m.pos;
        m.spawnPos = m.pos;
        monsters_.push_back(std::move(m));
    }
}

void GameApp::switchPartyMember(int idx0to2) {
    if (idx0to2 >= 0 && idx0to2 < 3 && partyPresent_[idx0to2]) {
        activePartyIdx_ = idx0to2;
    }
}

void GameApp::dealDamageToMonster(Entity& attacker, Entity& m, const ActSkillData* skill, int /*skillLv*/) {
    bool crit = false, ev = false;
    rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
    const bool isMagic = (skill && skill->isMagic);
    const int statAtk = isMagic ? attacker.stats.magDmg : attacker.stats.physDmg;
    const int def = isMagic ? m.stats.magDef : m.stats.physDef;
    const int rawAtk = skill ? (utilCalculate(skill->scaleOp, statAtk, skill->scalePermille) + skill->flatBonus) : statAtk;
    int dmg = computeDamage(rawAtk, def, attacker.stats.critPct, m.stats.evadePct, crit, ev, rngSeed_, attacker.level, m.level);
    if (ev) {
        spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, 0, false, false, 0.8f, true);
        return;
    }
    m.hp = std::max(0, m.hp - dmg);
    m.hitstunTimer = 0.14f;
    m.aggroed = true;
    float kx = m.pos.x - attacker.pos.x;
    float ky = m.pos.y - attacker.pos.y;
    float kd = std::sqrt(kx * kx + ky * ky);
    if (kd > 0.5f) {
        m.knockbackVel = {(kx / kd) * 65.0f, (ky / kd) * 65.0f};
    }
    if (crit) map_.triggerShake(0.16f, 2.5f);
    spawnFloatNum({m.pos.x, m.pos.y - 16.0f}, dmg, crit, false, 0.85f, false);
    if (m.hp == 0) {
        m.alive = false;
        m.state = CharState::Dead;
        defeatedEventMonsters_.insert(m.refId);
        if (audio_ && !audioMuted_) {
            MonsterDataInfo msi = db_.monsterStats(m.refId);
            if (msi.sfxDeath > 0) {
                std::string sfx = db_.sfxFilename(static_cast<int16_t>(msi.sfxDeath));
                if (!sfx.empty()) audio_->playSfx(sfx);
            }
        }
        uint32_t expGain = (m.exp > 0) ? m.exp : 30u;
        attacker.exp += expGain;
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
        while (hero.exp >= nextExpForLevel(hero.level)) {
            hero.exp -= nextExpForLevel(hero.level);
            hero.level++;
            hero.statPoints += 3;
            hero.skillPoints += 1;
            recomputePartyStats();
            hero.hp = hero.stats.maxHp;
            hero.mp = hero.stats.maxMp;
            eventTipToast_ = "Level Up! Lv." + std::to_string(hero.level);
            eventTipTimer_ = 2.5f;
        }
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
    if (!isRanged && (hero.classId == 0 || hero.classId == 2)) {
        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
        if ((rngSeed_ % 100u) < 15u) {
            atkAct = 11;
            isDoubleAtk = true;
        }
    }
    AnimTypeInfo ai = db_.resolveAnimDefForChar(0, atkAct, hero.classId,
                                                inventory_.equipped[activePartyIdx_][6],
                                                inventory_.equipped[activePartyIdx_][7], 4, 0, 0);
    static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
    uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
        static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 3u;
    if (fc == 0) fc = 3u;
    const float animDur = std::max(0.24f, static_cast<float>(fc) / 12.0f);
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

bool GameApp::openShop(uint16_t npcId, bool isStall) {
    if (!shop_.open(npcId, isStall, db_)) {
        eventTipToast_ = shop_.statusMessage().empty() ? "Shop unavailable" : shop_.statusMessage();
        eventTipTimer_ = 1.6f;
        return false;
    }
    mode_ = AppMode::Shop;
    return true;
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

bool GameApp::interactNearestNpc() {
    if (reviveNearestTombstone()) return true;
    const Entity& hero = party_[activePartyIdx_];
    Entity* bestNpc = nullptr;
    float bestScore = 1e9f;
    for (auto& n : npcs_) {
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
    n.facing = hero.facing ^ 2; // Turn NPC toward hero during dialogue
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
        if (events_.checkAndTriggerEvents(db_, ctx, cb)) {
            mode_ = AppMode::Cutscene;
            return true;
        }

        quests_.onTalkNpc(n.refId, db_);
        quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
        for (size_t i = 0; i < quests_.active.size(); ++i) {
            uint16_t qid = quests_.active[i].questId;
            QuestMetaInfo meta = db_.questMeta(qid);
            if (quests_.canTurnIn(qid) && (meta.endNpcId == static_cast<int16_t>(n.refId) || meta.endNpcId < 0)) {
                QuestRewardInfo rw;
                if (quests_.turnInQuest(qid, db_, rw)) {
                    if (meta.completeType == 1 || meta.completeType == 2) {
                        for (const auto& obj : meta.objectives) {
                            const int req = obj.requiredCount > 0 ? static_cast<int>(obj.requiredCount) : 1;
                            inventory_.removeItem(obj.targetId, req);
                        }
                    }
                    party_[activePartyIdx_].exp += static_cast<uint32_t>(rw.exp);
                    inventory_.gold += rw.gold;
                    for (const auto& it : rw.items) inventory_.addItem(it.first, it.second);
                    if (rw.nextQuestId > 0) quests_.acceptQuest(rw.nextQuestId);
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                    std::string msg = meta.completeSummary;
                    if (!msg.empty()) msg += "\n";
                    msg += "Reward: +" + std::to_string(rw.gold) + "G, +" + std::to_string(rw.exp) + " EXP.";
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
            events_.startCutscene(n.name, msg, true, 2, n.refId);
            mode_ = AppMode::Cutscene;
            return true;
        }

        if (db_.isShopNpc(n.refId)) {
            if (openShop(n.refId, false)) return true;
        }
        if (db_.isMixtureNpc(n.refId)) {
            if (openMixture()) return true;
        }

        events_.startCutscene(n.name, "Stay vigilant, traveler. Carnia needs brave heroes.", true, 2, n.refId);
        mode_ = AppMode::Cutscene;
        return true;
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
        hero.mp -= sk.mpCost;
        AnimTypeInfo ai = db_.resolveAnimDefForChar(0, static_cast<uint8_t>(sc.id), hero.classId,
                                                    inventory_.equipped[activePartyIdx_][6],
                                                    inventory_.equipped[activePartyIdx_][7], 4, 0, 0);
        static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
        uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
            static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[hero.facing & 3]), true) : 4u;
        if (fc == 0) fc = 4u;
        const float animDur = std::max(0.28f, static_cast<float>(fc) / 12.0f);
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
            int targetIdx = activePartyIdx_;
            float lowFrac = 2.0f;
            for (int i = 0; i < 3; ++i) {
                if (!partyPresent_[i] || !party_[i].alive) continue;
                float frac = static_cast<float>(party_[i].hp) / std::max(1, party_[i].stats.maxHp);
                if (frac < lowFrac) { lowFrac = frac; targetIdx = i; }
            }
            Entity& tgt = party_[targetIdx];
            int heal = std::max(40, static_cast<int>(utilCalculate(6, hero.stats.magDmg, sk.healPermille > 0 ? sk.healPermille : 1500)) + sk.healFlat);
            tgt.hp = std::min(tgt.stats.maxHp, tgt.hp + heal);
            spawnFloatNum({tgt.pos.x, tgt.pos.y - 18.0f}, heal, false, true, 0.85f, false);
            spawnEffectById(tgt.pos, sk.hitEffectId >= 0 ? sk.hitEffectId : static_cast<int16_t>(43), false);
            return true;
        }
        bool hitAny = false;
        // Task 13: special skill trajectories (MultiShot, ArrowRain, CrazyRush)
        const bool isMultiShot = (sk.actId == 62 || sk.name.find("Multi") != std::string::npos);
        const bool isArrowRain = (sk.name.find("Arrow Rain") != std::string::npos || sk.name.find("Rain") != std::string::npos);
        const bool isCrazyRush = (sk.name.find("Crazy Rush") != std::string::npos || sk.name.find("Rush") != std::string::npos ||
                                  sk.name.find("Charge") != std::string::npos);
        if (isMultiShot) {
            // 1:1 CHAR_ProcessMultiShot @ 0x07a758: collect up to 8 targets in range and fire cycling volley
            std::vector<uint32_t> targets;
            for (const auto& m : monsters_) {
                if (!m.alive || targets.size() >= 8u) continue;
                float dx = m.pos.x - hero.pos.x;
                float dy = m.pos.y - hero.pos.y;
                if (dx * dx + dy * dy <= 180.0f * 180.0f) targets.push_back(m.id);
            }
            const int shots = std::clamp(2 + slv / 3, 3, 6);
            Vec2 baseDir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            for (int si = 0; si < shots; ++si) {
                uint32_t tid = targets.empty() ? 0u : targets[static_cast<size_t>(si) % targets.size()];
                const float angle = (shots > 1) ? (-0.30f + 0.60f * static_cast<float>(si) / static_cast<float>(shots - 1)) : 0.0f;
                const float c = std::cos(angle), s = std::sin(angle);
                Vec2 dir{baseDir.x * c - baseDir.y * s, baseDir.x * s + baseDir.y * c};
                spawnProjectile({hero.pos.x, hero.pos.y - 10.0f}, tid, activePartyIdx_, sk.actId, slv, true, sk.hitEffectId, dir);
            }
            return true;
        }
        if (isArrowRain) {
            // 1:1 CHAR_ProcessArrowRain @ 0x07ec1c: 3x3 volley grid (42px spacing) + AoE hit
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
            for (auto& m : monsters_) {
                if (!m.alive) continue;
                float dx = m.pos.x - center.x;
                float dy = m.pos.y - center.y;
                if (dx * dx + dy * dy <= 72.0f * 72.0f) {
                    dealDamageToMonster(hero, m, &sk, slv);
                }
            }
            return true;
        }
        if (isCrazyRush) {
            // 1:1 CHAR_ProcessCrazyRush @ 0x07edac: dash up to 48px (3 tiles) toward target and strike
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
                    float step = std::min(48.0f, d - 12.0f);
                    hero.pos = map_.collision().moveWithSlide(hero.pos, {(dx / d) * step, (dy / d) * step});
                }
                if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
                else hero.facing = (dy < 0.0f) ? 2 : 0;
                if (sk.hitEffectId >= 0) spawnEffectById(tgt->pos, sk.hitEffectId, hFlip);
                dealDamageToMonster(hero, *tgt, &sk, slv);
                return true;
            }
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
        const int hits = std::clamp<int>(sk.hitCount, 1, 5);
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
                for (int h = 0; h < hits; ++h) {
                    mp = findMonsterById(tid);
                    if (!mp || !mp->alive) break;
                    dealDamageToMonster(hero, *mp, &sk, slv);
                }
                mp = findMonsterById(tid);
                if (mp && mp->alive && sk.stunSec > 0.0f) mp->stunTimer = std::max(mp->stunTimer, sk.stunSec);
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
                    int16_t projEff = (sk.castEffectId3 >= 0) ? sk.castEffectId3 : ((sk.isMagic) ? static_cast<int16_t>(40) : static_cast<int16_t>(47));
                    spawnProjectile(hero.pos, nearestId, activePartyIdx_, sc.id, slv, true, projEff);
                    hitAny = true;
                } else {
                    Vec2 hitPos = mp->pos;
                    for (int h = 0; h < hits; ++h) {
                        mp = findMonsterById(nearestId);
                        if (!mp || !mp->alive) break;
                        dealDamageToMonster(hero, *mp, &sk, slv);
                    }
                    mp = findMonsterById(nearestId);
                    if (mp && mp->alive && sk.stunSec > 0.0f) mp->stunTimer = std::max(mp->stunTimer, sk.stunSec);
                    if (sk.hitEffectId >= 0) spawnEffectById(hitPos, sk.hitEffectId, hFlip);
                    hitAny = true;
                }
            }
        }
        if (sk.isAoe && hitAny) map_.triggerShake(0.18f, 2.5f);
        if (!hitAny && sk.isProjectile) {
            int16_t projEff = (sk.castEffectId3 >= 0) ? sk.castEffectId3 : ((sk.isMagic) ? static_cast<int16_t>(40) : static_cast<int16_t>(47));
            Vec2 dir = (hero.facing == 1) ? Vec2{-1.0f, 0.0f} : (hero.facing == 3 ? Vec2{1.0f, 0.0f} : (hero.facing == 2 ? Vec2{0.0f, -1.0f} : Vec2{0.0f, 1.0f}));
            spawnProjectile(hero.pos, 0, activePartyIdx_, sc.id, slv, true, projEff, dir);
        }
        if (!hitAny && sk.hitEffectId >= 0) {
            spawnEffectById(hero.pos, sk.hitEffectId, hFlip);
        } else if (!hitAny && sk.effectId > 0 && sk.castEffectId1 < 0 && sk.castEffectId2 < 0 && sk.castEffectId3 < 0) {
            spawnEffectById(hero.pos, static_cast<int16_t>(sk.effectId), hFlip);
        }
        return true;
    }
    if (sc.kind == 2) {
        if (!inventory_.removeItem(sc.id, 1)) return false;
        quests_.onItemChanged(sc.id, inventory_.itemCount(sc.id), db_);
        ItemRecoverInfo ri = db_.itemRecoverInfo(sc.id);
        int amount = (ri.minVal > 0) ? static_cast<int>(ri.minVal) : 120;
        if (ri.type == 2) {
            hero.mp = std::min(hero.stats.maxMp, hero.mp + amount);
        } else if (ri.type == 3) {
            hero.hp = std::min(hero.stats.maxHp, hero.hp + amount);
            hero.mp = std::min(hero.stats.maxMp, hero.mp + amount);
        } else {
            hero.hp = std::min(hero.stats.maxHp, hero.hp + amount);
        }
        spawnFloatNum({hero.pos.x, hero.pos.y - 18.0f}, amount, false, true, 0.85f, false);
        sc.cooldownSec = 1.0f;
        sc.maxCooldownSec = 1.0f;
        return true;
    }
    return false;
}

bool GameApp::useOrEquipBagIndex(int bagIdx) {
    return useOrEquipBagIndexForChar(bagIdx, activePartyIdx_);
}

bool GameApp::useOrEquipBagIndexForChar(int bagIdx, int targetPartyIdx) {
    if (targetPartyIdx < 0 || targetPartyIdx >= 3 || !partyPresent_[targetPartyIdx]) return false;
    if (bagIdx < 0 || bagIdx >= static_cast<int>(inventory_.bag.size())) return false;
    uint16_t itemId = inventory_.bag[bagIdx].itemId;
    if (db_.isMercenarySoulItem(itemId)) {
        return recruitMercenaryFromBag(bagIdx);
    }
    int slot = db_.itemEquipSlot(itemId);
    if (slot >= 0 && slot < Inventory::kEquipSlots) {
        std::string reason;
        if (!db_.canEquipItem(itemId, party_[targetPartyIdx].level, party_[targetPartyIdx].classId, &reason)) {
            eventTipToast_ = reason.empty() ? "Cannot equip" : reason;
            eventTipTimer_ = 2.0f;
            return false;
        }
        if (!inventory_.equipItem(targetPartyIdx, itemId, db_)) return false;
        recomputePartyStats();
        return true;
    }
    if (inventory_.removeItem(itemId, 1)) {
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        Entity& target = party_[targetPartyIdx];
        ItemRecoverInfo ri = db_.itemRecoverInfo(itemId);
        int amount = (ri.minVal > 0) ? static_cast<int>(ri.minVal) : 120;
        if (ri.type == 2) target.mp = std::min(target.stats.maxMp, target.mp + amount);
        else if (ri.type == 3) {
            target.hp = std::min(target.stats.maxHp, target.hp + amount);
            target.mp = std::min(target.stats.maxMp, target.mp + amount);
        } else {
            target.hp = std::min(target.stats.maxHp, target.hp + amount);
        }
        spawnFloatNum({target.pos.x, target.pos.y - 18.0f}, amount, false, true, 0.85f, false);
        quests_.onItemChanged(itemId, inventory_.itemCount(itemId), db_);
        return true;
    }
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
        bool crit = false, ev = false;
        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
        const int atk = std::max(1, static_cast<int>(std::round(boss.stats.physDmg * dmgMult)));
        const int dmg = computeDamage(atk, tgt.stats.physDef, 8, tgt.stats.evadePct, crit, ev, rngSeed_, boss.level, tgt.level);
        if (ev) {
            spawnFloatNum({tgt.pos.x, tgt.pos.y - 20.0f}, 0, false, false, 0.8f, true);
        } else {
            tgt.hp = std::max(0, tgt.hp - dmg);
            spawnFloatNum({tgt.pos.x, tgt.pos.y - 20.0f}, dmg, crit, false, 0.85f, false);
            if (stun && tgt.hp > 0) {
                tgt.stunTimer = std::max(tgt.stunTimer, 1.0f);
            }
            if (tgt.hp == 0) {
                tgt.alive = false;
                tgt.state = CharState::Dead;
                tgt.buffs.clear();
                if (pi >= 1) {
                    groundLoot_.addDeadMercenary(map_.mapId(), static_cast<int8_t>(pi), tgt.pos);
                }
                if (pi == activePartyIdx_) {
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
                    return;
                }
            }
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
            if (pauseDetailOpen_) pauseDetailOpen_ = false;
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
            pauseCursor_ = 0;
            pauseDetailOpen_ = false;
            pauseQuestScroll_ = 0;
        }
        if (prevTabJust) {
            pauseTab_ = (pauseTab_ + 5) % 6;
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
                // 2D Skill grid (4x2) navigation
                const int nSk = std::min(8, static_cast<int>(db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()));
                if (input.moveX < -0.5f) {
                    if (pauseCursor_ % 4 > 0) pauseCursor_ -= 1;
                    else { pauseTab_ = 1; pauseCursor_ = 0; pauseDetailOpen_ = false; }
                    pauseNavCooldown_ = 0.16f;
                } else if (input.moveX > 0.5f) {
                    if (pauseCursor_ + 1 < nSk && pauseCursor_ % 4 < 3) pauseCursor_ += 1;
                    else { pauseTab_ = 3; pauseCursor_ = 0; pauseDetailOpen_ = false; }
                    pauseNavCooldown_ = 0.16f;
                } else if (input.moveY < -0.5f) {
                    if (pauseCursor_ >= 4) pauseCursor_ -= 4;
                    pauseNavCooldown_ = 0.15f;
                } else if (input.moveY > 0.5f) {
                    if (pauseCursor_ + 4 < nSk) pauseCursor_ += 4;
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
        else if (pauseTab_ == 2) pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, std::min(7, static_cast<int>(db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId)).size()) - 1)));
        else if (pauseTab_ == 3) pauseCursor_ = std::clamp(pauseCursor_, 0, 2);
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
                const auto& skills = db_.activeSkillsForClass(static_cast<uint8_t>(party_[ci].classId));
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
                    } else {
                        int bindSlot = pauseSubCursor_ % 6;
                        assignSkillToShortcut(sk.actId, bindSlot);
                        pauseSubCursor_ = (pauseSubCursor_ + 1) % 6;
                        eventTipToast_ = "Assigned " + sk.name + " to Slot " + std::to_string(bindSlot + 1);
                        eventTipTimer_ = 2.0f;
                    }
                }
            } else if (pauseTab_ == 3) {
                if (partyPresent_[pauseCursor_]) {
                    activePartyIdx_ = pauseCursor_;
                    menuCharIdx_ = pauseCursor_;
                    recomputePartyStats();
                }
            } else if (pauseTab_ == 4) {
                size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
                if (qCount > 0) {
                    pauseDetailOpen_ = !pauseDetailOpen_;
                    pauseQuestScroll_ = 0;
                }
            } else if (pauseTab_ == 5) {
                if (pauseCursor_ == 0) {
                    bool ok = saveSlot(pauseSaveSlot_);
                    eventTipToast_ = ok ? ("Saved Slot " + std::to_string(pauseSaveSlot_ + 1)) : "Save failed";
                    eventTipTimer_ = 2.0f;
                } else if (pauseCursor_ == 1) {
                    bool ok = loadSlot(pauseSaveSlot_);
                    eventTipToast_ = ok ? ("Loaded Slot " + std::to_string(pauseSaveSlot_ + 1)) : ("No save in Slot " + std::to_string(pauseSaveSlot_ + 1));
                    eventTipTimer_ = 2.0f;
                } else if (pauseCursor_ == 2) {
                    setGameSpeed((gameSpeed_ >= 3) ? 1 : (gameSpeed_ + 1));
                    eventTipToast_ = "Speed " + std::to_string(gameSpeed_) + "x";
                    eventTipTimer_ = 1.5f;
                } else if (pauseCursor_ == 3) {
                    pauseDisplayCycleRequested_ = true;
                    eventTipToast_ = "Display scale cycled";
                    eventTipTimer_ = 1.5f;
                } else if (pauseCursor_ == 4) {
                    setLanguage((languageId_ + 1) % 2);
                    eventTipToast_ = (languageId_ == 0) ? "Language: English" : "Language: Francais";
                    eventTipTimer_ = 1.5f;
                } else if (pauseCursor_ == 5) {
                    audioMuted_ = !audioMuted_;
                    if (audio_) {
                        if (audioMuted_) audio_->stopBgm();
                        else {
                            const MapInfo& mi = db_.mapInfo(static_cast<uint16_t>(map_.mapId()));
                            if (mi.bgmId != 255) {
                                std::string bgm = db_.bgmFilename(mi.bgmId);
                                if (!bgm.empty()) audio_->playBgm(bgm, true);
                            }
                        }
                    }
                    eventTipToast_ = audioMuted_ ? "Audio: OFF" : "Audio: ON";
                    eventTipTimer_ = 1.5f;
                } else if (pauseCursor_ == 6) {
                    pauseHelpRequested_ = true;
                    eventTipToast_ = "Opened Help Guide on 2nd Screen";
                    eventTipTimer_ = 1.8f;
                } else if (pauseCursor_ == 7) {
                    pauseDetailOpen_ = false;
                    titleSavePickerOpen_ = false;
                    titleCursor_ = 0;
                    mode_ = AppMode::Title;
                    if (audio_ && !audioMuted_) audio_->playBgm("Title.ogg", true);
                }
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
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            if (party_[i].actorActionTimer > 0.0f) party_[i].actorActionTimer = std::max(0.0f, party_[i].actorActionTimer - dt);
            party_[i].animTimer += dt;
        }
        for (auto& n : npcs_) {
            if (n.actorActionTimer > 0.0f) n.actorActionTimer = std::max(0.0f, n.actorActionTimer - dt);
            n.animTimer += dt;
        }
        for (auto& m : monsters_) {
            if (!m.alive) continue;
            if (m.actorActionTimer > 0.0f) m.actorActionTimer = std::max(0.0f, m.actorActionTimer - dt);
            m.animTimer += dt;
        }
        for (auto& ef : effectPool_) {
            if (!ef.active) continue;
            ef.age += dt;
            if (ef.age >= ef.duration) ef.active = false;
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
    if (mode_ == AppMode::Shop) {
        if (pauseNavCooldown_ > 0.0f) pauseNavCooldown_ = std::max(0.0f, pauseNavCooldown_ - dt);
        const int maxCount = shop_.isSellMode()
            ? static_cast<int>(inventory_.bag.size())
            : static_cast<int>(shop_.catalogCount());
        if (pauseNavCooldown_ <= 0.0f) {
            if (input.moveX < -0.5f || input.moveX > 0.5f) {
                shop_.setSellMode(!shop_.isSellMode());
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
            if (shop_.isSellMode()) {
                if (shop_.sellBagIndex(shop_.cursor(), inventory_, db_)) {
                    shop_.setCursor(shop_.cursor(), static_cast<int>(inventory_.bag.size()));
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                }
            } else {
                if (shop_.buySelected(inventory_, db_, rngSeed_)) {
                    quests_.reconcileItems([this](uint16_t id) { return inventory_.itemCount(id); }, db_);
                }
            }
            if (!shop_.statusMessage().empty()) {
                eventTipToast_ = shop_.statusMessage();
                eventTipTimer_ = 1.6f;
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
    if (autoBattleJust) {
        autoBattleEnabled_ = !autoBattleEnabled_;
        eventTipToast_ = autoBattleEnabled_ ? "Auto-Battle: ON" : "Auto-Battle: OFF";
        eventTipTimer_ = 1.6f;
    }

    // Tick timed active buffs on party members
    for (int i = 0; i < 3; ++i) {
        if (!partyPresent_[i]) continue;
        auto& buffs = party_[i].buffs;
        for (auto& b : buffs) b.remainingSec -= dt;
        buffs.erase(std::remove_if(buffs.begin(), buffs.end(),
                                   [](const ActiveBuff& b) { return b.remainingSec <= 0.0f; }),
                    buffs.end());
    }

    if (cycleJust) {
        for (int step = 1; step <= 3; ++step) {
            int next = (activePartyIdx_ + step) % 3;
            if (partyPresent_[next]) { activePartyIdx_ = next; break; }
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

    const bool moveLocked = (hero.state == CharState::SkillCast || hero.state == CharState::Hitstun ||
                             hero.state == CharState::Dead || hero.state == CharState::EventPose);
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
        if (std::abs(m.knockbackVel.x) > 1.0f || std::abs(m.knockbackVel.y) > 1.0f) {
            m.pos = map_.collision().moveWithSlide(m.pos, {m.knockbackVel.x * dt, m.knockbackVel.y * dt});
            m.knockbackVel.x *= std::max(0.0f, 1.0f - dt * 10.0f);
            m.knockbackVel.y *= std::max(0.0f, 1.0f - dt * 10.0f);
        }
        if (m.stunTimer <= 0.0f && m.hitstunTimer <= 0.0f) {
            // Find nearest alive party member within aggro radius (144px)
            Entity* target = &hero;
            float distSq = 1e9f;
            for (int p = 0; p < 3; ++p) {
                if (!partyPresent_[p] || !party_[p].alive) continue;
                float pdx = party_[p].pos.x - m.pos.x;
                float pdy = party_[p].pos.y - m.pos.y;
                float d2 = pdx * pdx + pdy * pdy;
                if (d2 < distSq) { distSq = d2; target = &party_[p]; }
            }
            float sdx = m.spawnPos.x - m.pos.x;
            float sdy = m.spawnPos.y - m.pos.y;
            float spawnDistSq = sdx * sdx + sdy * sdy;
            if (!eventCombatActive_ && spawnDistSq > 260.0f * 260.0f) {
                float sd = std::sqrt(spawnDistSq);
                m.pos = map_.collision().moveWithSlide(m.pos, {(sdx / sd) * (m.moveSpeedPx * 1.15f) * dt, (sdy / sd) * (m.moveSpeedPx * 1.15f) * dt});
                if (std::abs(sdx) > std::abs(sdy)) m.facing = (sdx < 0.0f) ? 1 : 3;
                else m.facing = (sdy < 0.0f) ? 2 : 0;
                if (spawnDistSq < 32.0f * 32.0f) m.aggroed = false;
            } else if (distSq <= 26.0f * 26.0f) {
                float dx = target->pos.x - m.pos.x;
                float dy = target->pos.y - m.pos.y;
                if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                else m.facing = (dy < 0.0f) ? 2 : 0;
                if (m.atkCooldown <= 0.0f) {
                    m.atkCooldown = m.atkDelaySec;
                    m.attackAnimTimer = 0.30f;
                    m.animTimer = 0.0f;
                    if (target->invulnTimer <= 0.0f) {
                        target->invulnTimer = 0.25f;
                        bool crit = false, ev = false;
                        rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                        int dmg = computeDamage(m.stats.physDmg, target->stats.physDef, 5, target->stats.evadePct, crit, ev, rngSeed_, m.level, target->level);
                        if (ev) {
                            spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, true);
                        } else {
                            target->hp = std::max(0, target->hp - dmg);
                            spawnFloatNum({target->pos.x, target->pos.y - 20.0f}, dmg, crit, false, 0.8f, false);
                            if (target->hp == 0) {
                                // 1:1 CharState::Dead & WIPEOUT_GoToTheWipeOut @ 0x066ac8
                                target->alive = false;
                                target->state = CharState::Dead;
                                target->stateTimer = 0.0f;
                                target->buffs.clear();
                                if (target != &party_[0]) {
                                    for (int pi = 1; pi < 3; ++pi) {
                                        if (target == &party_[pi]) {
                                            groundLoot_.addDeadMercenary(map_.mapId(), static_cast<int8_t>(pi), target->pos);
                                            break;
                                        }
                                    }
                                }
                                if (target == &party_[activePartyIdx_]) {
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
                                    return;
                                }
                            }
                        }
                    }
                }
            } else {
                const float aggroR = m.aggroed ? std::max(m.aggroRangePx, 192.0f) : m.aggroRangePx;
                if (distSq < aggroR * aggroR) {
                    m.aggroed = true;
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
        if (i == activePartyIdx_) {
            if (!heroHasInput) {
                if (pe.isMoving) { pe.isMoving = false; pe.animTimer = 0.0f; }
                pe.stopGraceTimer = 0.0f;
            } else if (pmoved) {
                if (!pe.isMoving) { pe.isMoving = true; pe.animTimer = 0.0f; }
                pe.stopGraceTimer = 0.05f;
            } else if (pe.stopGraceTimer > 0.0f) {
                pe.stopGraceTimer -= dt;
                if (pe.stopGraceTimer <= 0.0f && pe.isMoving) {
                    pe.isMoving = false;
                    pe.animTimer = 0.0f;
                }
            } else if (pe.isMoving) {
                pe.isMoving = false;
                pe.animTimer = 0.0f;
            }
        } else {
            if (pmoved != pe.isMoving) { pe.isMoving = pmoved; pe.animTimer = 0.0f; }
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

    if (portalCooldownSec_ <= 0.0f) {
        MapPortal portal{};
        if (map_.checkPortal(hero.pos, hero.facing, portal) && portal.destMapId != map_.mapId()) {
            // 1:1 with GAMEPLAY_CheckMapLinkTile @0x6358c: guard NPC standing on portal tile blocks warp
            bool npcBlocksPortal = false;
            for (const auto& n : npcs_) {
                int ntx = static_cast<int>(std::floor(n.pos.x / 16.0f));
                int nty = static_cast<int>(std::floor(n.pos.y / 16.0f));
                if (ntx == static_cast<int>(portal.x) && nty == static_cast<int>(portal.y)) {
                    npcBlocksPortal = true;
                    break;
                }
            }
            if (!npcBlocksPortal) {
                // Check story-gate blocker events at hero tile AND portal source tile before warp
                EventTriggerContext gateCtx{map_.mapId(), heroTx, heroTy, false, allEventDead, -1};
                if (events_.checkAndTriggerEvents(db_, gateCtx, cb)) {
                    mode_ = AppMode::Cutscene;
                    return;
                }
                if (static_cast<int>(portal.x) != heroTx || static_cast<int>(portal.y) != heroTy) {
                    EventTriggerContext portalCtx{map_.mapId(), static_cast<int>(portal.x), static_cast<int>(portal.y), false, allEventDead, -1};
                    if (events_.checkAndTriggerEvents(db_, portalCtx, cb)) {
                        mode_ = AppMode::Cutscene;
                        return;
                    }
                }
                if (map_.loadMap(resDir_, portal.destMapId, db_, audioMuted_ ? nullptr : audio_)) {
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
    uint64_t key = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) { key ^= v; key *= 1099511628211ULL; };
    mix(packKind);
    mix(spriteId);
    mix(stepIdx & 0xffu);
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
    const RawSpritePack* pack = nullptr;
    int cw = 56, ch = 64, fx = 28, fy = 54;
    if (packKind == 0) {
        pack = &sprites_.characters();
    } else if (packKind == 1) {
        ok = sprites_.decodeEffectChunk(spriteId, stepIdx, img, 1, entityFlipH);
    } else if (packKind >= 10 && packKind <= 19) {
        ok = sprites_.decodeEffectChunk(spriteId, stepIdx, img, static_cast<uint8_t>(packKind - 10), entityFlipH);
    } else if (packKind >= 2 && packKind <= 5) {
        pack = &sprites_.monsterPack(packKind - 2);
        cw = 128; ch = 128; fx = 64; fy = 108;
    } else if (packKind == 6) {
        pack = &sprites_.monsterPack(4);
        cw = 256; ch = 224; fx = 128; fy = 180;
    } else if (packKind == 7) {
        pack = &sprites_.npcs();
    }

    if (pack) {
        if (externalPalId >= 0) {
            pack->decodePaletteById(externalPalId, pal);
        } else if (packKind >= 2 && packKind <= 6 && pack->counts[5] > 0) {
            pack->decodePackPalette(0, pal);
        }
        ok = pack->decodeAnimationFrame(spriteId, stepIdx, img, pal.empty() ? nullptr : &pal,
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
            const float pw = std::round(260.0f * sc);
            const float ph = std::round(170.0f * sc);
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
                const float sy = py + (36.0f + static_cast<float>(s) * 26.0f) * sc;
                const bool sel = (s == titleSaveSlot_);
                const bool ex = slotExists(s);
                if (sel) r.drawRect({px + 16.0f * sc, sy - 3.0f, pw - 32.0f * sc, 20.0f * sc}, {229, 169, 60, 110});
                r.drawText(px + 24.0f * sc, sy, txtSc,
                           "Slot " + std::to_string(s + 1) + (ex ? "  [SAVED]" : "  [EMPTY]"),
                           ex ? (sel ? Color{140, 28, 28, 255} : Color{75, 57, 45, 255}) : Color{140, 130, 120, 200});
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
            r.drawRect(R(x + 15.0f, y + 15.0f, w - 30.0f, h - 30.0f), {0, 0, 0, 216});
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
                r.drawTexture(tSkill, {static_cast<float>((aidx % 16) * 32), static_cast<float>((aidx / 16) * 32), 32.0f, 32.0f},
                              R(14.0f, 78.0f, 16.0f, 16.0f), false, {255, 255, 255, 255});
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

        // Center: DrawSelectClassContinueButton @0xbc9fc
        if (tUi1) r.drawTexture(tUi1, {246.0f, 73.0f, 64.0f, 20.0f}, R(cxMid - 38.0f, 196.0f, 76.0f, 22.0f), false, {255, 255, 255, 255});
        r.drawText((cxMid - 28.0f) * uiSc, 202.0f * uiSc, txtSc, "START (A)", {255, 245, 220, 255});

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
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 220}, cs.additive);
        }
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
                            {pr.dstX, pr.dstY, pr.dstW, pr.dstH}, pr.flipH, false, 0.0f, 0.0f, -1.0f, false});
    }

    for (const auto& n : npcs_) {
        NpcDataInfo ni = db_.npcInfo(n.refId);
        CostumeSelection cost;
        cost.slotVariant = ni.costume;
        if (ni.displayType == 4) {
            for (uint8_t g = 0; g < 20; ++g) {
                cost.slotPalette[g] = db_.costumePaletteId(g, cost.slotVariant[g], 0, true, ni.flags);
            }
        }
        uint8_t actKind = (n.actorActionTimer > 0.0f) ? n.actorActionOverride : (n.isMoving ? 1 : 0);
        uint32_t step = static_cast<uint32_t>(n.animTimer * (n.isMoving ? 8.0f : 3.0f));
        CachedSprite cs = getAnimSprite(r, ni.animTypeId, actKind, 0, 0, 0,
                                        ni.displayType, ni.displayInfo, n.facing, step, ni.paletteId,
                                        (ni.displayType == 4 || ni.displayType == 1) ? &cost : nullptr);
        float cx = (n.pos.x - wv.camX) * wv.scale;
        float cy = (n.pos.y - wv.camY) * wv.scale;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(n.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), -1.0f, false});
        } else {
            r.drawRect({cx - 7.0f * wv.scale, cy - 18.0f * wv.scale, 14.0f * wv.scale, 18.0f * wv.scale}, {90, 175, 230, 255});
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
        float hpFrac = m.stats.maxHp > 0 ? static_cast<float>(m.hp) / m.stats.maxHp : 0.0f;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(m.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), hpFrac, m.stunTimer > 0.0f});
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
        uint32_t step = static_cast<uint32_t>(p.animTimer * (p.isMoving ? 8.0f : ((p.attackAnimTimer > 0.0f || p.state == CharState::SkillCast) ? 12.0f : 4.0f)));
        if (p.state == CharState::Attack || p.state == CharState::SkillCast || p.attackAnimTimer > 0.0f) {
            AnimTypeInfo ai = db_.resolveAnimDefForChar(0, actKind, p.classId,
                                                        inventory_.equipped[i][6],
                                                        inventory_.equipped[i][7], 4, 0, 0);
            static const uint8_t kDirFrame[4] = {0, 1, 2, 1};
            uint32_t fc = ai.valid ? sprites_.characters().animationFrameCount(
                static_cast<uint16_t>(ai.animBaseChunk + kDirFrame[p.facing & 3]), true) : 1u;
            if (fc > 0 && step >= fc) step = fc - 1u;
        }
        CachedSprite cs = getPartySprite(r, i, actKind, p.facing, step);
        float cx = (p.pos.x - wv.camX) * wv.scale;
        float cy = (p.pos.y - wv.camY) * wv.scale;
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            drawList.push_back({(static_cast<int>(std::lround(p.pos.y)) << 8) | 2, cs.tex,
                                {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                {std::round(cx - cs.ax * wv.scale), std::round(cy - cs.ay * wv.scale), cs.w * wv.scale, cs.h * wv.scale},
                                false, true, std::round(cx), std::round(cy), -1.0f, p.stunTimer > 0.0f});
        } else {
            r.drawRect({cx - 9.0f * wv.scale, cy - 20.0f * wv.scale, 18.0f * wv.scale, 20.0f * wv.scale}, {229, 169, 60, 255});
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
        r.drawTexture(d.tex, d.src, d.dst, d.flipH, d.stunned ? Color{200, 210, 255, 255} : Color{255, 255, 255, 255});
        if (d.hpFrac >= 0.0f) {
            r.drawRect({d.shadowCx - 9.0f * wv.scale, d.dst.y - 4.0f, 18.0f * wv.scale, 3.0f}, {20, 17, 15, 200});
            r.drawRect({d.shadowCx - 9.0f * wv.scale, d.dst.y - 4.0f, 18.0f * wv.scale * d.hpFrac, 3.0f}, {255, 90, 80, 255});
        }
    }

    // Ground loot drops & dead mercenary tombstones (1:1 MAPITEMSYSTEM_Draw @ 0x093c40)
    const TextureHandle tItem1 = getSheetTex(r, sprites_.itemIcons1());
    const TextureHandle tItem2 = getSheetTex(r, sprites_.itemIcons2());
    for (const auto& gd : groundLoot_.drops()) {
        if (!gd.active) continue;
        const float dx = std::round((gd.pos.x - wv.camX) * wv.scale);
        const float dy = std::round((gd.pos.y - wv.camY) * wv.scale);
        const uint16_t iconIdx = db_.itemIconId(gd.itemId);
        const TextureHandle tex = (iconIdx < 256u) ? tItem1 : tItem2;
        const uint16_t localIdx = (iconIdx < 256u) ? iconIdx : static_cast<uint16_t>(iconIdx - 256u);
        if (tex) {
            const float isz = std::round(16.0f * wv.scale);
            r.drawTexture(tex,
                          {static_cast<float>((localIdx % 16u) * 32u), static_cast<float>((localIdx / 16u) * 32u), 32.0f, 32.0f},
                          {dx - isz * 0.5f, dy - isz * 0.5f, isz, isz},
                          false, {255, 255, 255, 255});
        }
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

    // Active projectiles (arrows, magic bolts)
    for (const auto& pr : projectilePool_) {
        if (!pr.active) continue;
        float px = std::round((pr.pos.x - wv.camX) * wv.scale);
        float py = std::round((pr.pos.y - wv.camY) * wv.scale);
        bool drew = false;
        if (pr.effectId >= 0) {
            EffectInfoData ei = db_.effectInfo(static_cast<uint16_t>(pr.effectId));
            if (ei.valid) {
                uint8_t pk = static_cast<uint8_t>(std::max<int8_t>(0, ei.packId));
                uint32_t fc = std::max(1u, sprites_.effectFrameCount(ei.animChunkIdx, pk));
                uint32_t step = static_cast<uint32_t>(pr.age * 14.0f) % fc;
                CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + pk), ei.animChunkIdx, step, nullptr, -1, pr.flipH, true);
                if (cs.tex && cs.w > 0 && cs.h > 0) {
                    r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                                  {std::round(px - cs.ax * wv.scale), std::round(py - cs.ay * wv.scale),
                                   cs.w * wv.scale, cs.h * wv.scale}, false, {255, 255, 255, 240}, cs.additive);
                    drew = true;
                }
            }
        }
        if (!drew) {
            r.drawRect({px - 3.0f * wv.scale, py - 2.0f * wv.scale, 6.0f * wv.scale, 4.0f * wv.scale},
                       pr.isSkill ? Color{140, 220, 255, 255} : Color{255, 225, 120, 255});
        }
    }

    // Top-layer VFX (EFFECTINFOBASE layer != 0)
    for (const auto& ef : effectPool_) {
        if (!ef.active || ef.layer == 0) continue;
        uint32_t step = static_cast<uint32_t>((ef.age / std::max(0.01f, ef.duration)) * static_cast<float>(ef.frameCount));
        if (ef.frameCount > 0 && step >= ef.frameCount) step = ef.frameCount - 1u;
        CachedSprite cs = getEntitySprite(r, static_cast<uint8_t>(10u + ef.packId), ef.animChunkIdx, step, nullptr, -1, ef.flipH, true);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            float cx = (ef.pos.x - wv.camX) * wv.scale;
            float cy = (ef.pos.y - wv.camY) * wv.scale;
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {std::round(cx - cs.ax * wv.scale), std::round(cy - (cs.ay + 6.0f) * wv.scale),
                           cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 230}, cs.additive);
        }
    }

    for (const auto& pf : floatPool_) {
        if (!pf.active) continue;
        const auto& fn = pf.fn;
        std::string txt = fn.evade ? "MISS" : std::to_string(fn.value);
        Color col = fn.evade ? Color{150, 225, 255, 255}
                  : (fn.heal ? Color{110, 240, 130, 255}
                  : (fn.crit ? Color{255, 215, 70, 255} : Color{255, 255, 255, 255}));
        r.drawText(std::round((fn.pos.x - wv.camX) * wv.scale), std::round((fn.pos.y - wv.camY) * wv.scale), 1, txt, col);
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
        if (tUi1) r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(40.0f, 26.0f, 400.0f, 268.0f), false, {255, 255, 255, 255});
        else r.drawRect(R(40.0f, 26.0f, 400.0f, 268.0f), {33, 28, 24, 245});
        r.drawBorder(R(40.0f, 26.0f, 400.0f, 268.0f), 1.5f, {229, 169, 60, 255});
        r.drawText(ox + 56.0f * sc, oy + 36.0f * sc, 1,
                   db_.npcName(shop_.npcId()) + "  [" + (shop_.isSellMode() ? "SELL" : "BUY") + "]",
                   {229, 169, 60, 255});
        r.drawText(ox + 332.0f * sc, oy + 36.0f * sc, 1,
                   "G: " + std::to_string(inventory_.gold), {245, 236, 216, 255});
        const int total = shop_.isSellMode() ? static_cast<int>(inventory_.bag.size()) : static_cast<int>(shop_.catalogCount());
        const int start = std::max(0, shop_.cursor() - 6);
        const int end = std::min(total, start + 8);
        for (int i = start; i < end; ++i) {
            const float iy = 62.0f + static_cast<float>(i - start) * 24.0f;
            const bool sel = (i == shop_.cursor());
            if (sel) r.drawRect(R(54.0f, iy - 2.0f, 372.0f, 21.0f), {229, 169, 60, 90});
            const uint16_t itemId = shop_.isSellMode() ? inventory_.bag[static_cast<size_t>(i)].itemId
                                                       : shop_.catalogSlot(static_cast<size_t>(i)).itemId;
            const int price = shop_.isSellMode()
                ? db_.itemSellPrice(itemId, inventory_.bag[static_cast<size_t>(i)].optionCount, inventory_.bag[static_cast<size_t>(i)].enchantLevel)
                : shop_.catalogSlot(static_cast<size_t>(i)).buyPrice;
            const int iconId = db_.itemIconId(itemId);
            if (iconId >= 0) {
                const TextureHandle itSheet = getSheetTex(r, (iconId < 256) ? sprites_.itemIcons1() : sprites_.itemIcons2());
                if (itSheet) {
                    const int local = iconId % 256;
                    r.drawTexture(itSheet, {static_cast<float>((local % 16) * 32), static_cast<float>((local / 16) * 32), 32.0f, 32.0f},
                                  R(58.0f, iy - 1.0f, 18.0f, 18.0f), false, {255, 255, 255, 255});
                }
            }
            r.drawText(ox + 82.0f * sc, oy + (iy + 3.0f) * sc, 1, db_.itemName(itemId).substr(0, 26),
                       {245, 236, 216, 255});
            r.drawText(ox + 340.0f * sc, oy + (iy + 3.0f) * sc, 1, std::to_string(price) + "G",
                       {229, 169, 60, 255});
        }
        r.drawText(ox + 56.0f * sc, oy + 268.0f * sc, 1,
                   "L/R: BUY/SELL   A: CONFIRM   B: CLOSE", {190, 178, 160, 255});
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
        if (tUi1) r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(40.0f, 26.0f, 400.0f, 268.0f), false, {255, 255, 255, 255});
        else r.drawRect(R(40.0f, 26.0f, 400.0f, 268.0f), {33, 28, 24, 245});
        r.drawBorder(R(40.0f, 26.0f, 400.0f, 268.0f), 1.5f, {229, 169, 60, 255});
        r.drawText(ox + 56.0f * sc, oy + 36.0f * sc, 1, "FUSION MACHINE", {229, 169, 60, 255});
        const int total = static_cast<int>(mixture_.recipeCount());
        const int start = std::max(0, mixture_.cursor() - 5);
        const int end = std::min(total, start + 7);
        for (int i = start; i < end; ++i) {
            const float iy = 62.0f + static_cast<float>(i - start) * 20.0f;
            const bool sel = (i == mixture_.cursor());
            if (sel) r.drawRect(R(54.0f, iy - 2.0f, 372.0f, 18.0f), {229, 169, 60, 90});
            const MixtureRecipeInfo rec = db_.mixtureRecipe(mixture_.recipeIdAt(static_cast<size_t>(i)));
            const bool ok = mixture_.canCraft(i, inventory_, db_);
            r.drawText(ox + 60.0f * sc, oy + (iy + 2.0f) * sc, 1,
                       db_.itemName(rec.resultItemId).substr(0, 28) + (rec.isSpecial ? " [SP]" : ""),
                       ok ? Color{110, 235, 140, 255} : Color{220, 210, 195, 255});
        }
        if (total > 0) {
            const MixtureRecipeInfo rec = db_.mixtureRecipe(mixture_.recipeIdAt(static_cast<size_t>(mixture_.cursor())));
            float ry = 208.0f;
            for (int s = 0; s < 5; ++s) {
                const auto& ing = rec.ingredients[static_cast<size_t>(s)];
                if (ing.itemId <= 0 || ing.count == 0) continue;
                const int have = inventory_.itemCount(static_cast<uint16_t>(ing.itemId));
                const bool enough = (have >= static_cast<int>(ing.count));
                r.drawText(ox + 60.0f * sc, oy + ry * sc, 1,
                           db_.itemName(static_cast<uint16_t>(ing.itemId)).substr(0, 24) + " " +
                           std::to_string(have) + "/" + std::to_string(ing.count),
                           enough ? Color{110, 235, 140, 255} : Color{235, 120, 110, 255});
                ry += 12.0f;
            }
        }
        r.drawText(ox + 56.0f * sc, oy + 268.0f * sc, 1, "A: CRAFT   B: CLOSE", {190, 178, 160, 255});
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
        drawStoryDialog(r, wv);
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
    // 1:1 DrawSpeechBubble @0x0ab69c using UI1.png IMGSYS[2][55..60]
    r.drawRect({bx + 3.0f, by + 3.0f, bw - 6.0f, bh - 6.0f}, {255, 252, 245, 235});
    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    if (tUi1) {
        const float midW = std::max(0.0f, bw - 14.0f);
        r.drawTexture(tUi1, {246.0f, 142.0f, 264.0f, 7.0f}, {bx + 7.0f, by, midW, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {246.0f, 142.0f, 264.0f, 7.0f}, {bx + 7.0f, by + bh - 7.0f, midW, 7.0f}, false, {255, 255, 255, 255});
        r.drawRect({bx, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {70, 58, 46, 255});
        r.drawRect({bx + bw - 1.0f, by + 6.0f, 1.0f, std::max(0.0f, bh - 12.0f)}, {70, 58, 46, 255});
        r.drawTexture(tUi1, {192.0f, 2.0f, 7.0f, 7.0f}, {bx, by, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {225.0f, 2.0f, 7.0f, 7.0f}, {bx + bw - 7.0f, by, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {192.0f, 26.0f, 7.0f, 7.0f}, {bx, by + bh - 7.0f, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {225.0f, 26.0f, 7.0f, 7.0f}, {bx + bw - 7.0f, by + bh - 7.0f, 7.0f, 7.0f}, false, {255, 255, 255, 255});
        if (showTail) {
            r.drawTexture(tUi1, {212.0f, 26.0f, 10.0f, 14.0f}, {tailX, by + bh - 3.0f, 10.0f, 14.0f}, false, {255, 255, 255, 255});
        }
    } else {
        r.drawBorder({bx, by, bw, bh}, 1.5f, {70, 58, 46, 255});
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
    const float portraitW = hasPortrait ? 26.0f : 0.0f;
    size_t maxLen = speakerName.size();
    for (const auto& ln : lines) maxLen = std::max(maxLen, ln.size());
    const float maxBw = std::min(300.0f, static_cast<float>(vp_.logicalW) - 24.0f);
    const float bw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 24.0f + portraitW, 76.0f, maxBw));
    const float headerH = speakerName.empty() ? 0.0f : 13.0f;
    const float bodyH = static_cast<float>(std::max<size_t>(1, lines.size())) * 11.0f;
    const float contentH = std::max(hasPortrait ? 24.0f : 0.0f, headerH + bodyH);
    const float bh = std::floor(contentH + 14.0f);

    const float rawBx = anchorX - bw * 0.5f;
    const float rawBy = showTail ? (anchorY - 38.0f - bh - 12.0f) : anchorY;
    const float bx = std::floor(std::clamp(rawBx, 10.0f, std::max(10.0f, static_cast<float>(vp_.logicalW) - bw - 10.0f)));
    const float maxBy = std::max(10.0f, maxBottomY - bh - (showTail ? 14.0f : 6.0f));
    const float by = std::floor(std::clamp(rawBy, 10.0f, maxBy));
    const float tailX = std::floor(std::clamp(anchorX - 5.0f, bx + 10.0f, bx + bw - 20.0f));

    drawBubbleFrame(r, bx, by, bw, bh, showTail, tailX);

    if (hasPortrait) {
        const RgbaImage* psheet = nullptr;
        PngiRecord prect{};
        if (sprites_.getMiniPortraitSlice(miniPortraitIdx, psheet, prect) && psheet) {
            TextureHandle pt = getSheetTex(r, *psheet);
            if (pt) {
                r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                   static_cast<float>(prect.w), static_cast<float>(prect.h)},
                              {bx + 7.0f, by + 7.0f, 22.0f, 23.0f}, false, {255, 255, 255, 255});
            }
        }
    }

    const float tx = bx + 10.0f + portraitW;
    float ly = by + 7.0f;
    if (!speakerName.empty()) {
        r.drawText(tx, ly, 1, speakerName, {110, 69, 24, 255});
        ly += 13.0f;
    }
    for (const auto& ln : lines) {
        r.drawText(tx, ly, 1, ln, {20, 17, 15, 255});
        ly += 11.0f;
    }
    if (showNextIndicator) {
        float bob = std::floor(std::sin(animTime_ * 6.0f) * 1.5f);
        r.drawText(bx + bw - 14.0f, by + bh - 12.0f + bob, 1, "v", {176, 98, 22, 255});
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

void GameApp::renderPauseMenu(IRender2D& r) const {
    // 1:1 TouchUIView Pause Menu using verified original atlas rects from libgame.so IMGSYS_GetLoc
    const float uiScale = std::min(static_cast<float>(vp_.logicalW) / 480.0f,
                                   static_cast<float>(vp_.logicalH) / 320.0f);
    const float ox = std::floor((static_cast<float>(vp_.logicalW) - 480.0f * uiScale) * 0.5f);
    const float oy = std::floor((static_cast<float>(vp_.logicalH) - 320.0f * uiScale) * 0.5f);
    auto R = [&](float x, float y, float w, float h) -> Rect {
        return {ox + x * uiScale, oy + y * uiScale, w * uiScale, h * uiScale};
    };
    const Color kInkDark{75, 57, 45, 255};
    const Color kInkCrimson{140, 28, 28, 255};
    const Color kInkMuted{112, 92, 74, 255};

    r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {8, 6, 5, 165});

    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    const TextureHandle tUi2 = getSheetTex(r, sprites_.ui2Sheet());
    const TextureHandle tQuest = getSheetTex(r, sprites_.questSheet());
    const TextureHandle tItem1 = getSheetTex(r, sprites_.itemIcons1());
    const TextureHandle tItem2 = getSheetTex(r, sprites_.itemIcons2());
    const TextureHandle tSkill = getSheetTex(r, sprites_.skillIcons());

    auto drawRoundRect = [&](float x, float y, float w, float h) {
        r.drawRect(R(x + 15.0f, y + 15.0f, w - 30.0f, h - 30.0f), {0, 0, 0, 216});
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
        static const float kTabY[3] = {29.0f, 99.0f, 169.0f};
        const float tx = 396.0f;
        const float ty = kTabY[idx];
        if (tUi1) {
            r.drawTexture(tUi1, {314.0f, 2.0f, 67.0f, 85.0f}, R(tx, ty, 67.0f, 85.0f), false,
                          active ? Color{255, 255, 255, 255} : Color{175, 165, 150, 220});
        }
        if (partyPresent_[idx]) {
            const RgbaImage* psheet = nullptr;
            PngiRecord prect{};
            if (sprites_.getMiniPortraitSlice(party_[idx].portraitIdx, psheet, prect) && psheet) {
                TextureHandle pt = getSheetTex(r, *psheet);
                if (pt) {
                    r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                       static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                  R(tx + 15.0f, ty + 20.0f, 40.0f, 42.0f), false,
                                  active ? Color{255, 255, 255, 255} : Color{160, 155, 145, 210});
                }
            }
        }
    };

    // Inactive portrait tabs behind main panel
    for (int i = 0; i < 3; ++i) {
        if (i != ci) drawPartyTab(i, false);
    }

    // Main Pause frame: UI1[1] (2, 153, 385, 240)
    if (tUi1) {
        r.drawTexture(tUi1, {2.0f, 153.0f, 385.0f, 240.0f}, R(40.0f, 20.0f, 385.0f, 240.0f), false, {255, 255, 255, 255});
    } else {
        r.drawRect(R(40.0f, 20.0f, 385.0f, 240.0f), {33, 28, 24, 245});
        r.drawBorder(R(40.0f, 20.0f, 385.0f, 240.0f), 2.0f, {229, 169, 60, 255});
    }

    // Active portrait tab overlapping main panel edge
    drawPartyTab(ci, true);
    // Close / Back icon (UI2[29] 370,153,42,40)
    if (tUi2) r.drawTexture(tUi2, {370.0f, 153.0f, 42.0f, 40.0f}, R(435.0f, 2.0f, 34.0f, 32.0f), false, {255, 255, 255, 255});

    // Bottom 6-Tab Bar: UI1[0] + UI1[2] with UI1[5..10] tab labels and UI1[11] active glow
    if (tUi1) {
        r.drawTexture(tUi1, {2.0f, 51.0f, 240.0f, 99.0f}, R(0.0f, 260.0f, 240.0f, 54.0f), false, {255, 255, 255, 255});
        r.drawTexture(tUi1, {2.0f, 396.0f, 245.0f, 100.0f}, R(240.0f, 260.0f, 240.0f, 54.0f), false, {255, 255, 255, 255});
    } else {
        r.drawRect(R(0.0f, 260.0f, 480.0f, 54.0f), {24, 20, 17, 245});
    }
    static const Rect kTabSrc[6] = {
        {246.0f, 96.0f, 48.0f, 20.0f},  // Status
        {297.0f, 96.0f, 39.0f, 20.0f},  // Equip
        {339.0f, 96.0f, 37.0f, 20.0f},  // Skill
        {246.0f, 119.0f, 43.0f, 20.0f}, // Party
        {292.0f, 119.0f, 42.0f, 20.0f}, // Quest
        {337.0f, 119.0f, 54.0f, 20.0f}, // System
    };
    static const char* kTabNames[6] = {"STATUS", "EQUIP", "SKILL", "PARTY", "QUEST", "SYSTEM"};
    for (int t = 0; t < 6; ++t) {
        const bool sel = (t == pauseTab_);
        const float bx = 42.0f + static_cast<float>(t) * 67.0f;
        if (sel && tUi1) {
            r.drawTexture(tUi1, {245.0f, 2.0f, 66.0f, 66.0f}, R(bx - 10.0f, 258.0f, 66.0f, 56.0f), false, {255, 255, 255, 200});
        }
        if (tUi1) {
            r.drawTexture(tUi1, kTabSrc[t], R(bx, 277.0f, kTabSrc[t].w, kTabSrc[t].h), false,
                          sel ? Color{255, 240, 180, 255} : Color{180, 170, 155, 220});
        } else {
            r.drawText(ox + bx * uiScale, oy + 282.0f * uiScale, 1, kTabNames[t],
                       sel ? Color{229, 169, 60, 255} : Color{210, 200, 185, 255});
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
            r.drawRect(R(gx + 1.0f, gy + 1.0f, (w - 2.0f) * frac, 4.0f), {229, 169, 60, 255});
        }
    };

    auto drawItemIcon = [&](uint16_t itemId, float dx, float dy, float sz) {
        if (itemId == 0) return;
        int iconId = db_.itemIconId(itemId);
        if (iconId < 0) return;
        TextureHandle sheet = (iconId < 256) ? tItem1 : tItem2;
        if (!sheet) return;
        int local = iconId % 256;
        int sx = (local % 16) * 32;
        int sy = (local / 16) * 32;
        r.drawTexture(sheet, {static_cast<float>(sx), static_cast<float>(sy), 32.0f, 32.0f}, R(dx, dy, sz, sz), false, {255, 255, 255, 255});
    };

    auto drawHeroPreview = [&](float cx, float cy) {
        CachedSprite cs = getPartySprite(r, ci, 0, 0, static_cast<uint32_t>(animTime_ * 4.0f));
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          R(cx - cs.ax * 1.25f, cy - cs.ay * 1.25f, cs.w * 1.25f, cs.h * 1.25f), false, {255, 255, 255, 255});
        }
    };

    if (pauseTab_ == 0) {
        // STATUS (TouchUIView_DrawStatus @0xc7d18)
        if (tUi2) r.drawTexture(tUi2, {102.0f, 108.0f, 132.0f, 79.0f}, R(56.0f, 52.0f, 118.0f, 96.0f), false, {255, 255, 255, 255});
        drawHeroPreview(115.0f, 128.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 36.0f * uiScale, 1, m.name + "  Lv." + std::to_string(m.level), kInkCrimson);
        r.drawText(ox + 186.0f * uiScale, oy + 50.0f * uiScale, 1, db_.className(m.classId), kInkMuted);

        r.drawText(ox + 186.0f * uiScale, oy + 78.0f * uiScale, 1, "HP " + std::to_string(m.hp) + "/" + std::to_string(m.stats.maxHp), kInkDark);
        drawGauge(186.0f, 90.0f, 185.0f, static_cast<float>(m.hp) / std::max(1, m.stats.maxHp), 506.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 99.0f * uiScale, 1, "MP " + std::to_string(m.mp) + "/" + std::to_string(m.stats.maxMp), kInkDark);
        drawGauge(186.0f, 111.0f, 185.0f, static_cast<float>(m.mp) / std::max(1, m.stats.maxMp), 499.0f);
        const uint32_t nextExp = std::max(1u, nextExpForLevel(m.level));
        r.drawText(ox + 186.0f * uiScale, oy + 120.0f * uiScale, 1, "EXP " + std::to_string(m.exp) + "/" + std::to_string(nextExp), kInkDark);
        drawGauge(186.0f, 132.0f, 185.0f, static_cast<float>(m.exp) / static_cast<float>(nextExp), 492.0f);

        static const char* kStatNames[5] = {"STR", "DEX", "VIT", "INT", "MEN"};
        const int statVals[5] = {m.baseStats.str + m.bonusStats.str, m.baseStats.dex + m.bonusStats.dex,
                                 m.baseStats.vit + m.bonusStats.vit, m.baseStats.intel + m.bonusStats.intel,
                                 m.baseStats.men + m.bonusStats.men};
        r.drawText(ox + 58.0f * uiScale, oy + 156.0f * uiScale, 1, "PTS: " + std::to_string(m.statPoints), kInkCrimson);
        for (int s = 0; s < 5; ++s) {
            const float sy = 170.0f + static_cast<float>(s) * 16.0f;
            const bool sel = (s == pauseCursor_);
            if (sel && tQuest) {
                r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(54.0f, sy - 2.0f, 122.0f, 15.0f), false, {255, 255, 255, 220});
            }
            r.drawText(ox + 60.0f * uiScale, oy + sy * uiScale, 1,
                       std::string(kStatNames[s]) + "  " + std::to_string(statVals[s]),
                       sel ? Color{255, 235, 160, 255} : kInkDark);
            if (m.statPoints > 0 && tUi1) {
                r.drawTexture(tUi1, {2.0f, 2.0f, 30.0f, 30.0f}, R(156.0f, sy - 2.0f, 13.0f, 13.0f), false, {255, 255, 255, 255});
            }
        }
        r.drawText(ox + 188.0f * uiScale, oy + 169.0f * uiScale, 1, "DMG: " + std::to_string(m.stats.physDmg), kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 169.0f * uiScale, 1, "M.DMG: " + std::to_string(m.stats.magDmg), kInkDark);
        r.drawText(ox + 188.0f * uiScale, oy + 182.0f * uiScale, 1, "DEF: " + std::to_string(m.stats.physDef), kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 182.0f * uiScale, 1, "M.DEF: " + std::to_string(m.stats.magDef), kInkDark);
        r.drawText(ox + 188.0f * uiScale, oy + 195.0f * uiScale, 1, "CRT: " + std::to_string(static_cast<int>(m.stats.critPct)) + "%", kInkDark);
        r.drawText(ox + 286.0f * uiScale, oy + 195.0f * uiScale, 1, "EVD: " + std::to_string(static_cast<int>(m.stats.evadePct)) + "%", kInkDark);
        r.drawText(ox + 188.0f * uiScale, oy + 216.0f * uiScale, 1, "GOLD: " + std::to_string(inventory_.gold), kInkCrimson);
    } else if (pauseTab_ == 1) {
        // EQUIP (TouchUIView_DrawEquip @0xc8f64)
        if (tUi1) r.drawTexture(tUi1, {390.0f, 153.0f, 47.0f, 231.0f}, R(198.0f, 25.0f, 26.0f, 224.0f), false, {255, 255, 255, 220});
        static const Rect kEquipBg[8] = {
            {394.0f, 2.0f, 32.0f, 32.0f}, {429.0f, 2.0f, 32.0f, 32.0f},
            {394.0f, 37.0f, 32.0f, 32.0f}, {429.0f, 37.0f, 32.0f, 32.0f},
            {394.0f, 72.0f, 32.0f, 32.0f}, {429.0f, 72.0f, 32.0f, 32.0f},
            {394.0f, 107.0f, 32.0f, 32.0f}, {429.0f, 107.0f, 32.0f, 32.0f},
        };
        for (int s = 0; s < 8; ++s) {
            const float sx = 54.0f + static_cast<float>(s % 2) * 44.0f;
            const float sy = 44.0f + static_cast<float>(s / 2) * 40.0f;
            const bool sel = (!pauseDetailOpen_ && s == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              R(sx, sy, 37.0f, 34.0f), false, {255, 255, 255, 255});
            }
            uint16_t eid = inventory_.equipped[ci][s];
            if (eid > 0) drawItemIcon(eid, sx + 4.0f, sy + 3.0f, 28.0f);
            else if (tUi1) r.drawTexture(tUi1, kEquipBg[s], R(sx + 3.0f, sy + 2.0f, 30.0f, 30.0f), false, {200, 190, 175, 190});
            if (sel && tUi1) r.drawTexture(tUi1, {464.0f, 39.0f, 43.0f, 40.0f}, R(sx - 3.0f, sy - 3.0f, 43.0f, 40.0f), false, {255, 255, 255, 255});
        }
        drawHeroPreview(182.0f, 130.0f);
        r.drawText(ox + 230.0f * uiScale, oy + 32.0f * uiScale, 1, "BAG (" + std::to_string(inventory_.bag.size()) + ")", kInkCrimson);
        const int bagRowStart = pauseDetailOpen_ ? (std::max(0, (pauseCursor_ / 4) - 2) * 4) : 0;
        for (int b = 0; b < 12; ++b) {
            const int bagIdx = bagRowStart + b;
            const float bx = 228.0f + static_cast<float>(b % 4) * 39.0f;
            const float by = 48.0f + static_cast<float>(b / 4) * 38.0f;
            const bool sel = (pauseDetailOpen_ && bagIdx == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              R(bx, by, 37.0f, 34.0f), false, {255, 255, 255, 255});
            }
            if (bagIdx < static_cast<int>(inventory_.bag.size())) {
                drawItemIcon(inventory_.bag[bagIdx].itemId, bx + 4.0f, by + 3.0f, 28.0f);
                if (inventory_.bag[bagIdx].count > 1) {
                    r.drawText(ox + (bx + 20.0f) * uiScale, oy + (by + 23.0f) * uiScale, 1, std::to_string(inventory_.bag[bagIdx].count), {255, 240, 140, 255});
                }
            }
            if (sel && tUi1) r.drawTexture(tUi1, {464.0f, 39.0f, 43.0f, 40.0f}, R(bx - 3.0f, by - 3.0f, 43.0f, 40.0f), false, {255, 255, 255, 255});
        }
        uint16_t inspId = (!pauseDetailOpen_) ? inventory_.equipped[ci][pauseCursor_]
                        : ((pauseCursor_ < static_cast<int>(inventory_.bag.size())) ? inventory_.bag[pauseCursor_].itemId : 0);
        std::string inspLine = inspId > 0 ? db_.itemName(inspId) : "Empty Slot";
        if (pauseDetailOpen_ && inspId > 0) {
            int eqSlot = db_.itemEquipSlot(inspId);
            if (eqSlot >= 0 && eqSlot < 8) {
                int nd = 0, nmd = 0, od = 0, omd = 0;
                int np = db_.itemBasePower(inspId, nd, nmd);
                uint16_t oid = inventory_.equipped[ci][eqSlot];
                int op = oid > 0 ? db_.itemBasePower(oid, od, omd) : 0;
                inspLine += "  [Lv." + std::to_string(db_.itemReqLevel(inspId)) + "] ";
                if (np - op != 0) inspLine += "DMG" + std::string(np >= op ? "+" : "") + std::to_string(np - op) + " ";
                if (nd - od != 0) inspLine += "DEF" + std::string(nd >= od ? "+" : "") + std::to_string(nd - od) + " ";
                if (nmd - omd != 0) inspLine += "MDF" + std::string(nmd >= omd ? "+" : "") + std::to_string(nmd - omd);
            }
        }
        r.drawText(ox + 56.0f * uiScale, oy + 210.0f * uiScale, 1, inspLine, kInkDark);
        r.drawText(ox + 56.0f * uiScale, oy + 228.0f * uiScale, 1,
                   "GOLD: " + std::to_string(inventory_.gold) + "   A: " + (pauseDetailOpen_ ? "EQUIP/USE" : "UNEQUIP/BAG"),
                   kInkCrimson);
    } else if (pauseTab_ == 2) {
        // SKILL (TouchUIView_DrawSkill)
        const auto& skills = db_.activeSkillsForClass(static_cast<uint8_t>(m.classId));
        r.drawText(ox + 58.0f * uiScale, oy + 32.0f * uiScale, 1,
                   db_.className(m.classId) + " Skills   SP: " + std::to_string(m.skillPoints), kInkCrimson);
        for (size_t i = 0; i < std::min<size_t>(skills.size(), 8); ++i) {
            const float sx = 58.0f + static_cast<float>(i % 4) * 82.0f;
            const float sy = 52.0f + static_cast<float>(i / 4) * 62.0f;
            const bool sel = (static_cast<int>(i) == pauseCursor_);
            const int curLv = m.skillLevel(skills[i].actId);
            if (tUi2) {
                r.drawTexture(tUi2, sel ? Rect{144.0f, 2.0f, 39.0f, 36.0f} : Rect{102.0f, 2.0f, 39.0f, 36.0f},
                              R(sx, sy, 39.0f, 36.0f), false,
                              curLv > 0 ? Color{255, 255, 255, 255} : Color{160, 150, 140, 200});
                if (sel) r.drawTexture(tUi2, {102.0f, 41.0f, 48.0f, 46.0f}, R(sx - 5.0f, sy - 5.0f, 48.0f, 46.0f), false, {255, 255, 255, 255});
            }
            if (tSkill) {
                int aidx = db_.skillAtlasIndexForAct(skills[i].actId);
                if (aidx >= 0) {
                    r.drawTexture(tSkill, {static_cast<float>((aidx % 16) * 32), static_cast<float>((aidx / 16) * 32), 32.0f, 32.0f},
                                  R(sx + 4.0f, sy + 2.0f, 31.0f, 31.0f), false,
                                  curLv > 0 ? Color{255, 255, 255, 255} : Color{110, 105, 100, 180});
                }
            }
            r.drawText(ox + (sx + 2.0f) * uiScale, oy + (sy + 26.0f) * uiScale, 1,
                       std::to_string(curLv) + "/" + std::to_string(skills[i].maxLevel),
                       curLv > 0 ? Color{255, 235, 120, 255} : Color{180, 170, 160, 200});
            r.drawText(ox + sx * uiScale, oy + (sy + 40.0f) * uiScale, 1, skills[i].name.substr(0, 11),
                       sel ? kInkCrimson : kInkDark);
        }
        if (pauseCursor_ < static_cast<int>(skills.size())) {
            const auto& sk = skills[pauseCursor_];
            const int curLv = m.skillLevel(sk.actId);
            const int reqLv = db_.neededLevelForSkill(sk.actId, curLv + 1);
            r.drawText(ox + 58.0f * uiScale, oy + 190.0f * uiScale, 1,
                       sk.name + "  MP:" + std::to_string(sk.mpCost) + "  ReqLv:" + std::to_string(reqLv),
                       kInkDark);
            const std::string actionText = (curLv == 0) ? "A: Learn (1 SP)"
                : ((m.skillPoints > 0 && curLv < sk.maxLevel && m.level >= reqLv)
                    ? "A: Upgrade (1 SP)"
                    : ("A: Bind to Shortcut Slot " + std::to_string((pauseSubCursor_ % 6) + 1)));
            r.drawText(ox + 58.0f * uiScale, oy + 210.0f * uiScale, 1, actionText, kInkCrimson);
        }
    } else if (pauseTab_ == 3) {
        // PARTY (TouchUIView_DrawParty)
        for (int i = 0; i < 3; ++i) {
            const float cy = 38.0f + static_cast<float>(i) * 68.0f;
            const bool sel = (i == pauseCursor_);
            drawRoundRect(56.0f, cy, 326.0f, 60.0f);
            if (sel && tUi1) r.drawBorder(R(56.0f, cy, 326.0f, 60.0f), 1.5f, {229, 169, 60, 255});
            if (!partyPresent_[i]) {
                r.drawText(ox + 120.0f * uiScale, oy + (cy + 24.0f) * uiScale, 1, "Empty Party Slot", {150, 140, 125, 255});
                continue;
            }
            const Entity& pm = party_[i];
            const RgbaImage* psheet = nullptr;
            PngiRecord prect{};
            if (sprites_.getMiniPortraitSlice(pm.portraitIdx, psheet, prect) && psheet) {
                TextureHandle pt = getSheetTex(r, *psheet);
                if (pt) {
                    r.drawTexture(pt, {static_cast<float>(prect.x), static_cast<float>(prect.y),
                                       static_cast<float>(prect.w), static_cast<float>(prect.h)},
                                  R(64.0f, cy + 8.0f, 40.0f, 42.0f), false, {255, 255, 255, 255});
                }
            }
            static const char* kAiNames[4] = {"AI: AGGR", "AI: ASST", "AI: HEAL", "AI: HOLD"};
            r.drawText(ox + 114.0f * uiScale, oy + (cy + 10.0f) * uiScale, 1,
                       pm.name + "  Lv." + std::to_string(pm.level) + (i == activePartyIdx_ ? " [LEADER]" : ""),
                       i == activePartyIdx_ ? Color{229, 169, 60, 255} : Color{245, 236, 216, 255});
            r.drawText(ox + 114.0f * uiScale, oy + (cy + 47.0f) * uiScale, 1,
                       kAiNames[static_cast<int>(pm.aiMode) & 3], {150, 220, 245, 255});
            drawGauge(114.0f, cy + 26.0f, 150.0f, static_cast<float>(pm.hp) / std::max(1, pm.stats.maxHp), 506.0f);
            drawGauge(114.0f, cy + 36.0f, 150.0f, static_cast<float>(pm.mp) / std::max(1, pm.stats.maxMp), 499.0f);
            if (tUi2) {
                r.drawTexture(tUi2, (i == activePartyIdx_) ? Rect{186.0f, 49.0f, 102.0f, 26.0f} : Rect{186.0f, 20.0f, 102.0f, 26.0f},
                              R(276.0f, cy + 18.0f, 96.0f, 26.0f), false, {255, 255, 255, 255});
            }
            r.drawText(ox + 292.0f * uiScale, oy + (cy + 27.0f) * uiScale, 1,
                       (i == activePartyIdx_) ? "ACTIVE" : "LEAD (A)", {255, 245, 220, 255});
        }
        r.drawText(ox + 58.0f * uiScale, oy + 244.0f * uiScale, 1,
                   "Wait Room: " + std::to_string(mercenaries_.occupiedCount()) + "/" +
                   std::to_string(MercenaryManager::kMaxReserveSlots),
                   {229, 169, 60, 255});
    } else if (pauseTab_ == 4) {
        // QUEST (TouchUIView_DrawQuest)
        drawRoundRect(52.0f, 30.0f, 338.0f, 216.0f);
        r.drawText(ox + 68.0f * uiScale, oy + 34.0f * uiScale, 1,
                   "ACTIVE (" + std::to_string(quests_.active.size()) + ")",
                   !pauseQuestShowCompleted_ ? Color{229, 169, 60, 255} : Color{160, 150, 138, 255});
        r.drawText(ox + 188.0f * uiScale, oy + 34.0f * uiScale, 1,
                   "COMPLETED (" + std::to_string(quests_.completed.size()) + ")  [L/R]",
                   pauseQuestShowCompleted_ ? Color{229, 169, 60, 255} : Color{160, 150, 138, 255});
        if (!pauseQuestShowCompleted_) {
            if (quests_.active.empty()) {
                r.drawText(ox + 150.0f * uiScale, oy + 128.0f * uiScale, 1, "No active quests.", {220, 210, 195, 255});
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
                               q.complete ? Color{110, 235, 140, 255} : Color{245, 236, 216, 255});
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(quests_.active.size())) {
                    const auto& q = quests_.active[pauseCursor_];
                    QuestMetaInfo meta = db_.questMeta(q.questId);
                    if (tQuest) r.drawTexture(tQuest, {173.0f, 168.0f, 332.0f, 266.0f}, R(62.0f, 32.0f, 318.0f, 212.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 82.0f * uiScale, oy + 46.0f * uiScale, 1, meta.title.substr(0, 36), {229, 169, 60, 255});
                    for (size_t oi = 0; oi < std::min<size_t>(meta.objectives.size(), 3); ++oi) {
                        const auto& obj = meta.objectives[oi];
                        std::string nm = (meta.completeType == 4) ? db_.monsterName(obj.targetId) : db_.itemName(obj.targetId);
                        if (nm.empty()) nm = meta.title;
                        uint16_t cur = (meta.completeType == 4) ? q.objProgress[oi] : static_cast<uint16_t>(inventory_.itemCount(obj.targetId));
                        r.drawText(ox + 82.0f * uiScale, oy + (66.0f + oi * 13.0f) * uiScale, 1,
                                   nm.substr(0, 24) + " " + std::to_string(cur) + "/" + std::to_string(std::max<int>(1, obj.requiredCount)),
                                   {245, 236, 216, 255});
                    }
                    // Scrolled quest description clipped inside detail panel
                    auto qlines = wrapDialogLines(meta.summary, 44, 16);
                    r.setClip(R(78.0f, 108.0f, 286.0f, 92.0f));
                    for (size_t li = static_cast<size_t>(pauseQuestScroll_); li < qlines.size(); ++li) {
                        float ly = 112.0f + static_cast<float>(li - static_cast<size_t>(pauseQuestScroll_)) * 12.0f;
                        if (ly > 196.0f) break;
                        r.drawText(ox + 82.0f * uiScale, oy + ly * uiScale, 1, qlines[li], {225, 215, 195, 255});
                    }
                    r.clearClip();
                    // Authentic UI2 OK button (matches getTopCursorOverlay focus rect)
                    if (tUi2) r.drawTexture(tUi2, {186.0f, 20.0f, 102.0f, 26.0f}, R(210.0f, 210.0f, 72.0f, 24.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 238.0f * uiScale, oy + 217.0f * uiScale, 1, "OK", {255, 245, 220, 255});
                }
            }
        } else {
            completedQuestScratch_.assign(quests_.completed.begin(), quests_.completed.end());
            std::sort(completedQuestScratch_.begin(), completedQuestScratch_.end());
            const auto& comp = completedQuestScratch_;
            if (comp.empty()) {
                r.drawText(ox + 138.0f * uiScale, oy + 128.0f * uiScale, 1, "No completed quests.", {220, 210, 195, 255});
            } else {
                const int qStart = std::max(0, pauseCursor_ - 5);
                const size_t qEnd = std::min(comp.size(), static_cast<size_t>(qStart) + 6u);
                for (size_t i = static_cast<size_t>(qStart); i < qEnd; ++i) {
                    QuestMetaInfo meta = db_.questMeta(comp[i]);
                    const float qy = 52.0f + static_cast<float>(i - static_cast<size_t>(qStart)) * 28.0f;
                    const bool sel = (static_cast<int>(i) == pauseCursor_);
                    if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(58.0f, qy - 4.0f, 326.0f, 26.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 68.0f * uiScale, oy + (qy + 4.0f) * uiScale, 1,
                               meta.title.substr(0, 30) + " [DONE]",
                               {110, 235, 140, 255});
                }
                if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(comp.size())) {
                    QuestMetaInfo meta = db_.questMeta(comp[pauseCursor_]);
                    if (tQuest) r.drawTexture(tQuest, {173.0f, 168.0f, 332.0f, 266.0f}, R(62.0f, 32.0f, 318.0f, 212.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 82.0f * uiScale, oy + 46.0f * uiScale, 1, meta.title.substr(0, 36), {229, 169, 60, 255});
                    r.drawText(ox + 82.0f * uiScale, oy + 66.0f * uiScale, 1, "[COMPLETED]", {110, 235, 140, 255});
                    auto qlines = wrapDialogLines(meta.summary, 44, 16);
                    r.setClip(R(78.0f, 92.0f, 286.0f, 108.0f));
                    for (size_t li = static_cast<size_t>(pauseQuestScroll_); li < qlines.size(); ++li) {
                        float ly = 96.0f + static_cast<float>(li - static_cast<size_t>(pauseQuestScroll_)) * 12.0f;
                        if (ly > 196.0f) break;
                        r.drawText(ox + 82.0f * uiScale, oy + ly * uiScale, 1, qlines[li], {225, 215, 195, 255});
                    }
                    r.clearClip();
                    if (tUi2) r.drawTexture(tUi2, {186.0f, 20.0f, 102.0f, 26.0f}, R(210.0f, 210.0f, 72.0f, 24.0f), false, {255, 255, 255, 255});
                    r.drawText(ox + 238.0f * uiScale, oy + 217.0f * uiScale, 1, "OK", {255, 245, 220, 255});
                }
            }
        }
    } else {
        // SYSTEM (TouchUIView_DrawSystem)
        drawRoundRect(52.0f, 30.0f, 338.0f, 216.0f);
        const std::string slotNum = std::to_string(pauseSaveSlot_ + 1);
        const std::string sysItems[8] = {
            "Save Game (Slot " + slotNum + ")",
            "Load Game (Slot " + slotNum + ")",
            (gameSpeed_ == 1) ? "Game Speed: 1x" : (gameSpeed_ == 2 ? "Game Speed: 2x" : "Game Speed: 3x"),
            "Display: Cycle Scale",
            (languageId_ == 0) ? "Language: English" : "Language: Francais",
            audioMuted_ ? "Audio: OFF" : "Audio: ON",
            "Help / RG DS Controls",
            "Return to Title",
        };
        for (int s = 0; s < 8; ++s) {
            const float sy = 36.0f + static_cast<float>(s) * 22.0f;
            const bool sel = (s == pauseCursor_);
            if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(60.0f, sy - 2.0f, 322.0f, 20.0f), false, {255, 255, 255, 255});
            r.drawText(ox + 78.0f * uiScale, oy + (sy + 3.0f) * uiScale, 1, sysItems[s],
                       sel ? Color{229, 169, 60, 255} : Color{245, 236, 216, 255});
        }
        r.drawText(ox + 78.0f * uiScale, oy + 224.0f * uiScale, 1, "A: SELECT   L1/R1: TAB   L2: CHAR   B: RESUME", {220, 210, 195, 255});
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
    bool ok = NativeSave::saveAtomic(slotPath(slot0to3), st);
    // Also export 1:1 encrypted save%d.dat for original-binary interoperability
    std::string legacy = saveDir_ + "/save" + std::to_string(std::clamp(slot0to3, 0, 3)) + ".dat";
    NativeSave::saveOriginalSaveDat(legacy, st, static_cast<uint8_t>(std::clamp(slot0to3, 0, 3)));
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
    eventCombatActive_ = false;
    prologueBlockActive_ = false;
    hasSavedMainHero_ = false;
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
    if (mode_ == AppMode::Shop) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        const int row = std::clamp(shop_.cursor() - std::max(0, shop_.cursor() - 6), 0, 7);
        const float iy = 62.0f + static_cast<float>(row) * 24.0f;
        return {true, ox + 240.0f * sc, oy + (iy + 8.5f) * sc, 372.0f * sc, 21.0f * sc};
    }
    if (mode_ == AppMode::Mixture) {
        const float sc = std::min(vw / 480.0f, vh / 320.0f);
        const float ox = std::floor((vw - 480.0f * sc) * 0.5f);
        const float oy = std::floor((vh - 320.0f * sc) * 0.5f);
        const int row = std::clamp(mixture_.cursor() - std::max(0, mixture_.cursor() - 5), 0, 6);
        const float iy = 62.0f + static_cast<float>(row) * 20.0f;
        return {true, ox + 240.0f * sc, oy + (iy + 7.0f) * sc, 372.0f * sc, 18.0f * sc};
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
    auto makeF = [&](float x, float y, float w, float h) -> FocusOverlayRect {
        return {true, ox + (x + w * 0.5f) * uiScale, oy + (y + h * 0.5f) * uiScale, w * uiScale, h * uiScale};
    };
    if (pauseTab_ == 0) {
        const float sy = 170.0f + static_cast<float>(pauseCursor_) * 16.0f;
        return makeF(54.0f, sy - 2.0f, 122.0f, 15.0f);
    }
    if (pauseTab_ == 1) {
        if (!pauseDetailOpen_) {
            const float sx = 54.0f + static_cast<float>(pauseCursor_ % 2) * 44.0f;
            const float sy = 44.0f + static_cast<float>(pauseCursor_ / 2) * 40.0f;
            return makeF(sx, sy, 37.0f, 34.0f);
        }
        const int bagRowStart = std::max(0, (pauseCursor_ / 4) - 2) * 4;
        const int localIdx = std::clamp(pauseCursor_ - bagRowStart, 0, 11);
        const float bx = 228.0f + static_cast<float>(localIdx % 4) * 39.0f;
        const float by = 48.0f + static_cast<float>(localIdx / 4) * 38.0f;
        return makeF(bx, by, 37.0f, 34.0f);
    }
    if (pauseTab_ == 2) {
        const float sx = 58.0f + static_cast<float>(pauseCursor_ % 4) * 82.0f;
        const float sy = 52.0f + static_cast<float>(pauseCursor_ / 4) * 62.0f;
        return makeF(sx, sy, 39.0f, 36.0f);
    }
    if (pauseTab_ == 3) {
        const float cy = 38.0f + static_cast<float>(pauseCursor_) * 68.0f;
        return makeF(56.0f, cy, 326.0f, 60.0f);
    }
    if (pauseTab_ == 4) {
        if (pauseDetailOpen_) return makeF(210.0f, 210.0f, 72.0f, 24.0f);
        const size_t qCount = pauseQuestShowCompleted_ ? quests_.completed.size() : quests_.active.size();
        if (qCount == 0) return fo;
        const int qStart = std::max(0, pauseCursor_ - 5);
        const float qy = 52.0f + static_cast<float>(pauseCursor_ - qStart) * 28.0f;
        return makeF(58.0f, qy - 4.0f, 326.0f, 26.0f);
    }
    const float sy = 36.0f + static_cast<float>(pauseCursor_) * 22.0f;
    return makeF(60.0f, sy - 2.0f, 322.0f, 20.0f);
}

void GameApp::onCutsceneEnded(float portalGraceSec) {
    cameraOverrideActive_ = false;
    fadeTarget_ = 0.0f;
    portalCooldownSec_ = portalGraceSec;
    mode_ = AppMode::Gameplay;
    populateMapEntities(map_.mapId());
    map_.snapCamera(party_[activePartyIdx_].pos, vp_);
}

void GameApp::advanceCutsceneDialog() {
    if (mode_ != AppMode::Cutscene) return;
    auto cb = makeEventCallbacks();
    events_.advanceDialog(db_, cb);
    if (!events_.active) onCutsceneEnded(1.0f);
}

void GameApp::skipCutscene() {
    if (mode_ != AppMode::Cutscene) return;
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
    for (size_t i = 0; i < inventory_.bag.size(); ++i) {
        const auto& st = inventory_.bag[i];
        s.bagItems.push_back({static_cast<int>(i), st.itemId, static_cast<int16_t>(db_.itemIconId(st.itemId)), st.count,
                              db_.itemEquipSlot(st.itemId), 0, 0, 0, db_.itemName(st.itemId)});
    }
    for (int slot = 0; slot < Inventory::kEquipSlots; ++slot) {
        uint16_t eid = inventory_.equipped[activePartyIdx_][slot];
        if (eid > 0) {
            s.equipped[slot] = {-1, eid, static_cast<int16_t>(db_.itemIconId(eid)), 1, slot, 0, 0, 0, db_.itemName(eid)};
        }
    }
    const auto& cskills = db_.activeSkillsForClass(static_cast<uint8_t>(party_[activePartyIdx_].classId));
    for (const auto& sk : cskills) {
        s.skills.push_back({sk.actId, static_cast<int16_t>(sk.iconId), sk.unlockLevel, sk.mpCost, sk.name});
    }
    for (const auto& q : quests_.active) {
        QuestMetaInfo meta = db_.questMeta(q.questId);
        s.quests.push_back({q.questId, q.complete != 0, meta.title,
                            meta.targetMapId >= 0 ? db_.mapName(static_cast<uint16_t>(meta.targetMapId)) : "",
                            meta.endNpcId >= 0 ? db_.npcName(static_cast<uint16_t>(meta.endNpcId)) : "",
                            meta.title, "", q.progress, meta.objectives.empty() ? 1 : meta.objectives[0].requiredCount,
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
