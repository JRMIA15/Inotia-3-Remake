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

bool GameApp::init(const std::string& resDir, const std::string& saveDir,
                   ViewportConfig vp, IAudioSink* audio) {
    resDir_ = resDir;
    saveDir_ = saveDir;
    vp_ = vp;
    audio_ = audio;

    if (!db_.load(resDir_)) return false;
    sprites_.loadAll(resDir_);
    fonts_.loadLanguage(resDir_, languageId_);
    map_.loadMap(resDir_, 10, db_, audio_);
    classSelectMap_.loadMap(resDir_, 134, db_, nullptr);

    mode_ = AppMode::Title;
    startNewGame(1); // Pre-populate starter hero so demo/title looks alive
    mode_ = AppMode::Title;
    return true;
}

void GameApp::selectClass(int id) {
    selectedClassId_ = ((id % 6) + 6) % 6;
}

EventCallbacks GameApp::makeEventCallbacks() {
    EventCallbacks cb;
    cb.onLoadMap = [this](int mapId) {
        cameraOverrideActive_ = false;
        if (map_.loadMap(resDir_, mapId, db_, audio_)) {
            portalCooldownSec_ = 1.5f;
            pendingSpriteClear_ = true;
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
            faceToward(party_[0], dest);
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
    };
    cb.onSetQuestState = [this](uint16_t questId, uint8_t newState) {
        quests_.setQuestState(questId, newState);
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
        prologueBlockActive_ = enable;
        if (enable) {
            if (!hasSavedMainHero_) {
                savedMainHero_ = party_[0];
                hasSavedMainHero_ = true;
            }
            NpcAbilityData ab = db_.npcAbilityData(283);
            party_[0].refId = 283;
            party_[0].name = "Lasiel";
            party_[0].classId = ab.classId;
            party_[0].level = ab.level;
            party_[0].portraitIdx = db_.portraitIconForChar(2, 283, ab.classId);
            if (ab.hasStats) party_[0].baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men};
            recomputePartyStats();
            party_[0].hp = party_[0].stats.maxHp;
            party_[0].mp = party_[0].stats.maxMp;
        } else if (hasSavedMainHero_) {
            party_[0] = savedMainHero_;
            party_[0].refId = 0;
            hasSavedMainHero_ = false;
            activePartyIdx_ = 0;
            menuCharIdx_ = 0;
            eventCombatActive_ = false;
            recomputePartyStats();
            party_[0].hp = party_[0].stats.maxHp;
            party_[0].mp = party_[0].stats.maxMp;
        }
    };
    cb.onSwapMainPlayer = [this](uint8_t actorType, uint16_t actorId) {
        if (actorType == 0 && actorId == 0 && hasSavedMainHero_) {
            party_[0] = savedMainHero_;
            party_[0].refId = 0;
            hasSavedMainHero_ = false;
            prologueBlockActive_ = false;
            activePartyIdx_ = 0;
            menuCharIdx_ = 0;
            eventCombatActive_ = false;
            recomputePartyStats();
            party_[0].hp = party_[0].stats.maxHp;
            party_[0].mp = party_[0].stats.maxMp;
        } else if (actorType == 2 && actorId == 283) {
            if (!hasSavedMainHero_) {
                savedMainHero_ = party_[0];
                hasSavedMainHero_ = true;
            }
            NpcAbilityData ab = db_.npcAbilityData(283);
            party_[0].refId = 283;
            party_[0].name = "Lasiel";
            party_[0].classId = ab.classId;
            party_[0].level = ab.level;
            party_[0].portraitIdx = db_.portraitIconForChar(2, 283, ab.classId);
            if (ab.hasStats) party_[0].baseStats = {ab.str, ab.dex, ab.vit, ab.intel, ab.men};
            recomputePartyStats();
            party_[0].hp = party_[0].stats.maxHp;
            party_[0].mp = party_[0].stats.maxMp;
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
    cb.onPartyBuff = [this](uint16_t buffId, uint8_t) {
        BuffMetaInfo bm = db_.buffMeta(buffId);
        for (int i = 0; i < 3; ++i) {
            if (!partyPresent_[i]) continue;
            party_[i].buffs.push_back({buffId, bm.name, bm.isDebuff, 15.0f, 15.0f});
        }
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
        activeEffects_.push_back({pos, effectId, 0.0f, 1.0f});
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
    activeEffects_.clear();
    floatNums_.clear();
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
            m.kind = EntityKind::Monster;
            m.refId = sp.monsterId;
            m.name = ms.name;
            m.level = ms.level;
            m.exp = static_cast<uint32_t>(ms.exp);
            m.stats.maxHp = ms.maxHp;
            m.hp = m.stats.maxHp;
            m.stats.physDmg = ms.physDmg;
            m.stats.physDef = ms.physDef;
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
        if (floatNums_.size() < 32) floatNums_.push_back({{m.pos.x, m.pos.y - 16.0f}, 0, false, false, 0.8f, true});
        return;
    }
    m.hp = std::max(0, m.hp - dmg);
    m.hitstunTimer = 0.14f;
    float kx = m.pos.x - attacker.pos.x;
    float ky = m.pos.y - attacker.pos.y;
    float kd = std::sqrt(kx * kx + ky * ky);
    if (kd > 0.5f) {
        m.knockbackVel = {(kx / kd) * 65.0f, (ky / kd) * 65.0f};
    }
    if (crit) map_.triggerShake(0.16f, 2.5f);
    if (floatNums_.size() >= 32) floatNums_.erase(floatNums_.begin());
    floatNums_.push_back({{m.pos.x, m.pos.y - 16.0f}, dmg, crit, false, 0.85f, false});
    if (m.hp == 0) {
        m.alive = false;
        defeatedEventMonsters_.insert(m.refId);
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
                inventory_.addItem(dr.itemId, 1);
                if (quests_.onItemChanged(dr.itemId, inventory_.itemCount(dr.itemId), db_)) qReady = true;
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
    hero.atkCooldown = 0.38f;
    hero.attackAnimTimer = 0.28f;
    hero.animTimer = 0.0f;
    Entity* best = nullptr;
    float bestScore = 1e9f;
    for (auto& m : monsters_) {
        if (!m.alive) continue;
        float dx = m.pos.x - hero.pos.x;
        float dy = m.pos.y - hero.pos.y;
        float dSq = dx * dx + dy * dy;
        if (dSq > 42.0f * 42.0f) continue;
        bool inFront = (hero.facing == 0 && dy >= -6.0f) || (hero.facing == 2 && dy <= 6.0f) ||
                       (hero.facing == 1 && dx <= 6.0f) || (hero.facing == 3 && dx >= -6.0f);
        float score = dSq - (inFront ? 225.0f : 0.0f);
        if (score < bestScore) { bestScore = score; best = &m; }
    }
    if (!best) return false;
    float dx = best->pos.x - hero.pos.x;
    float dy = best->pos.y - hero.pos.y;
    if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
    else hero.facing = (dy < 0.0f) ? 2 : 0;
    dealDamageToMonster(hero, *best, nullptr, 1);
    return true;
}

bool GameApp::interactNearestNpc() {
    const Entity& hero = party_[activePartyIdx_];
    for (const auto& n : npcs_) {
        float dx = n.pos.x - hero.pos.x;
        float dy = n.pos.y - hero.pos.y;
        if (dx * dx + dy * dy > 38.0f * 38.0f) continue;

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
        for (size_t i = 0; i < quests_.active.size(); ++i) {
            uint16_t qid = quests_.active[i].questId;
            QuestMetaInfo meta = db_.questMeta(qid);
            if (quests_.canTurnIn(qid) && (meta.endNpcId == static_cast<int16_t>(n.refId) || meta.endNpcId < 0)) {
                QuestRewardInfo rw;
                if (quests_.turnInQuest(qid, db_, rw)) {
                    party_[activePartyIdx_].exp += static_cast<uint32_t>(rw.exp);
                    inventory_.gold += rw.gold;
                    for (const auto& it : rw.items) inventory_.addItem(it.first, it.second);
                    if (rw.nextQuestId > 0) quests_.acceptQuest(rw.nextQuestId);
                    events_.startCutscene(n.name, "Quest complete! Reward: +" + std::to_string(rw.gold) + "G, +" +
                                          std::to_string(rw.exp) + " EXP.", true, 2, n.refId);
                    mode_ = AppMode::Cutscene;
                    return true;
                }
            }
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
        hero.attackAnimTimer = 0.30f;
        hero.animTimer = 0.0f;
        sc.cooldownSec = sk.cooldownSec;
        sc.maxCooldownSec = sk.cooldownSec;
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
            if (floatNums_.size() >= 32) floatNums_.erase(floatNums_.begin());
            floatNums_.push_back({{tgt.pos.x, tgt.pos.y - 18.0f}, heal, false, true, 0.85f, false});
            if (activeEffects_.size() < 24) activeEffects_.push_back({tgt.pos, sk.effectId, 0.0f, 0.45f});
            return true;
        }
        bool hitAny = false;
        float rSq = sk.rangePx * sk.rangePx;
        Entity* nearest = nullptr;
        float nearestDSq = rSq + 1.0f;
        for (auto& m : monsters_) {
            if (!m.alive) continue;
            float dx = m.pos.x - hero.pos.x;
            float dy = m.pos.y - hero.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq > rSq) continue;
            if (!sk.isAoe) {
                if (dSq < nearestDSq) { nearestDSq = dSq; nearest = &m; }
                continue;
            }
            if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
            else hero.facing = (dy < 0.0f) ? 2 : 0;
            dealDamageToMonster(hero, m, &sk, slv);
            if (m.alive && sk.stunSec > 0.0f) m.stunTimer = std::max(m.stunTimer, sk.stunSec);
            if (activeEffects_.size() < 24) activeEffects_.push_back({m.pos, sk.effectId, 0.0f, 0.40f});
            hitAny = true;
        }
        if (!sk.isAoe && nearest) {
            float dx = nearest->pos.x - hero.pos.x;
            float dy = nearest->pos.y - hero.pos.y;
            if (std::abs(dx) > std::abs(dy)) hero.facing = (dx < 0.0f) ? 1 : 3;
            else hero.facing = (dy < 0.0f) ? 2 : 0;
            dealDamageToMonster(hero, *nearest, &sk, slv);
            if (nearest->alive && sk.stunSec > 0.0f) nearest->stunTimer = std::max(nearest->stunTimer, sk.stunSec);
            if (activeEffects_.size() < 24) activeEffects_.push_back({nearest->pos, sk.effectId, 0.0f, 0.40f});
            hitAny = true;
        }
        if (sk.isAoe && hitAny) map_.triggerShake(0.18f, 2.5f);
        if (!hitAny && activeEffects_.size() < 24) {
            activeEffects_.push_back({hero.pos, sk.effectId, 0.0f, 0.35f});
        }
        return true;
    }
    if (sc.kind == 2) {
        if (!inventory_.removeItem(sc.id, 1)) return false;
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
        if (floatNums_.size() >= 32) floatNums_.erase(floatNums_.begin());
        floatNums_.push_back({{hero.pos.x, hero.pos.y - 18.0f}, amount, false, true, 0.85f, false});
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
        if (floatNums_.size() >= 32) floatNums_.erase(floatNums_.begin());
        floatNums_.push_back({{target.pos.x, target.pos.y - 18.0f}, amount, false, true, 0.85f, false});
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
    const bool cycleJust = input.cycleParty && !prevCycleParty_;
    prevAttack_ = input.attack;
    prevBack_ = input.back;
    prevMenu_ = input.menu;
    prevPageToggle_ = input.pageToggle;
    prevCycleParty_ = input.cycleParty;

    if (mode_ == AppMode::Title) {
        if (attackJust || input.touchJustPressed) mode_ = AppMode::ClassSelect;
        return;
    }
    if (mode_ == AppMode::ClassSelect) {
        if (backJust) {
            mode_ = AppMode::Title;
            return;
        }
        if (input.moveX < -0.5f && portalCooldownSec_ <= 0.0f) {
            selectClass(selectedClassId_ - 1);
            portalCooldownSec_ = 0.2f;
        } else if (input.moveX > 0.5f && portalCooldownSec_ <= 0.0f) {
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
        else if (pauseTab_ == 4) pauseCursor_ = std::clamp(pauseCursor_, 0, std::max(0, static_cast<int>(quests_.active.size()) - 1));
        else if (pauseTab_ == 5) pauseCursor_ = std::clamp(pauseCursor_, 0, 5);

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
                if (!quests_.active.empty()) {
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
                    setLanguage((languageId_ + 1) % 2);
                    eventTipToast_ = (languageId_ == 0) ? "Language: English" : "Language: Francais";
                    eventTipTimer_ = 1.5f;
                } else if (pauseCursor_ == 4) {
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
                } else if (pauseCursor_ == 5) {
                    pauseDetailOpen_ = false;
                    mode_ = AppMode::Title;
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
        for (size_t i = 0; i < activeEffects_.size();) {
            activeEffects_[i].age += dt;
            if (activeEffects_[i].age >= activeEffects_[i].duration)
                activeEffects_.erase(activeEffects_.begin() + static_cast<long>(i));
            else ++i;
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
    if (mode_ != AppMode::Gameplay) return;

    if (menuJust) {
        mode_ = AppMode::PauseMenu;
        return;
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

    if (input.cycleParty) {
        for (int step = 1; step <= 3; ++step) {
            int next = (activePartyIdx_ + step) % 3;
            if (partyPresent_[next]) { activePartyIdx_ = next; break; }
        }
    }

    Entity& hero = party_[activePartyIdx_];
    hero.prevPos = hero.pos;
    if (hero.atkCooldown > 0.0f) hero.atkCooldown = std::max(0.0f, hero.atkCooldown - dt);

    if (std::abs(input.moveX) > 0.15f || std::abs(input.moveY) > 0.15f) {
        float mx = input.moveX;
        float my = input.moveY;
        const float mag = std::sqrt(mx * mx + my * my);
        if (mag > 1.0f) { mx /= mag; my /= mag; }
        Vec2 delta{mx * hero.moveSpeed * dt, my * hero.moveSpeed * dt};
        hero.pos = map_.collision().moveWithSlide(hero.pos, delta);
        // 1:1 libgame.so facing: 0=DOWN, 1=LEFT, 2=UP, 3=RIGHT
        if (std::abs(mx) > std::abs(my)) hero.facing = (mx < 0.0f) ? 1 : 3;
        else hero.facing = (my < 0.0f) ? 2 : 0;
    }

    // Party ally follow & assist AI
    for (int i = 0; i < 3; ++i) {
        if (i == activePartyIdx_ || !partyPresent_[i]) continue;
        Entity& ally = party_[i];
        ally.prevPos = ally.pos;
        if (ally.atkCooldown > 0.0f) ally.atkCooldown = std::max(0.0f, ally.atkCooldown - dt);
        if (ally.invulnTimer > 0.0f) ally.invulnTimer = std::max(0.0f, ally.invulnTimer - dt);
        if (ally.hitstunTimer > 0.0f) ally.hitstunTimer = std::max(0.0f, ally.hitstunTimer - dt);

        // Priest ally checks if a party member needs healing (< 55% HP)
        bool assisted = false;
        if (ally.classId == 4 && ally.atkCooldown <= 0.0f) {
            for (int p = 0; p < 3; ++p) {
                if (!partyPresent_[p] || !party_[p].alive) continue;
                if (party_[p].hp * 100 < party_[p].stats.maxHp * 55 && ally.mp >= 20) {
                    int heal = std::max(50, ally.stats.magDmg * 2);
                    ally.mp -= 20;
                    ally.atkCooldown = 2.0f;
                    ally.attackAnimTimer = 0.28f;
                    party_[p].hp = std::min(party_[p].stats.maxHp, party_[p].hp + heal);
                    if (floatNums_.size() < 32) floatNums_.push_back({{party_[p].pos.x, party_[p].pos.y - 18.0f}, heal, false, true, 0.85f, false});
                    assisted = true;
                    break;
                }
            }
        }
        // Assist hero against nearest alive monster within 120px
        if (!assisted) {
            Entity* target = nullptr;
            float bestDSq = 120.0f * 120.0f;
            for (auto& m : monsters_) {
                if (!m.alive) continue;
                float mdx = m.pos.x - hero.pos.x;
                float mdy = m.pos.y - hero.pos.y;
                float dSq = mdx * mdx + mdy * mdy;
                if (dSq < bestDSq) { bestDSq = dSq; target = &m; }
            }
            if (target) {
                float dx = target->pos.x - ally.pos.x;
                float dy = target->pos.y - ally.pos.y;
                float dSq = dx * dx + dy * dy;
                if (dSq > 38.0f * 38.0f) {
                    float d = std::sqrt(dSq);
                    ally.pos = map_.collision().moveWithSlide(ally.pos, {(dx / d) * 80.0f * dt, (dy / d) * 80.0f * dt});
                    if (std::abs(dx) > std::abs(dy)) ally.facing = (dx < 0.0f) ? 1 : 3;
                    else ally.facing = (dy < 0.0f) ? 2 : 0;
                } else if (ally.atkCooldown <= 0.0f) {
                    ally.atkCooldown = 0.95f;
                    ally.attackAnimTimer = 0.25f;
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
                m.pos = map_.collision().moveWithSlide(m.pos, {(sdx / sd) * 52.0f * dt, (sdy / sd) * 52.0f * dt});
            } else if (distSq > 26.0f * 26.0f && distSq < 144.0f * 144.0f) {
                float dx = target->pos.x - m.pos.x;
                float dy = target->pos.y - m.pos.y;
                float dist = std::sqrt(distSq);
                m.pos = map_.collision().moveWithSlide(m.pos, {(dx / dist) * 44.0f * dt, (dy / dist) * 44.0f * dt});
                if (std::abs(dx) > std::abs(dy)) m.facing = (dx < 0.0f) ? 1 : 3;
                else m.facing = (dy < 0.0f) ? 2 : 0;
            } else if (distSq <= 26.0f * 26.0f && m.atkCooldown <= 0.0f) {
                m.atkCooldown = 1.25f;
                m.attackAnimTimer = 0.30f;
                m.animTimer = 0.0f;
                if (target->invulnTimer <= 0.0f) {
                    target->invulnTimer = 0.25f;
                    bool crit = false, ev = false;
                    rngSeed_ = rngSeed_ * 1664525u + 1013904223u;
                    int dmg = computeDamage(m.stats.physDmg, target->stats.physDef, 5, target->stats.evadePct, crit, ev, rngSeed_, m.level, target->level);
                    if (floatNums_.size() >= 32) floatNums_.erase(floatNums_.begin());
                    if (ev) {
                        floatNums_.push_back({{target->pos.x, target->pos.y - 20.0f}, 0, false, false, 0.8f, true});
                    } else {
                        target->hp = std::max(0, target->hp - dmg);
                        floatNums_.push_back({{target->pos.x, target->pos.y - 20.0f}, dmg, crit, false, 0.8f, false});
                        if (target->hp == 0) {
                            target->hp = std::max(1, target->stats.maxHp / 2);
                            if (floatNums_.size() < 32) floatNums_.push_back({{target->pos.x, target->pos.y - 32.0f}, target->hp, false, true, 1.0f, false});
                        }
                    }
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
        float mdx = m.pos.x - m.prevPos.x;
        float mdy = m.pos.y - m.prevPos.y;
        bool mmoved = (mdx * mdx + mdy * mdy) > (0.08f * 0.08f);
        if (mmoved != m.isMoving) { m.isMoving = mmoved; m.animTimer = 0.0f; }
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
        if (map_.checkPortal(hero.pos, portal) && portal.destMapId != map_.mapId()) {
            if (map_.loadMap(resDir_, portal.destMapId, db_, audio_)) {
                portalCooldownSec_ = 1.5f;
                npcs_.clear();
                monsters_.clear();
                eventCombatActive_ = false;
                quests_.onEnterMap(portal.destMapId, db_);
                hero.pos = map_.collision().findNearestWalkable({portal.destX * 16.0f + 8.0f, portal.destY * 16.0f + 8.0f});
                hero.prevPos = hero.pos;
                map_.snapCamera(hero.pos, vp_);
                int ntx = static_cast<int>(std::floor(hero.pos.x / 16.0f));
                int nty = static_cast<int>(std::floor(hero.pos.y / 16.0f));
                EventTriggerContext pctx{map_.mapId(), ntx, nty, false, false, -1};
                if (events_.checkAndTriggerEvents(db_, pctx, cb)) {
                    mode_ = AppMode::Cutscene;
                } else {
                    populateMapEntities(map_.mapId());
                }
            }
        }
    }

    for (size_t i = 0; i < activeEffects_.size();) {
        activeEffects_[i].age += dt;
        if (activeEffects_[i].age >= activeEffects_[i].duration)
            activeEffects_.erase(activeEffects_.begin() + static_cast<long>(i));
        else ++i;
    }
    for (size_t i = 0; i < floatNums_.size();) {
        floatNums_[i].pos.y -= 24.0f * dt;
        floatNums_[i].ttl -= dt;
        if (floatNums_[i].ttl <= 0.0f) floatNums_.erase(floatNums_.begin() + static_cast<long>(i));
        else ++i;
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
        ok = sprites_.decodeEffectFrame(spriteId, stepIdx, img);
    } else if (packKind >= 2 && packKind <= 6) {
        pack = &sprites_.monsterPack(packKind - 2);
        cw = 72; ch = 80; fx = 36; fy = 66;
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
    uint32_t animStep = static_cast<uint32_t>(animTime_ * 6.0f);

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
        if (titleTex_ && titleW_ > 0 && titleH_ > 0) {
            r.drawTexture(titleTex_, {0.0f, 0.0f, static_cast<float>(titleW_), static_cast<float>(titleH_)},
                          {0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)},
                          false, {255, 255, 255, 255});
            r.drawRect({0.0f, static_cast<float>(vp_.logicalH) * 0.72f,
                        static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH) * 0.28f},
                       {20, 17, 15, 200});
        } else {
            r.drawRect({0, 0, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {20, 17, 15, 255});
        }
        r.drawText(static_cast<float>(vp_.logicalW) * 0.5f - 96.0f, static_cast<float>(vp_.logicalH) * 0.76f,
                   2, "INOTIA 3", {229, 169, 60, 255});
        r.drawText(static_cast<float>(vp_.logicalW) * 0.5f - 102.0f, static_cast<float>(vp_.logicalH) * 0.89f,
                   1, "CHILDREN OF CARNIA", {245, 236, 216, 255});
        return;
    }

    if (mode_ == AppMode::ClassSelect) {
        // 1:1 with STATEMAINMENU_EnterSelectClass @0xbc6a4: m134.dat stage + 6 classes in a horizontal row
        if (classSelectMap_.mapId() == 134) {
            classSelectMap_.snapCamera({160.0f, 160.0f}, vp_);
            classSelectMap_.renderGroundLayers(r, sprites_, vp_);
        } else if (titleTex_ && titleW_ > 0 && titleH_ > 0) {
            r.drawTexture(titleTex_, {0.0f, 0.0f, static_cast<float>(titleW_), static_cast<float>(titleH_)},
                          {0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)},
                          false, {255, 255, 255, 255});
        }
        r.drawRect({0, 0, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {12, 10, 8, 120});

        const float slotSpacing = static_cast<float>(vp_.logicalW) / 7.0f;
        const float rowY = static_cast<float>(vp_.logicalH) * 0.44f;
        const TextureHandle shadowTex = getSheetTex(r, sprites_.shadowSprite());
        const uint32_t selStep = static_cast<uint32_t>(animTime_ * 8.0f);
        for (int i = 0; i < 6; ++i) {
            ClassStarterInfo sci = db_.classStarterInfo(i);
            CostumeSelection scost;
            scost.slotVariant = sci.defaultCostume;
            for (uint8_t g = 0; g < 20; ++g) {
                scost.slotPalette[g] = db_.costumePaletteId(g, scost.slotVariant[g], i, false, 0);
            }
            const bool isSel = (i == selectedClassId_);
            CachedSprite scs = getAnimSprite(r, 0, isSel ? 1 : 0, i,
                                             sci.showcaseWeaponId, sci.showcaseOffhandId,
                                             4, 0, 0, isSel ? selStep : 0, -1, &scost);
            const float px = std::round(static_cast<float>(i + 1) * slotSpacing);
            if (isSel) {
                r.drawRect({px - 24.0f, rowY - 46.0f, 48.0f, 54.0f}, {229, 169, 60, 48});
                r.drawBorder({px - 24.0f, rowY - 46.0f, 48.0f, 54.0f}, 1.5f, {229, 169, 60, 255});
            }
            if (shadowTex) {
                r.drawTexture(shadowTex, {0.0f, 0.0f, 16.0f, 12.0f},
                              {std::round(px - 7.0f * 1.2f), std::round(rowY - 6.0f * 1.2f), 19.0f, 14.0f},
                              false, {255, 255, 255, 128});
            }
            if (scs.tex && scs.w > 0 && scs.h > 0) {
                float sc = isSel ? 1.35f : 1.1f;
                float dw = std::round(static_cast<float>(scs.w) * sc);
                float dh = std::round(static_cast<float>(scs.h) * sc);
                r.drawTexture(scs.tex, {0.0f, 0.0f, static_cast<float>(scs.w), static_cast<float>(scs.h)},
                              {std::round(px - scs.ax * sc), std::round(rowY - scs.ay * sc), dw, dh}, false,
                              isSel ? Color{255, 255, 255, 255} : Color{190, 185, 175, 220});
            }
        }

        ClassStarterInfo ci = db_.classStarterInfo(selectedClassId_);
        const float boxX = 18.0f;
        const float boxW = static_cast<float>(vp_.logicalW) - 36.0f;
        const float boxH = 114.0f;
        const float boxY = static_cast<float>(vp_.logicalH) - boxH - 12.0f;
        r.drawRect({boxX, boxY, boxW, boxH}, {33, 28, 24, 242});
        r.drawBorder({boxX, boxY, boxW, boxH}, 2.0f, {229, 169, 60, 255});
        r.drawText(boxX + 14.0f, boxY + 10.0f, 2, ci.name, {229, 169, 60, 255});
        std::string statLine = "STR " + std::to_string(ci.str) + "  DEX " + std::to_string(ci.dex) +
                               "  VIT " + std::to_string(ci.vit) + "  INT " + std::to_string(ci.intel) +
                               "  MEN " + std::to_string(ci.men);
        r.drawText(boxX + 14.0f, boxY + 34.0f, 1, statLine, {245, 236, 216, 255});
        r.drawText(boxX + 14.0f, boxY + 48.0f, 1, "SKILL: " + db_.actName(ci.starterActId), {110, 210, 235, 255});
        {
            size_t pos = 0;
            float ly = boxY + 64.0f;
            int lines = 0;
            const size_t maxCols = 62;
            while (pos < ci.desc.size() && lines < 3) {
                size_t end = std::min(ci.desc.size(), pos + maxCols);
                if (end < ci.desc.size()) {
                    size_t sp = ci.desc.rfind(' ', end);
                    if (sp != std::string::npos && sp > pos) end = sp;
                }
                r.drawText(boxX + 14.0f, ly, 1, ci.desc.substr(pos, end - pos), {195, 182, 162, 255});
                ly += 11.0f; ++lines; pos = end;
                while (pos < ci.desc.size() && ci.desc[pos] == ' ') ++pos;
            }
        }
        r.drawText(boxX + 14.0f, boxY + boxH - 14.0f, 1, "D-PAD: CLASS   A: START   B: BACK", {180, 220, 170, 255});
        return;
    }

    map_.renderGroundLayers(r, sprites_, vp_);
    const WorldView wv = map_.computeWorldView(vp_);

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
        drawList.push_back({sk, pr.tex, {0.0f, 0.0f, pr.dstW, pr.dstH},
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
        MonsterDataInfo ms = db_.monsterStats(m.refId);
        CostumeSelection cost;
        cost.slotVariant = ms.costume;
        uint8_t actKind = (m.attackAnimTimer > 0.0f) ? 2 : (m.isMoving ? 1 : 0);
        uint32_t step = static_cast<uint32_t>(m.animTimer * (m.attackAnimTimer > 0.0f ? 10.0f : 6.0f));
        CachedSprite cs = getAnimSprite(r, ms.animTypeId, actKind, 0, 0, 0,
                                        ms.displayType, ms.displayInfo, m.facing, step, ms.paletteId,
                                        (ms.displayType == 3 || ms.displayType == 4) ? &cost : nullptr);
        if (!cs.tex && actKind != 0) {
            cs = getAnimSprite(r, ms.animTypeId, 0, 0, 0, 0,
                               ms.displayType, ms.displayInfo, m.facing, step, ms.paletteId,
                               (ms.displayType == 3 || ms.displayType == 4) ? &cost : nullptr);
        }
        float cx = (m.pos.x - wv.camX) * wv.scale;
        float cy = (m.pos.y - wv.camY) * wv.scale;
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
        uint8_t actKind = (p.actorActionTimer > 0.0f) ? p.actorActionOverride
                        : ((p.attackAnimTimer > 0.0f) ? 2 : (p.isMoving ? 1 : 0));
        uint32_t step = static_cast<uint32_t>(p.animTimer * (p.isMoving ? 8.0f : (p.attackAnimTimer > 0.0f ? 12.0f : 4.0f)));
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

    map_.renderOverlayLayers(r, sprites_, vp_);

    if (mapEffectMode_ == 1) {
        r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {18, 22, 38, 42});
    }

    for (const auto& ef : activeEffects_) {
        uint32_t step = static_cast<uint32_t>((ef.age / ef.duration) * 6.0f);
        CachedSprite cs = getEntitySprite(r, 1, ef.effectId, step);
        if (cs.tex && cs.w > 0 && cs.h > 0) {
            float cx = (ef.pos.x - wv.camX) * wv.scale;
            float cy = (ef.pos.y - wv.camY) * wv.scale;
            r.drawTexture(cs.tex, {0.0f, 0.0f, static_cast<float>(cs.w), static_cast<float>(cs.h)},
                          {cx - cs.ax * wv.scale, cy - (cs.ay + 8.0f) * wv.scale, cs.w * wv.scale, cs.h * wv.scale},
                          false, {255, 255, 255, 220});
        }
    }

    for (const auto& fn : floatNums_) {
        std::string txt = fn.evade ? "MISS" : std::to_string(fn.value);
        Color col = fn.evade ? Color{150, 225, 255, 255}
                  : (fn.heal ? Color{110, 240, 130, 255}
                  : (fn.crit ? Color{255, 215, 70, 255} : Color{255, 255, 255, 255}));
        r.drawText((fn.pos.x - wv.camX) * wv.scale, (fn.pos.y - wv.camY) * wv.scale, 1, txt, col);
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

    if (mode_ == AppMode::Cutscene) {
        if (!events_.choices.empty()) {
            const float cw = 260.0f;
            const float ch = 18.0f * static_cast<float>(events_.choices.size()) + 16.0f;
            const float cx = (static_cast<float>(vp_.logicalW) - cw) * 0.5f;
            const float cy = (static_cast<float>(vp_.logicalH) - ch) * 0.5f;
            r.drawRect({cx, cy, cw, ch}, {20, 17, 15, 240});
            r.drawBorder({cx, cy, cw, ch}, 2.0f, {229, 169, 60, 255});
            for (size_t i = 0; i < events_.choices.size(); ++i) {
                bool sel = (static_cast<int>(i) == events_.selectedChoiceIdx);
                float iy = cy + 8.0f + static_cast<float>(i) * 18.0f;
                if (sel) {
                    r.drawRect({cx + 6.0f, iy - 2.0f, cw - 12.0f, 16.0f}, {229, 169, 60, 72});
                    r.drawBorder({cx + 6.0f, iy - 2.0f, cw - 12.0f, 16.0f}, 1.0f, {229, 169, 60, 255});
                }
                r.drawText(cx + 14.0f, iy + 2.0f, 1, events_.choices[i],
                           sel ? Color{229, 169, 60, 255} : Color{245, 236, 216, 255});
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

void GameApp::drawSpeechBubble(IRender2D& r, float anchorX, float anchorY,
                               const std::string& speakerName,
                               const std::vector<std::string>& lines,
                               bool showNextIndicator,
                               float maxBottomY) const {
    // 1:1 DrawSpeechBubble @0x0ab69c using UI1.png IMGSYS[2][55..60]
    size_t maxLen = speakerName.size();
    for (const auto& ln : lines) maxLen = std::max(maxLen, ln.size());
    const float maxBw = std::min(240.0f, static_cast<float>(vp_.logicalW) - 24.0f);
    const float bw = std::floor(std::clamp(static_cast<float>(maxLen) * 6.0f + 22.0f, 52.0f, maxBw));
    const float headerH = speakerName.empty() ? 0.0f : 12.0f;
    const float bodyH = static_cast<float>(std::max<size_t>(1, lines.size())) * 11.0f;
    const float bh = std::floor(headerH + bodyH + 14.0f);

    const float rawBx = anchorX - bw * 0.5f;
    const float rawBy = anchorY - 38.0f - bh - 12.0f;
    const float bx = std::floor(std::clamp(rawBx, 10.0f, std::max(10.0f, static_cast<float>(vp_.logicalW) - bw - 10.0f)));
    const float maxBy = std::max(10.0f, maxBottomY - bh - 14.0f);
    const float by = std::floor(std::clamp(rawBy, 10.0f, maxBy));
    const float tailX = std::floor(std::clamp(anchorX - 5.0f, bx + 10.0f, bx + bw - 20.0f));

    // Cream-white translucent fill (0xccffffff)
    r.drawRect({bx + 3.0f, by + 3.0f, bw - 6.0f, bh - 6.0f}, {255, 255, 255, 230});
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
        r.drawTexture(tUi1, {212.0f, 26.0f, 10.0f, 14.0f}, {tailX, by + bh - 3.0f, 10.0f, 14.0f}, false, {255, 255, 255, 255});
    } else {
        r.drawBorder({bx, by, bw, bh}, 1.5f, {70, 58, 46, 255});
    }

    float ly = by + 7.0f;
    if (!speakerName.empty()) {
        r.drawText(bx + 10.0f, ly, 1, speakerName, {110, 69, 24, 255});
        ly += 12.0f;
    }
    for (const auto& ln : lines) {
        r.drawText(bx + 10.0f, ly, 1, ln, {20, 17, 15, 255});
        ly += 11.0f;
    }
    if (showNextIndicator) {
        float bob = std::floor(std::sin(animTime_ * 6.0f) * 1.5f);
        r.drawText(bx + bw - 14.0f, by + bh - 12.0f + bob, 1, "v", {176, 98, 22, 255});
    }
}

void GameApp::drawStoryDialog(IRender2D& r, const WorldView& wv) const {
    if (events_.isCenterNarration) {
        // 1:1 EVTSYSTEM_DrawTellCenter @0x086c50
        const float bw = static_cast<float>(vp_.logicalW) - 56.0f;
        const int maxCols = std::max(24, static_cast<int>((bw - 24.0f) / 6.0f));
        auto lines = wrapDialogLines(events_.dialogText, maxCols, 5);
        const float bh = std::max(64.0f, static_cast<float>(lines.size()) * 13.0f + 34.0f);
        const float by = std::floor(static_cast<float>(vp_.logicalH) * 0.33f - bh * 0.25f);
        r.drawRect({0.0f, by, static_cast<float>(vp_.logicalW), bh}, {10, 8, 7, 195});
        float ly = by + 12.0f;
        for (const auto& ln : lines) {
            float lw = static_cast<float>(ln.size()) * 6.0f;
            float lx = std::floor((static_cast<float>(vp_.logicalW) - lw) * 0.5f);
            r.drawText(lx, ly, 1, ln, {245, 236, 216, 255});
            ly += 13.0f;
        }
        float bob = std::floor(std::sin(animTime_ * 6.0f) * 1.5f);
        r.drawText(std::floor(static_cast<float>(vp_.logicalW) - 72.0f), by + bh - 14.0f + bob, 1, "[A]", {229, 169, 60, 255});
        return;
    }

    const PortraitDrawSpec ps = db_.portraitSpecForChar(events_.activeSpeakerType,
                                                        events_.activeSpeakerId,
                                                        events_.activeDialogEmotion);
    Vec2 spkWorld{};
    const bool hasSpkPos = findSpeakerWorldPos(events_.activeSpeakerType, events_.activeSpeakerId, spkWorld);
    const float spkSx = (spkWorld.x - wv.camX) * wv.scale;
    const float spkSy = (spkWorld.y - wv.camY) * wv.scale;
    const bool spkVisible = hasSpkPos && spkSx >= -16.0f && spkSx <= static_cast<float>(vp_.logicalW) + 16.0f &&
                            spkSy >= -16.0f && spkSy <= static_cast<float>(vp_.logicalH) + 16.0f;

    // Speaker without portrait standing on screen -> full 1:1 anchored speech bubble
    if (!ps.valid && spkVisible) {
        const int maxCols = std::max(18, std::min(36, (vp_.logicalW - 48) / 6));
        auto lines = wrapDialogLines(events_.dialogText, maxCols, 4);
        drawSpeechBubble(r, spkSx, spkSy, events_.speaker, lines, true, static_cast<float>(vp_.logicalH) - 12.0f);
        return;
    }

    // 1:1 EVTSYSTEM_DrawDialog @0x086c9c using UI3[22], UI3[20/21], Quest.png [6][64], and PORTRAITBASE
    const float ds = std::min(1.0f, static_cast<float>(vp_.logicalW) / 480.0f);
    const float panelH = std::floor(131.0f * ds);
    const float panelY = std::floor(static_cast<float>(vp_.logicalH) - panelH);
    const TextureHandle tUi3 = getSheetTex(r, sprites_.ui3Sheet());
    if (tUi3 && sprites_.ui3Rects().size() > 22) {
        const auto& fr = sprites_.ui3Rects()[22];
        r.drawTexture(tUi3, {static_cast<float>(fr.x), static_cast<float>(fr.y),
                             static_cast<float>(fr.w), static_cast<float>(fr.h)},
                      {0.0f, panelY, static_cast<float>(vp_.logicalW), panelH}, false, {255, 255, 255, 255});
    } else {
        r.drawRect({0.0f, panelY, static_cast<float>(vp_.logicalW), panelH}, {20, 17, 15, 235});
        r.drawBorder({0.0f, panelY, static_cast<float>(vp_.logicalW), panelH}, 2.0f, {229, 169, 60, 255});
    }

    const bool isLeftHero = (events_.activeSpeakerType == 0) ||
                            (events_.activeSpeakerType == 2 && events_.activeSpeakerId == 283 && prologueBlockActive_);
    if (ps.valid) {
        const RgbaImage* sheet = nullptr;
        PngiRecord baseRect{};
        if (sprites_.getPortraitPiece(ps.sheetIdx, ps.basePieceIdx, sheet, baseRect) && sheet && sheet->valid()) {
            const TextureHandle ptex = getSheetTex(r, *sheet);
            if (ptex) {
                const float pScale = ds * 0.62f;
                const float pw = std::round(static_cast<float>(baseRect.w) * pScale);
                const float ph = std::round(static_cast<float>(baseRect.h) * pScale);
                const float px = isLeftHero ? 0.0f : std::round(static_cast<float>(vp_.logicalW) - pw);
                const float py = std::round(static_cast<float>(vp_.logicalH) - ph);
                r.drawTexture(ptex, {static_cast<float>(baseRect.x), static_cast<float>(baseRect.y),
                                     static_cast<float>(baseRect.w), static_cast<float>(baseRect.h)},
                              {px, py, pw, ph}, !isLeftHero, {255, 255, 255, 255});
                if (ps.exprPieceIdx >= 0) {
                    const RgbaImage* esheet = nullptr;
                    PngiRecord exprRect{};
                    if (sprites_.getPortraitPiece(ps.sheetIdx, ps.exprPieceIdx, esheet, exprRect) && esheet == sheet) {
                        const float ew = std::round(static_cast<float>(exprRect.w) * pScale);
                        const float eh = std::round(static_cast<float>(exprRect.h) * pScale);
                        const float dx = static_cast<float>(baseRect.anchorX - exprRect.anchorX) * pScale;
                        const float dy = static_cast<float>(baseRect.anchorY - exprRect.anchorY) * pScale;
                        const float ex = isLeftHero ? std::round(px + dx) : std::round(px + pw - dx - ew);
                        const float ey = std::round(py + dy);
                        r.drawTexture(ptex, {static_cast<float>(exprRect.x), static_cast<float>(exprRect.y),
                                             static_cast<float>(exprRect.w), static_cast<float>(exprRect.h)},
                                      {ex, ey, ew, eh}, !isLeftHero, {255, 255, 255, 255});
                    }
                }
            }
        }
        if (tUi3 && sprites_.ui3Rects().size() > 21) {
            const int tabIdx = isLeftHero ? 21 : 20;
            const auto& tr = sprites_.ui3Rects()[tabIdx];
            const float tw = std::round(static_cast<float>(tr.w) * ds);
            const float th = std::round(static_cast<float>(tr.h) * ds);
            const float tx = isLeftHero ? std::round(86.0f * ds)
                                        : std::round(static_cast<float>(vp_.logicalW) - (480.0f - 155.0f) * ds);
            const float ty = std::round(static_cast<float>(vp_.logicalH) - th);
            r.drawTexture(tUi3, {static_cast<float>(tr.x), static_cast<float>(tr.y),
                                 static_cast<float>(tr.w), static_cast<float>(tr.h)},
                          {tx, ty, tw, th}, false, {255, 255, 255, 255});
        }
    }

    const float textX = ps.valid ? (isLeftHero ? std::floor(170.0f * ds) : std::floor(14.0f * ds)) : 18.0f;
    const float textW = ps.valid ? (isLeftHero ? (static_cast<float>(vp_.logicalW) - textX - 16.0f)
                                               : (static_cast<float>(vp_.logicalW) - 170.0f * ds - 14.0f))
                                 : (static_cast<float>(vp_.logicalW) - 36.0f);

    if (const TextureHandle tQuest = getSheetTex(r, sprites_.questSheet())) {
        r.drawTexture(tQuest, {268.0f, 409.0f, 201.0f, 8.0f},
                      {textX - 3.0f, std::floor(static_cast<float>(vp_.logicalH) - 71.0f * ds),
                       std::min(201.0f * ds, textW), std::round(8.0f * ds)},
                      false, {255, 255, 255, 255});
    }
    if (!events_.speaker.empty()) {
        r.drawText(textX, std::floor(static_cast<float>(vp_.logicalH) - 92.0f * ds), 1, events_.speaker, {255, 215, 110, 255});
    }
    const int maxCols = std::max(18, static_cast<int>(textW / 6.0f));
    auto lines = wrapDialogLines(events_.dialogText, maxCols, 4);
    float ly = std::floor(static_cast<float>(vp_.logicalH) - 58.0f * ds);
    for (const auto& ln : lines) {
        r.drawText(textX, ly, 1, ln, {245, 236, 216, 255});
        ly += 12.0f;
    }
    float bob = std::floor(std::sin(animTime_ * 6.0f) * 1.5f);
    r.drawText(textX + textW - 22.0f, std::floor(static_cast<float>(vp_.logicalH) - 16.0f) + bob, 1, "[A]", {229, 169, 60, 255});

    if (spkVisible && !events_.speaker.empty()) {
        drawSpeechBubble(r, spkSx, spkSy, events_.speaker, {}, false, panelY);
    }
}

void GameApp::renderPauseMenu(IRender2D& r) const {
    // 1:1 TouchUIView Pause Menu using verified original atlas rects from libgame.so IMGSYS_GetLoc
    const float uiScale = std::min(1.15f, std::min(static_cast<float>(vp_.logicalW) / 480.0f,
                                                   static_cast<float>(vp_.logicalH) / 320.0f));
    const float ox = std::floor((static_cast<float>(vp_.logicalW) - 480.0f * uiScale) * 0.5f);
    const float oy = std::floor((static_cast<float>(vp_.logicalH) - 320.0f * uiScale) * 0.5f);
    auto R = [&](float x, float y, float w, float h) -> Rect {
        return {ox + x * uiScale, oy + y * uiScale, w * uiScale, h * uiScale};
    };

    r.drawRect({0.0f, 0.0f, static_cast<float>(vp_.logicalW), static_cast<float>(vp_.logicalH)}, {8, 6, 5, 165});

    const TextureHandle tUi1 = getSheetTex(r, sprites_.ui1Sheet());
    const TextureHandle tUi2 = getSheetTex(r, sprites_.ui2Sheet());
    const TextureHandle tQuest = getSheetTex(r, sprites_.questSheet());
    const TextureHandle tItem1 = getSheetTex(r, sprites_.itemIcons1());
    const TextureHandle tItem2 = getSheetTex(r, sprites_.itemIcons2());
    const TextureHandle tSkill = getSheetTex(r, sprites_.skillIcons());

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
        // STATUS (TouchUIView_DrawStatus)
        if (tUi2) r.drawTexture(tUi2, {102.0f, 108.0f, 132.0f, 79.0f}, R(56.0f, 52.0f, 118.0f, 96.0f), false, {255, 255, 255, 255});
        drawHeroPreview(115.0f, 128.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 36.0f * uiScale, 1, m.name + "  Lv." + std::to_string(m.level), {229, 169, 60, 255});
        r.drawText(ox + 186.0f * uiScale, oy + 50.0f * uiScale, 1, db_.className(m.classId), {220, 210, 195, 255});

        r.drawText(ox + 186.0f * uiScale, oy + 78.0f * uiScale, 1, "HP " + std::to_string(m.hp) + "/" + std::to_string(m.stats.maxHp), {255, 160, 150, 255});
        drawGauge(186.0f, 90.0f, 185.0f, static_cast<float>(m.hp) / std::max(1, m.stats.maxHp), 506.0f);
        r.drawText(ox + 186.0f * uiScale, oy + 99.0f * uiScale, 1, "MP " + std::to_string(m.mp) + "/" + std::to_string(m.stats.maxMp), {140, 200, 255, 255});
        drawGauge(186.0f, 111.0f, 185.0f, static_cast<float>(m.mp) / std::max(1, m.stats.maxMp), 499.0f);
        const uint32_t nextExp = std::max(1u, nextExpForLevel(m.level));
        r.drawText(ox + 186.0f * uiScale, oy + 120.0f * uiScale, 1, "EXP " + std::to_string(m.exp) + "/" + std::to_string(nextExp), {245, 220, 120, 255});
        drawGauge(186.0f, 132.0f, 185.0f, static_cast<float>(m.exp) / static_cast<float>(nextExp), 492.0f);

        static const char* kStatNames[5] = {"STR", "DEX", "VIT", "INT", "MEN"};
        const int statVals[5] = {m.baseStats.str + m.bonusStats.str, m.baseStats.dex + m.bonusStats.dex,
                                 m.baseStats.vit + m.bonusStats.vit, m.baseStats.intel + m.bonusStats.intel,
                                 m.baseStats.men + m.bonusStats.men};
        r.drawText(ox + 58.0f * uiScale, oy + 156.0f * uiScale, 1, "PTS: " + std::to_string(m.statPoints), {229, 169, 60, 255});
        for (int s = 0; s < 5; ++s) {
            const float sy = 170.0f + static_cast<float>(s) * 16.0f;
            const bool sel = (s == pauseCursor_);
            if (sel) r.drawRect(R(56.0f, sy - 2.0f, 118.0f, 14.0f), {229, 169, 60, 72});
            r.drawText(ox + 60.0f * uiScale, oy + sy * uiScale, 1,
                       std::string(kStatNames[s]) + "  " + std::to_string(statVals[s]),
                       sel ? Color{255, 235, 160, 255} : Color{245, 236, 216, 255});
            if (m.statPoints > 0 && tUi1) {
                r.drawTexture(tUi1, {2.0f, 2.0f, 30.0f, 30.0f}, R(156.0f, sy - 2.0f, 13.0f, 13.0f), false, {255, 255, 255, 255});
            }
        }
        r.drawText(ox + 188.0f * uiScale, oy + 156.0f * uiScale, 1, "DMG: " + std::to_string(m.stats.physDmg), {245, 236, 216, 255});
        r.drawText(ox + 286.0f * uiScale, oy + 156.0f * uiScale, 1, "M.DMG: " + std::to_string(m.stats.magDmg), {180, 220, 255, 255});
        r.drawText(ox + 188.0f * uiScale, oy + 174.0f * uiScale, 1, "DEF: " + std::to_string(m.stats.physDef), {245, 236, 216, 255});
        r.drawText(ox + 286.0f * uiScale, oy + 174.0f * uiScale, 1, "M.DEF: " + std::to_string(m.stats.magDef), {180, 220, 255, 255});
        r.drawText(ox + 188.0f * uiScale, oy + 192.0f * uiScale, 1, "CRT: " + std::to_string(static_cast<int>(m.stats.critPct)) + "%", {255, 210, 110, 255});
        r.drawText(ox + 286.0f * uiScale, oy + 192.0f * uiScale, 1, "EVD: " + std::to_string(static_cast<int>(m.stats.evadePct)) + "%", {150, 235, 170, 255});
        r.drawText(ox + 188.0f * uiScale, oy + 220.0f * uiScale, 1, "GOLD: " + std::to_string(inventory_.gold), {229, 169, 60, 255});
    } else if (pauseTab_ == 1) {
        // EQUIP (TouchUIView_DrawEquip)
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
        r.drawText(ox + 230.0f * uiScale, oy + 32.0f * uiScale, 1, "BAG (" + std::to_string(inventory_.bag.size()) + ")", {229, 169, 60, 255});
        for (int b = 0; b < 12; ++b) {
            const float bx = 228.0f + static_cast<float>(b % 4) * 39.0f;
            const float by = 48.0f + static_cast<float>(b / 4) * 38.0f;
            const bool sel = (pauseDetailOpen_ && b == pauseCursor_);
            if (tUi1) {
                r.drawTexture(tUi1, sel ? Rect{464.0f, 2.0f, 37.0f, 34.0f} : Rect{101.0f, 2.0f, 37.0f, 34.0f},
                              R(bx, by, 37.0f, 34.0f), false, {255, 255, 255, 255});
            }
            if (b < static_cast<int>(inventory_.bag.size())) {
                drawItemIcon(inventory_.bag[b].itemId, bx + 4.0f, by + 3.0f, 28.0f);
                if (inventory_.bag[b].count > 1) {
                    r.drawText(ox + (bx + 20.0f) * uiScale, oy + (by + 23.0f) * uiScale, 1, std::to_string(inventory_.bag[b].count), {255, 240, 140, 255});
                }
            }
            if (sel && tUi1) r.drawTexture(tUi1, {464.0f, 39.0f, 43.0f, 40.0f}, R(bx - 3.0f, by - 3.0f, 43.0f, 40.0f), false, {255, 255, 255, 255});
        }
        uint16_t inspId = (!pauseDetailOpen_) ? inventory_.equipped[ci][pauseCursor_]
                        : ((pauseCursor_ < static_cast<int>(inventory_.bag.size())) ? inventory_.bag[pauseCursor_].itemId : 0);
        r.drawText(ox + 56.0f * uiScale, oy + 210.0f * uiScale, 1,
                   inspId > 0 ? db_.itemName(inspId) : "Empty Slot", {245, 236, 216, 255});
        r.drawText(ox + 56.0f * uiScale, oy + 228.0f * uiScale, 1,
                   "GOLD: " + std::to_string(inventory_.gold) + "   A: " + (pauseDetailOpen_ ? "EQUIP/USE" : "UNEQUIP/BAG"),
                   {229, 169, 60, 255});
    } else if (pauseTab_ == 2) {
        // SKILL (TouchUIView_DrawSkill)
        const auto& skills = db_.activeSkillsForClass(static_cast<uint8_t>(m.classId));
        r.drawText(ox + 58.0f * uiScale, oy + 32.0f * uiScale, 1, db_.className(m.classId) + " Skills", {229, 169, 60, 255});
        for (size_t i = 0; i < std::min<size_t>(skills.size(), 8); ++i) {
            const float sx = 58.0f + static_cast<float>(i % 4) * 82.0f;
            const float sy = 52.0f + static_cast<float>(i / 4) * 62.0f;
            const bool sel = (static_cast<int>(i) == pauseCursor_);
            if (tUi2) {
                r.drawTexture(tUi2, sel ? Rect{144.0f, 2.0f, 39.0f, 36.0f} : Rect{102.0f, 2.0f, 39.0f, 36.0f},
                              R(sx, sy, 39.0f, 36.0f), false, {255, 255, 255, 255});
                if (sel) r.drawTexture(tUi2, {102.0f, 41.0f, 48.0f, 46.0f}, R(sx - 5.0f, sy - 5.0f, 48.0f, 46.0f), false, {255, 255, 255, 255});
            }
            if (tSkill) {
                int aidx = db_.skillAtlasIndexForAct(skills[i].actId);
                if (aidx >= 0) {
                    r.drawTexture(tSkill, {static_cast<float>((aidx % 16) * 32), static_cast<float>((aidx / 16) * 32), 32.0f, 32.0f},
                                  R(sx + 4.0f, sy + 2.0f, 31.0f, 31.0f), false, {255, 255, 255, 255});
                }
            }
            r.drawText(ox + sx * uiScale, oy + (sy + 40.0f) * uiScale, 1, skills[i].name.substr(0, 11),
                       sel ? Color{229, 169, 60, 255} : Color{230, 220, 200, 255});
        }
        if (pauseCursor_ < static_cast<int>(skills.size())) {
            const auto& sk = skills[pauseCursor_];
            r.drawText(ox + 58.0f * uiScale, oy + 190.0f * uiScale, 1,
                       sk.name + "  MP:" + std::to_string(sk.mpCost) + "  Lv:" + std::to_string(sk.unlockLevel),
                       {140, 220, 245, 255});
            r.drawText(ox + 58.0f * uiScale, oy + 210.0f * uiScale, 1,
                       "A: Bind to Shortcut Slot " + std::to_string((pauseSubCursor_ % 6) + 1), {229, 169, 60, 255});
        }
    } else if (pauseTab_ == 3) {
        // PARTY (TouchUIView_DrawParty)
        for (int i = 0; i < 3; ++i) {
            const float cy = 38.0f + static_cast<float>(i) * 68.0f;
            const bool sel = (i == pauseCursor_);
            if (tUi2) {
                r.drawTexture(tUi2, {102.0f, 108.0f, 132.0f, 79.0f}, R(56.0f, cy, 326.0f, 60.0f), false,
                              sel ? Color{255, 250, 230, 255} : Color{210, 200, 185, 235});
            }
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
            r.drawText(ox + 114.0f * uiScale, oy + (cy + 10.0f) * uiScale, 1,
                       pm.name + "  Lv." + std::to_string(pm.level) + (i == activePartyIdx_ ? " [LEADER]" : ""),
                       i == activePartyIdx_ ? Color{229, 169, 60, 255} : Color{245, 236, 216, 255});
            drawGauge(114.0f, cy + 28.0f, 150.0f, static_cast<float>(pm.hp) / std::max(1, pm.stats.maxHp), 506.0f);
            drawGauge(114.0f, cy + 40.0f, 150.0f, static_cast<float>(pm.mp) / std::max(1, pm.stats.maxMp), 499.0f);
            if (tUi2) {
                r.drawTexture(tUi2, (i == activePartyIdx_) ? Rect{186.0f, 49.0f, 102.0f, 26.0f} : Rect{186.0f, 20.0f, 102.0f, 26.0f},
                              R(276.0f, cy + 18.0f, 96.0f, 26.0f), false, {255, 255, 255, 255});
            }
            r.drawText(ox + 292.0f * uiScale, oy + (cy + 27.0f) * uiScale, 1,
                       (i == activePartyIdx_) ? "ACTIVE" : "LEAD (A)", {255, 245, 220, 255});
        }
    } else if (pauseTab_ == 4) {
        // QUEST (TouchUIView_DrawQuest)
        if (tQuest) r.drawTexture(tQuest, {2.0f, 168.0f, 168.0f, 233.0f}, R(52.0f, 30.0f, 338.0f, 216.0f), false, {255, 255, 255, 220});
        if (quests_.active.empty()) {
            r.drawText(ox + 150.0f * uiScale, oy + 128.0f * uiScale, 1, "No active quests.", {220, 210, 195, 255});
        } else {
            for (size_t i = 0; i < std::min<size_t>(quests_.active.size(), 6); ++i) {
                const auto& q = quests_.active[i];
                QuestMetaInfo meta = db_.questMeta(q.questId);
                const float qy = 40.0f + static_cast<float>(i) * 32.0f;
                const bool sel = (static_cast<int>(i) == pauseCursor_);
                if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(58.0f, qy - 4.0f, 326.0f, 30.0f), false, {255, 255, 255, 255});
                r.drawText(ox + 68.0f * uiScale, oy + (qy + 5.0f) * uiScale, 1,
                           meta.title.substr(0, 34) + (q.complete ? " [DONE]" : ""),
                           q.complete ? Color{110, 235, 140, 255} : Color{245, 236, 216, 255});
            }
            if (pauseDetailOpen_ && pauseCursor_ < static_cast<int>(quests_.active.size())) {
                const auto& q = quests_.active[pauseCursor_];
                QuestMetaInfo meta = db_.questMeta(q.questId);
                if (tQuest) r.drawTexture(tQuest, {173.0f, 168.0f, 332.0f, 266.0f}, R(62.0f, 32.0f, 318.0f, 212.0f), false, {255, 255, 255, 255});
                r.drawText(ox + 82.0f * uiScale, oy + 48.0f * uiScale, 1, meta.title.substr(0, 36), {229, 169, 60, 255});
                for (size_t oi = 0; oi < std::min<size_t>(meta.objectives.size(), 3); ++oi) {
                    const auto& obj = meta.objectives[oi];
                    std::string nm = (meta.completeType == 4) ? db_.monsterName(obj.targetId) : db_.itemName(obj.targetId);
                    if (nm.empty()) nm = meta.title;
                    uint16_t cur = (meta.completeType == 4) ? q.objProgress[oi] : static_cast<uint16_t>(inventory_.itemCount(obj.targetId));
                    r.drawText(ox + 82.0f * uiScale, oy + (70.0f + oi * 14.0f) * uiScale, 1,
                               nm.substr(0, 24) + " " + std::to_string(cur) + "/" + std::to_string(std::max<int>(1, obj.requiredCount)),
                               {245, 236, 216, 255});
                }
                r.drawText(ox + 82.0f * uiScale, oy + 220.0f * uiScale, 1, "B / A: CLOSE DETAIL", {229, 169, 60, 255});
            }
        }
    } else {
        // SYSTEM (TouchUIView_DrawSystem)
        if (tQuest) r.drawTexture(tQuest, {2.0f, 168.0f, 168.0f, 233.0f}, R(52.0f, 30.0f, 338.0f, 216.0f), false, {255, 255, 255, 220});
        const char* sysItems[5] = {
            "Save Game (Slot 1)",
            "Load Game (Slot 1)",
            (gameSpeed_ == 1) ? "Game Speed: 1x" : (gameSpeed_ == 2 ? "Game Speed: 2x" : "Game Speed: 3x"),
            (languageId_ == 0) ? "Language: English" : "Language: Francais",
            "Return to Title",
        };
        for (int s = 0; s < 5; ++s) {
            const float sy = 44.0f + static_cast<float>(s) * 34.0f;
            const bool sel = (s == pauseCursor_);
            if (sel && tQuest) r.drawTexture(tQuest, {148.0f, 332.0f, 310.0f, 37.0f}, R(60.0f, sy - 4.0f, 322.0f, 30.0f), false, {255, 255, 255, 255});
            r.drawText(ox + 78.0f * uiScale, oy + (sy + 5.0f) * uiScale, 1, sysItems[s],
                       sel ? Color{229, 169, 60, 255} : Color{245, 236, 216, 255});
        }
        r.drawText(ox + 78.0f * uiScale, oy + 224.0f * uiScale, 1, "A: SELECT   L2: CHAR   R1: TAB   B: RESUME", {220, 210, 195, 255});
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
    map_.loadMap(resDir_, st.mapId, db_, audio_);
    party_ = st.party;
    partyPresent_ = st.partyPresent;
    inventory_ = st.inventory;
    shortcutPage_ = st.shortcutPage;
    activePartyIdx_ = std::clamp(st.activePartyIdx, 0, 2);
    if (!partyPresent_[activePartyIdx_]) activePartyIdx_ = 0;
    quests_.active = st.quests;
    quests_.completed.clear();
    for (uint16_t q : st.completedQuests) quests_.completed.insert(q);
    events_.flags.clear();
    for (uint16_t f : st.storyFlags) events_.flags.insert(f);
    events_.completedEvents.clear();
    for (uint16_t ev : st.completedEvents) events_.completedEvents.insert(ev);
    persistentNpcs_ = st.persistentNpcs;
    npcs_.clear();
    monsters_.clear();
    eventCombatActive_ = false;
    party_[activePartyIdx_].pos = map_.collision().findNearestWalkable({st.heroX, st.heroY});
    party_[activePartyIdx_].prevPos = party_[activePartyIdx_].pos;
    recomputePartyStats();
    populateMapEntities(map_.mapId());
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
    if (events_.skippable) {
        auto cb = makeEventCallbacks();
        events_.skipIfAllowed(db_, cb);
        if (!events_.active) onCutsceneEnded(0.5f);
    }
}

void GameApp::setLanguage(int langId) {
    languageId_ = langId;
    fonts_.loadLanguage(resDir_, langId);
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
