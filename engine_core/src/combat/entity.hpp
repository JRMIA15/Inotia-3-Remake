#pragma once

#include "engine_types.hpp"
#include "stats_formula.hpp"
#include "shortcut_bar.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace inotia3::native {

enum class EntityKind : uint8_t {
    Hero,
    Ally,
    Monster,
    Npc,
    Boss,
};

enum class CharState : uint8_t {
    Idle = 0,
    Walk,
    Attack,
    SkillCast,
    SkillChannel,
    Hitstun,
    Knockback,
    Dead,
    EventPose,
};

struct ActiveBuff {
    uint16_t buffId = 0;
    uint8_t skillLevel = 1;
    std::string name;
    bool isDebuff = false;
    float remainingSec = 0.0f;
    float durationSec = 1.0f;
};

struct FloatingNumber {
    Vec2 pos{};
    int value = 0;
    bool crit = false;
    bool heal = false;
    float ttl = 0.9f;
    bool evade = false;
    CombatOutcome outcome = CombatOutcome::Normal;
    bool isPartyHit = false;
    float maxTtl = 0.9f;
};

struct Entity {
    uint32_t id = 0;
    EntityKind kind = EntityKind::Monster;
    uint16_t refId = 0; // monsterId / npcId / charId
    int classId = 0;
    int portraitIdx = 0;
    std::string name;

    Vec2 pos{};
    Vec2 prevPos{};
    Vec2 spawnPos{};
    float wanderTimer = 0.0f;
    Vec2 wanderDir{};
    bool hasCutsceneMove = false;
    Vec2 cutsceneTarget{};
    float cutsceneMoveSpeed = 72.0f;
    int facing = 0; // 1:1 libgame.so UTIL_GetDirectionFrame: 0=DOWN, 1=LEFT, 2=UP, 3=RIGHT
    float moveSpeed = 90.0f;

    int level = 1;
    uint32_t exp = 0;
    int hp = 100;
    int mp = 50;
    BaseStats baseStats{};
    BaseStats bonusStats{0, 0, 0, 0, 0, 0};
    ComputedStats stats{};
    std::array<int32_t, kNumCharAttrs> attrs{};

    int32_t getAttr(int id) const {
        return (id >= 0 && id < static_cast<int>(attrs.size())) ? attrs[static_cast<size_t>(id)] : 0;
    }

    float atkCooldown = 0.0f;
    float animTimer = 0.0f;
    float attackAnimTimer = 0.0f;
    float stopGraceTimer = 0.0f;
    float moveGraceTimer = 0.0f;
    float aggroRangePx = 96.0f;
    float moveSpeedPx = 44.0f;
    float atkDelaySec = 1.25f;
    bool aggroed = false;
    bool isMoving = false;
    uint8_t monFlags = 0;
    int baseSightHalfTiles = 10;
    bool returningHome = false;
    int fleeTicks = 0;
    float targetLockSec = 0.0f;
    int16_t lastSpriteAnchorY = 36;
    int statPoints = 0;
    int skillPoints = 0;
    std::unordered_map<uint16_t, uint8_t> skillLevels;
    float hitstunTimer = 0.0f;
    float invulnTimer = 0.0f;
    float stunTimer = 0.0f;
    Vec2 knockbackVel{};
    uint8_t actorActionOverride = 0;
    float actorActionTimer = 0.0f;
    int8_t persistentActionPose = -1; // 4=Dead, 5=Knee (persists until changed by op=23 act=0 or movement)
    // Presentation only. The combat system can retire the target immediately.
    float defeatedAt = -1.0f;
    float respawnTimerSec = -1.0f;
    bool canAutoRespawn = false;
    bool following=false;
    struct {
        std::array<Vec2,24> steps{};
        int count=0, cursor=0;
        Vec2 goal{};
        float retry=0;
        bool unreachable=false;
    } route;
    float stuckTimer = 0.0f;
    Vec2 lastProgressPos{};
    CharState state = CharState::Idle;
    uint16_t activeSkillActId = 0;
    float stateTimer = 0.0f;
    float recoveryTimer = 0.0f;
    float hitFramePendingTimer = -1.0f;
    PartyAiMode aiMode = PartyAiMode::Assist;
    std::array<float, 8> allySkillCooldowns{};
    uint8_t bossState = 0;
    float bossAiCooldown = 0.0f;
    std::array<float, 4> bossSkillCooldowns{};
    uint32_t bossTetherTargetId = 0;
    bool isBoss = false;
    bool eventCombatant = false;
    bool sceneParticipant = false;
    uint32_t failedTarget = 0;
    float retryTargetAt = 0;
    bool alive = true;
    // 1:1 CHAR+0x211 (CHAR_IsHostile @0x79d98): 0=Ally/Friendly, 1=Hostile, 2=Neutral
    uint8_t faction = 1;
    bool isHostileTo(const Entity& other) const {
        if (other.faction == 0u) return faction == 1u;
        if (other.faction == 1u) return faction == 0u;
        return false;
    }
    uint32_t targetId = 0;
    std::vector<ActiveBuff> buffs;
    static constexpr size_t kMaxCharStates = 22;
    std::array<float, kMaxCharStates> stateTimers{};
    float dotTickAccum = 0.0f;

    // 1:1 HATESYSTEM per-monster threat table: slots 0..2 = party_[0..2], slot 3 = active summon
    std::array<int32_t, 4> hateTable{};
    void clearHate() { hateTable.fill(0); }
    // Summon metadata (CHAR_Act_Summon @0x7cacc)
    bool isSummon = false;
    uint8_t summonOwnerPartyIdx = 0;
    float summonRemainSec = 0.0f;
    // Multi-tick spinning skill channel (CHAR_ProcessStormSwhirl @0x7ecec, actId=20)
    int whirlSkillLv = 1;

    uint32_t activeStateMask() const {
        uint32_t mask = 0u;
        for (size_t i = 0; i < kMaxCharStates; ++i) {
            if (stateTimers[i] > 0.0f) mask |= (1u << i);
        }
        return mask;
    }
    bool hasState(uint8_t stateId) const {
        return (stateId < kMaxCharStates && stateTimers[stateId] > 0.0f);
    }
    /// 1:1 CHAR_IsNoMove @0x781ec (Root=0, Sleep=2, Stun=3, Freeze=15, Petrify=19)
    bool isImmobilized() const {
        return (activeStateMask() & 0x0008800du) != 0u || stunTimer > 0.0f;
    }
    bool isSilenced() const { return hasState(4); }
    bool isStealthed() const { return hasState(6); }
    void clearSleepStates() { stateTimers[2] = 0.0f; }

    // For party members off lead. The leader's live bar stays in Inventory.
    ShortcutBar storedShortcuts{};

    int skillLevel(uint16_t actId) const {
        auto it = skillLevels.find(actId);
        return (it != skillLevels.end()) ? static_cast<int>(it->second) : 0;
    }
};

} // namespace inotia3::native
