#pragma once

#include "engine_types.hpp"
#include "stats_formula.hpp"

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
    BaseStats bonusStats{};
    ComputedStats stats{};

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
    int statPoints = 0;
    int skillPoints = 0;
    std::unordered_map<uint16_t, uint8_t> skillLevels;
    float hitstunTimer = 0.0f;
    float invulnTimer = 0.0f;
    float stunTimer = 0.0f;
    Vec2 knockbackVel{};
    uint8_t actorActionOverride = 0;
    float actorActionTimer = 0.0f;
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
    bool alive = true;
    uint32_t targetId = 0;
    std::vector<ActiveBuff> buffs;

    int skillLevel(uint16_t actId) const {
        auto it = skillLevels.find(actId);
        return (it != skillLevels.end()) ? static_cast<int>(it->second) : 0;
    }
};

} // namespace inotia3::native
