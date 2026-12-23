#pragma once

#include "game_database.hpp"

#include <cstdint>
#include <string>

namespace inotia3::native {

struct Entity;

struct BaseStats {
    int str = 10;
    int dex = 10;
    int vit = 10;
    int intel = 10;
    int men = 10;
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
};

/// 1:1 with CAL_Calculate @0x73db0 / CAL_GetType @0x73d54 (RPN formula evaluator).
int32_t evalInotiaFormula(const std::string& rpn, int32_t a, int32_t b = 0, int32_t c = 0);
/// 1:1 with UTIL_Calculate @0x0b1daa.
int32_t utilCalculate(uint8_t op, int32_t cur, int32_t val);

ComputedStats computeStats(int classId, int level, const BaseStats& base, const BaseStats& bonus,
                           int gearDmg = 0, int gearDef = 0, int gearMagDef = 0,
                           int buffAtkPct = 0, int buffDefPct = 0, int buffCritBonus = 0,
                           int buffEvadeBonus = 0, int buffFlatHp = 0, int buffFlatMp = 0);
uint32_t nextExpForLevel(int level);
int computeDamage(int atk, int def, int critPct, int evadePct, bool& outCrit, bool& outEvade,
                  uint32_t seed, int attackerLv = 1, int defenderLv = 1);
/// 1:1 CHAR_GetAttr(0x25) @ 0x078068: slow/freeze halves move speed (0.5x), haste boosts (+0.25x).
float computeMoveSpeedPct(const Entity& e, const GameDatabase& db);

} // namespace inotia3::native
