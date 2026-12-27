#pragma once

#include "game_database.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace inotia3::native {

struct Entity;
struct ItemStack;

static constexpr size_t kNumCharAttrs = 96;

enum class CombatOutcome : uint8_t {
    Normal = 0,
    Critical = 1,
    PerfectEvade = 2,
    LuckyStrike = 3,
    Miss = 4,
    Evade = 5,
    WeaponBlock = 6,
    ShieldBlock = 7,
};

struct CombatResolveResult {
    CombatOutcome outcome = CombatOutcome::Normal;
    int damage = 0;
    int counterDamage = 0;
    int reflectDamage = 0;
    int hpSteal = 0;
    int mpSteal = 0;
    int critManaRestore = 0;
    int bonusProcDamage = 0;
    bool bonusProcIsAoe = false;
    bool triggerEvasionBuff = false;
    uint8_t evasionBuffLv = 0;
    bool triggerCritAtkBuff = false;
    uint8_t critAtkBuffLv = 0;
    bool triggerCritDefBuff = false;
    uint8_t critDefBuffLv = 0;
    bool triggerCooldownReset = false;
    bool triggerKnockback = false;
    bool triggerStun = false;
    int stunSec = 0;
    uint16_t defenderProcBuffId = 0;
    uint8_t defenderProcBuffLv = 0;
    int16_t procEffectId = -1;
};

struct BaseStats {
    int str = 10;
    int dex = 10;
    int vit = 10;
    int intel = 10;
    int men = 10;
    int luk = 10;
};

struct ComputedStats {
    int maxHp = 100;
    int maxMp = 50;
    int physDmg = 10;
    int magDmg = 10;
    int physDef = 5;
    int magDef = 5;
    int critPct = 5;
    int evadePct = 5;
    int minPhysDmg = 10;
    int minMagDmg = 10;
    int magCritPct = 5;
    int weaponBlockPct = 0;
    int shieldBlockPct = 0;
    int hpRegen = 1;
    int mpRegen = 1;
    int hitPermille = 950;
    BaseStats effectivePrimary{0, 0, 0, 0, 0, 0};
};

/// 1:1 with CAL_Calculate @0x73db0 / CAL_GetType @0x73d54 (RPN formula evaluator).
int32_t evalInotiaFormula(const std::string& rpn, int32_t a, int32_t b = 0, int32_t c = 0);
/// 1:1 with UTIL_Calculate @0x0b1daa.
int32_t utilCalculate(uint8_t op, int32_t cur, int32_t val);

/// 1:1 with CHAR_UpdateAttr @0x77f18 / CHAR_GetAttr @0x78030 / CHAR_UpdateAttrFromMonster @0x787e4.
void rebuildCharAttrs(Entity& e,
                      const std::array<uint16_t, 8>* equipIds,
                      const std::array<ItemStack, 8>* equipStacks,
                      const GameDatabase& db);
/// 1:1 with CHAR_GetAttrFromSummonMonster @0x786da: scales summoned Golem from caster & skills 95/109.
void applySummonMasterAttrs(Entity& summon, const Entity& caster, const GameDatabase& db);
/// 1:1 with CHAR_GetAttackDamage @0x7848a / CHAR_GetMagicAttackDamage @0x78460.
int rollAttackBaseDamage(const Entity& attacker, bool isMagic, uint32_t& rngSeed);
/// 1:1 with CHAR_Act_DD @0x7e28c.
CombatResolveResult resolvePhysicalAttack(const Entity& attacker, const Entity& defender,
                                          int baseDmg, uint16_t actId,
                                          const GameDatabase& db, uint32_t& rngSeed);
/// 1:1 with CHAR_Act_M_DD @0x7df40.
CombatResolveResult resolveMagicAttack(const Entity& attacker, const Entity& defender,
                                       int baseDmg, uint16_t actId,
                                       const GameDatabase& db, uint32_t& rngSeed);

struct DotTickResult {
    int hpDamage = 0;
    int hpHeal = 0;
    int mpDelta = 0;
};
/// 1:1 with CHAR_ApplyDot @0x7dc7c (BUFFUNITBASE type=2 HP DoT/HoT, type=3 MP tick).
DotTickResult evalEntityDotTick(const Entity& e, const GameDatabase& db);

ComputedStats computeStats(int classId, int level, const BaseStats& base, const BaseStats& bonus,
                           int gearDmg = 0, int gearDef = 0, int gearMagDef = 0,
                           int buffAtkPct = 0, int buffDefPct = 0, int buffCritBonus = 0,
                           int buffEvadeBonus = 0, int buffFlatHp = 0, int buffFlatMp = 0);
uint32_t nextExpForLevel(int level, const GameDatabase* db = nullptr);
int computeDamage(int atk, int def, int critPct, int evadePct, bool& outCrit, bool& outEvade,
                  uint32_t seed, int attackerLv = 1, int defenderLv = 1);
/// 1:1 CHAR_GetAttr(0x25) @ 0x078068: slow/freeze halves move speed (0.5x), haste boosts (+0.25x).
float computeMoveSpeedPct(const Entity& e, const GameDatabase& db);

} // namespace inotia3::native
