#pragma once

#include "entity.hpp"
#include "game_database.hpp"

#include <cstdint>
#include <functional>

namespace inotia3::native {

enum class BossArchetype : uint8_t {
    None = 0,
    AdelaSnake,
    Brugal,
    Ceres1,
    Ceres2,
    Dakon,
    DarkDevil,
    DrolenKing,
    EvilSpirit,
    Judar,
    Judehka,
    Kain1,
    Kain2,
    Kenzin,
    Khadis,
    Kilghern,
    Krull,
    Lachriel,
    Medusa,
    Milline,
    Necromencer,
    Phrysia,
    Satan,
    SilverDragon,
    DarkAddPart,
};

struct BossContext {
    const GameDatabase* db = nullptr;
    Entity* target = nullptr;
    float distToTargetPx = 999.0f;
    uint32_t* rngSeed = nullptr;
    std::function<void(Entity& boss, Entity& target, uint16_t actId, float dmgMult,
                       bool isAoe, float aoeRadiusPx, bool stun)> onCastSkill;
    std::function<void(Entity& boss, uint16_t effectId, Vec2 pos)> onSpawnEffect;
    std::function<void(Entity& boss, int hpHeal)> onSelfHeal;
};

/// 1:1 CHARBOSS_ProcessAIOnCombat @ 0x08116c dispatching to all 23 named boss handlers.
class BossAi {
public:
    static BossArchetype classify(uint16_t monId);
    static bool isNamedBoss(uint16_t monId) { return classify(monId) != BossArchetype::None; }
    static const char* archetypeName(BossArchetype arch);
    static bool tick(Entity& boss, float dt, BossContext& ctx);
};

} // namespace inotia3::native
