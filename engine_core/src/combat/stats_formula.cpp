#include "stats_formula.hpp"
#include "entity.hpp"
#include "inventory.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

namespace inotia3::native {

int32_t evalInotiaFormula(const std::string& rpn, int32_t a, int32_t b, int32_t c) {
    std::array<int32_t, 32> st{};
    int sp = 0;
    auto push = [&](int32_t v) {
        if (sp < static_cast<int>(st.size())) st[sp++] = v;
    };
    auto pop = [&]() -> int32_t {
        return (sp > 0) ? st[--sp] : 0;
    };

    size_t i = 0;
    const size_t n = rpn.size();
    while (i < n) {
        char ch = rpn[i];
        if (ch == ' ' || ch == '\t') { ++i; continue; }
        if (ch >= 'a' && ch <= 'z') {
            if (ch == 'a') push(a);
            else if (ch == 'b') push(b);
            else if (ch == 'c') push(c);
            else push(0);
            ++i;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(ch))) {
            int32_t val = 0;
            while (i < n && std::isdigit(static_cast<unsigned char>(rpn[i]))) {
                val = val * 10 + (rpn[i] - '0');
                ++i;
            }
            push(val);
            continue;
        }
        // 1:1 CAL_GetType @0x73d54: '-' is ALWAYS binary subtraction, never a negative literal prefix
        int32_t rhs = pop();
        int32_t lhs = pop();
        switch (ch) {
            case '+': push(lhs + rhs); break;
            case '-': push(lhs - rhs); break;
            case '*': push(lhs * rhs); break;
            case '/': push(rhs != 0 ? (lhs / rhs) : 0); break;
            case '%': push(rhs != 0 ? (lhs % rhs) : 0); break;
            case '^': {
                int32_t res = 1;
                for (int32_t k = 0; k < std::clamp(rhs, 0, 12); ++k) res *= lhs;
                push(res);
                break;
            }
            default: push(lhs); break;
        }
        ++i;
    }
    return (sp > 0) ? st[sp - 1] : 0;
}

int32_t utilCalculate(uint8_t op, int32_t cur, int32_t val) {
    // 1:1 with UTIL_Calculate @0x0b1daa
    switch (op) {
        case 1: return val;
        case 2: return cur + val;
        case 3: return cur - val;
        case 4: return cur * val;
        case 5: return (val != 0) ? (cur / val) : cur;
        case 6: return (cur * val) / 1000;
        case 7: return (cur * (1000 + val)) / 1000;
        case 8: return (cur * (1000 - val)) / 1000;
        case 9: {
            int32_t res = 1;
            for (int32_t k = 0; k < std::clamp(val, 0, 12); ++k) res *= cur;
            return res;
        }
        default: return cur;
    }
}

ComputedStats computeStats(int classId, int level, const BaseStats& base, const BaseStats& bonus,
                           int gearDmg, int gearDef, int gearMagDef,
                           int buffAtkPct, int buffDefPct, int buffCritBonus,
                           int buffEvadeBonus, int buffFlatHp, int buffFlatMp) {
    const int lv = std::max(1, level);
    int str = base.str + bonus.str;
    int dex = base.dex + bonus.dex;
    int vit = base.vit + bonus.vit;
    int intel = base.intel + bonus.intel;
    int men = base.men + bonus.men;

    // 1:1 STATUSBASE (Table 11) HP/MP curves: a = vit/int, b = level
    const char* hpFormula = (classId == 0 || classId == 1) ? "600a24*5/+b3+*10/"
                          : ((classId == 2 || classId == 3) ? "500 4a*+b3+*10/" : "400a16*5/+b3+*10/");
    const char* mpFormula = (classId == 4 || classId == 5) ? "600a24*5/+b3+*10/" : "500 4a*+b3+*10/";
    int32_t baseHpCurve = evalInotiaFormula(hpFormula, std::max(0, vit), lv);
    int32_t baseMpCurve = evalInotiaFormula(mpFormula, std::max(0, intel), lv);

    ComputedStats s;
    s.maxHp = std::max(50, static_cast<int>(baseHpCurve) + buffFlatHp);
    s.maxMp = std::max(20, static_cast<int>(baseMpCurve) + buffFlatMp);
    // 1:1 T11 STATUSBASE: physDmg = str/2 + gearDmg, magDmg = int/2 + gearDmg, def = gearDef, mdef = int/2 + men/2 + gearMagDef
    int rawAtk = std::max(1, str / 2 + gearDmg);
    int rawMatk = std::max(1, intel / 2 + gearDmg);
    int rawDef = std::max(1, gearDef);
    int rawMdef = std::max(1, intel / 2 + men / 2 + gearMagDef);

    // 1:1 CHAR_UpdateAttrFromBuff percentage modifiers
    s.physDmg = std::max(1, (rawAtk * (100 + buffAtkPct)) / 100);
    s.magDmg = std::max(1, (rawMatk * (100 + buffAtkPct)) / 100);
    s.physDef = std::max(1, (rawDef * (100 + buffDefPct)) / 100);
    s.magDef = std::max(1, (rawMdef * (100 + buffDefPct)) / 100);
    // STATUSBASE[3]: dex*2 per-mille crit; STATUSBASE[4]: 2000*dex/(dex+1000) per-mille evade
    s.critPct = std::clamp(5 + (dex * 2) / 10 + buffCritBonus, 5, 75);
    s.evadePct = std::clamp(3 + static_cast<int>(evalInotiaFormula("2000a*a1000+/", std::max(0, dex)) / 10) + buffEvadeBonus, 3, 55);
    return s;
}

uint32_t nextExpForLevel(int level, const GameDatabase* db) {
    // 1:1 FORMULABASE[0] / EXPRESSBASE[0]: "a2*40 15a*+aa*20/+10/+15 3a*+*" (Lv.1 -> 126, Lv.10 -> 1755)
    int32_t lv = std::max(1, level);
    std::string expr = db ? db->formulaText(0) : std::string{};
    if (expr.empty()) expr = "a2*40 15a*+aa*20/+10/+15 3a*+*";
    int32_t req = evalInotiaFormula(expr, lv);
    return static_cast<uint32_t>(std::max<int32_t>(50, req));
}

int computeDamage(int atk, int def, int critPct, int evadePct, bool& outCrit, bool& outEvade,
                  uint32_t seed, int attackerLv, int defenderLv) {
    outCrit = false;
    outEvade = false;
    // 1:1 CHAR_Act_DD @0x07e39a..0x07e3b0: level delta shifts evasion rating per-mille
    int evadePerMille = std::clamp(evadePct * 10 + (defenderLv - attackerLv) * 10, 0, 500);
    if (static_cast<int>(seed % 1000u) < evadePerMille) {
        outEvade = true;
        return 0;
    }
    // 1:1 CHAR_SuccessOnDefense @0x0784b4 (EXPRESSBASE[1]: "100a*ab3+20*+/")
    int32_t mitigPct = std::clamp<int32_t>(
        evalInotiaFormula("100a*ab3+20*+/", std::max(0, def), std::max(1, defenderLv)), 0, 80);
    int base = std::max(1, (std::max(1, atk) * (100 - mitigPct)) / 100);
    if (((seed >> 10) % 100u) < static_cast<uint32_t>(std::clamp(critPct, 0, 80))) {
        outCrit = true;
        // 1:1 CHAR_GetCriticalDamage @0x0785d0: base + base * 500 / 1000
        base = base + (base * 500) / 1000;
    }
    return base;
}

float computeMoveSpeedPct(const Entity& e, const GameDatabase& db) {
    (void)db;
    float mult = 1.0f;
    bool slowed = false;
    bool hasted = false;
    for (const auto& b : e.buffs) {
        if (b.remainingSec <= 0.0f) continue;
        if (b.isDebuff) {
            if (b.name.find("Slow") != std::string::npos ||
                b.name.find("Freeze") != std::string::npos ||
                b.name.find("Chill") != std::string::npos ||
                b.name.find("Snare") != std::string::npos ||
                b.name.find("Ice") != std::string::npos) {
                slowed = true;
            }
        } else {
            if (b.name.find("Haste") != std::string::npos ||
                b.name.find("Speed") != std::string::npos ||
                b.name.find("Swift") != std::string::npos ||
                b.name.find("Wind") != std::string::npos ||
                b.name.find("Rush") != std::string::npos ||
                b.name.find("Agility") != std::string::npos ||
                b.name.find("Sprint") != std::string::npos) {
                hasted = true;
            }
        }
    }
    if (e.hasState(0) || e.hasState(15)) return 0.0f;
    if (slowed) mult *= 0.5f;   // 1:1 CHAR_GetAttr(0x25) @ 0x07807c: asrs r2, r2, #1
    if (hasted) mult += 0.25f;
    return std::clamp(mult, 0.35f, 1.85f);
}

namespace {

inline uint16_t readU16LELocal(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t nextCombatRng(uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

inline int roll1to999(uint32_t& seed) {
    return 1 + static_cast<int>(nextCombatRng(seed) % 999u);
}

int evalDefenseMitigation(const Entity& defender, int effDef, const GameDatabase& db) {
    std::string expr = db.formulaText(1);
    if (expr.empty()) expr = "100a*ab3+20*+/";
    return std::clamp<int>(static_cast<int>(
        evalInotiaFormula(expr, std::max(0, effDef), std::max(1, defender.level))), 0, 95);
}

int applyCriticalDamage(const Entity& attacker, const Entity& defender, int dmg) {
    // 1:1 CHAR_GetCriticalDamage @0x785d0
    const int32_t res = std::max<int32_t>(0, 1000 - defender.getAttr(40));
    const int32_t extra = (dmg * attacker.getAttr(39)) / 1000 + attacker.getAttr(38);
    return std::max(1, dmg + (extra * res) / 1000);
}

void rollDefenderReactiveProcs(const Entity& defender, CombatResolveResult& out, uint32_t& rngSeed) {
    // 1:1 reactive buff block shared by CHAR_SuccessOnPhysicAttack @0x7db7e & CHAR_SuccessOnMagicAttack @0x7ce4c
    struct ReactivePair { int chanceAttr; int lvAttr; uint16_t buffId; };
    static constexpr ReactivePair kPairs[4] = {
        {76, 77, 9},
        {79, 80, 15},
        {67, 68, 30},
        {70, 71, 44},
    };
    for (const auto& p : kPairs) {
        const int ch = defender.getAttr(p.chanceAttr);
        if (ch > 0 && roll1to999(rngSeed) < ch) {
            out.defenderProcBuffId = p.buffId;
            out.defenderProcBuffLv = static_cast<uint8_t>(std::max(1, defender.getAttr(p.lvAttr)));
            break;
        }
    }
}

void applyBuffsToAttrs(const Entity& e, std::array<int32_t, kNumCharAttrs>& attrs, const GameDatabase& db) {
    // 1:1 CHAR_UpdateAttrFromBuff @0x74088
    const GameTable* tBuff = db.table(TableId::BUFFDATABASE);
    const GameTable* tBu = db.table(TableId::BUFFUNITBASE);
    if (!tBuff || !tBu || tBuff->rowSize < 9 || tBu->rowSize < 5) return;
    for (const auto& b : e.buffs) {
        if (b.remainingSec <= 0.0f || b.buffId >= tBuff->rowCount) continue;
        const uint8_t* br = &tBuff->data[static_cast<size_t>(b.buffId) * tBuff->rowSize];
        const uint32_t uStart = br[4];
        const uint32_t uCnt = br[5];
        for (uint32_t k = 0; k < uCnt && (uStart + k) < tBu->rowCount; ++k) {
            const uint8_t* ur = &tBu->data[static_cast<size_t>(uStart + k) * tBu->rowSize];
            if (ur[0] != 0u) continue;
            const uint8_t attrId = ur[1];
            if (attrId >= kNumCharAttrs) continue;
            const uint8_t op = ur[2];
            const std::string& expr = db.engineTextString(readU16LELocal(ur + 3));
            const int32_t val = expr.empty() ? 10 : evalInotiaFormula(expr, std::max<int>(1, b.skillLevel));
            attrs[attrId] = utilCalculate(op, attrs[attrId], val);
        }
    }
}

} // namespace

void rebuildCharAttrs(Entity& e,
                      const std::array<uint16_t, 8>* equipIds,
                      const std::array<ItemStack, 8>* equipStacks,
                      const GameDatabase& db) {
    auto& a = e.attrs;
    a.fill(0);

    // 1:1 ATTRINITBASE defaults
    a[4] = 950;   // Hit Rating
    a[29] = 10;   // Attack Delay
    a[31] = 10;   // Cast Speed
    a[37] = 8;    // Move Speed
    a[39] = 1000; // Inc Crit Dmg (100% extra = 2.0x total before resistance)
    a[63] = 1000; // Heal/Bonus mult
    a[78] = 1000; // Hate/Threat mult

    if (e.kind == EntityKind::Monster || e.kind == EntityKind::Boss) {
        MonsterDataInfo ms = db.monsterStats(e.refId);
        a[0] = ms.atkRating;
        a[1] = ms.defRating;
        a[2] = ms.physDmg;
        a[19] = ms.physDmg;
        a[6] = ms.evadePermille;
        a[7] = ms.physDef;
        a[10] = ms.critPermille;
        a[16] = ms.magResPermille;
        a[20] = ms.bossResist;
        a[21] = ms.maxHp;
        a[31] = ms.attackDelay;
        a[37] = ms.moveSpeed;
        applyBuffsToAttrs(e, a, db);
        for (size_t k = 0; k < kNumCharAttrs; ++k) {
            if (k == 30 || k == 32) continue;
            if (a[k] < 0) a[k] = 0;
        }
        e.stats.maxHp = std::max(20, a[21]);
        e.stats.physDmg = std::max(1, a[2]);
        e.stats.minPhysDmg = std::max(1, a[19]);
        e.stats.magDmg = std::max(1, a[2]);
        e.stats.minMagDmg = std::max(1, a[19]);
        e.stats.physDef = std::max(0, (a[7] * (1000 + a[8])) / 1000);
        e.stats.magDef = std::max(0, a[16]);
        e.stats.critPct = std::clamp(a[10] / 10, 0, 100);
        e.stats.magCritPct = std::clamp(a[10] / 10, 0, 100);
        e.stats.evadePct = std::clamp(a[6] / 10, 0, 100);
        e.stats.weaponBlockPct = 0;
        e.stats.shieldBlockPct = 0;
        e.stats.hitPermille = a[4];
        return;
    }

    const uint16_t slot6Id = equipIds ? (*equipIds)[6] : 0;
    const uint16_t slot7Id = equipIds ? (*equipIds)[7] : 0;
    const bool hasShield = db.isShieldItem(slot7Id);

    int effStr = e.baseStats.str + e.bonusStats.str;
    int effDex = e.baseStats.dex + e.bonusStats.dex;
    int effVit = e.baseStats.vit + e.bonusStats.vit;
    int effInt = e.baseStats.intel + e.bonusStats.intel;
    int effMen = e.baseStats.men + e.bonusStats.men;
    int effLuk = e.baseStats.luk + e.bonusStats.luk;

    auto addPrimaryStat = [&](int8_t statId, int val) {
        switch (statId) {
            case 0: effStr += val; break;
            case 1: effDex += val; break;
            case 2: effVit += val; break;
            case 3: effInt += val; break;
            case 4: effMen += val; break;
            case 5: effLuk += val; break;
            default: break;
        }
    };
    auto applyPrimaryStatOp = [&](int8_t statId, uint8_t op, int32_t val) {
        switch (statId) {
            case 0: effStr = utilCalculate(op, effStr, val); break;
            case 1: effDex = utilCalculate(op, effDex, val); break;
            case 2: effVit = utilCalculate(op, effVit, val); break;
            case 3: effInt = utilCalculate(op, effInt, val); break;
            case 4: effMen = utilCalculate(op, effMen, val); break;
            case 5: effLuk = utilCalculate(op, effLuk, val); break;
            default: break;
        }
    };

    // Pass 1: primary stat bonuses from equipped static & rolled options + BUFFUNITBASE type==1
    if (equipIds) {
        std::array<GameDatabase::ItemStaticOpt, 8> staticOpts{};
        for (int s = 0; s < 8; ++s) {
            const uint16_t itemId = (*equipIds)[static_cast<size_t>(s)];
            if (itemId == 0) continue;
            const int sc = db.itemStaticOptions(itemId, staticOpts);
            for (int k = 0; k < sc; ++k) {
                const auto meta = db.itemOptionMeta(staticOpts[static_cast<size_t>(k)].optType);
                if (meta.kind == 0) addPrimaryStat(meta.targetId, staticOpts[static_cast<size_t>(k)].optValue);
            }
            if (equipStacks) {
                const auto& st = (*equipStacks)[static_cast<size_t>(s)];
                if (st.itemId == itemId) {
                    for (uint8_t k = 0; k < st.optionCount && k < ItemStack::kMaxItemOptions; ++k) {
                        const auto meta = db.itemOptionMeta(st.options[k].optType);
                        if (meta.kind == 0) addPrimaryStat(meta.targetId, st.options[k].optValue);
                    }
                }
            }
        }
    }
    {
        std::array<BuffUnitEntry, 6> bUnits{};
        for (const auto& b : e.buffs) {
            if (b.remainingSec <= 0.0f) continue;
            const int bc = db.buffUnitsFor(b.buffId, bUnits, nullptr, nullptr, b.skillLevel);
            for (int k = 0; k < bc; ++k) {
                if (bUnits[static_cast<size_t>(k)].type != 1u) continue;
                const std::string& expr = db.engineTextString(bUnits[static_cast<size_t>(k)].exprTid);
                const int32_t val = expr.empty() ? 0 : evalInotiaFormula(expr, std::max<int>(1, b.skillLevel));
                applyPrimaryStatOp(static_cast<int8_t>(bUnits[static_cast<size_t>(k)].attrOrState),
                                   bUnits[static_cast<size_t>(k)].op, val);
            }
        }
    }
    const uint32_t stateMask = e.activeStateMask();

    // CHAR_UpdateAttrFromEquip @0x744d8
    int minWeaponDmg = 0;
    if (equipIds) {
        for (int s = 0; s < 8; ++s) {
            const uint16_t itemId = (*equipIds)[static_cast<size_t>(s)];
            if (itemId == 0) continue;
            uint8_t grade = 2;
            uint8_t ench = 0;
            if (equipStacks) {
                const auto& st = (*equipStacks)[static_cast<size_t>(s)];
                if (st.itemId == itemId && st.hasCustomRoll()) {
                    grade = st.grade;
                    ench = st.enchantLevel;
                }
            }
            if (s == 6) {
                int minD = 0, hitMod = 0, critB = 0, dualB = 0;
                const int maxD = db.itemWeaponDamage(itemId, grade, ench, &minD, &hitMod, &critB, &dualB);
                if (maxD > 0) {
                    a[2] += maxD;
                    minWeaponDmg = minD;
                    a[4] += hitMod;
                    a[10] += critB;
                    a[31] = db.weaponAttackDelay(itemId);
                }
            } else if (s == 7 && (e.classId == 0 || e.classId == 2)) {
                int dualB = 0;
                db.itemWeaponDamage(itemId, grade, ench, nullptr, nullptr, nullptr, &dualB);
                a[41] += dualB;
            }
            if (s == 7 && db.isShieldItem(itemId)) {
                const int shDef = db.itemArmorDefense(itemId, grade, ench, nullptr, nullptr);
                a[35] += 50;
                a[36] += shDef;
            }
            int mdef = 0, evMod = 0;
            const int pdef = db.itemArmorDefense(itemId, grade, ench, &mdef, &evMod);
            a[7] += pdef;
            a[15] += mdef;
            a[6] += evMod;
        }
    }

    // CHAR_UpdateAttrFromStat @0x7711c (Table 11 STATUSBASE, 25 rows)
    if (const GameTable* tStat = db.table(TableId::STATUSBASE); tStat && tStat->rowSize >= 6) {
        const int lv = std::max(1, e.level);
        for (uint32_t i = 0; i < tStat->rowCount; ++i) {
            const uint8_t* r = &tStat->data[static_cast<size_t>(i) * tStat->rowSize];
            const uint8_t attrId = r[1];
            if (attrId >= kNumCharAttrs) continue;
            const uint8_t condId = r[5];
            if (condId != 0 && !db.checkAnimCondition(condId, e.classId, slot6Id, slot7Id, 4, 0, stateMask)) {
                continue;
            }
            int32_t statVal = 0;
            // 1:1 CHAR_UpdateAttrFromStat @0x7716c: mask off dirty-invalidate bit 0x80
            switch (r[0] & 0x7Fu) {
                case 0: statVal = effStr; break;
                case 1: statVal = effDex; break;
                case 2: statVal = effVit; break;
                case 3: statVal = effInt; break;
                case 4: statVal = effMen; break;
                case 5: statVal = effLuk; break;
                case 6: statVal = lv; break;
                default: continue;
            }
            const std::string& expr = db.engineTextString(readU16LELocal(r + 3));
            if (expr.empty()) continue;
            const int32_t val = evalInotiaFormula(expr, std::max<int32_t>(0, statVal), lv);
            a[attrId] = utilCalculate(r[2], a[attrId], val);
        }
    }

    // CHAR_UpdateAttrFromEquipOpt @0x74464 (attr-level bonuses from static + rolled item options)
    if (equipIds) {
        std::array<GameDatabase::ItemStaticOpt, 8> staticOpts{};
        for (int s = 0; s < 8; ++s) {
            const uint16_t itemId = (*equipIds)[static_cast<size_t>(s)];
            if (itemId == 0) continue;
            const int sc = db.itemStaticOptions(itemId, staticOpts);
            for (int k = 0; k < sc; ++k) {
                const auto meta = db.itemOptionMeta(staticOpts[static_cast<size_t>(k)].optType);
                if (meta.kind == 1 && meta.targetId >= 0 && meta.targetId < static_cast<int8_t>(kNumCharAttrs)) {
                    a[static_cast<size_t>(meta.targetId)] += staticOpts[static_cast<size_t>(k)].optValue;
                }
            }
            if (equipStacks) {
                const auto& st = (*equipStacks)[static_cast<size_t>(s)];
                if (st.itemId == itemId) {
                    for (uint8_t k = 0; k < st.optionCount && k < ItemStack::kMaxItemOptions; ++k) {
                        const auto meta = db.itemOptionMeta(st.options[k].optType);
                        if (meta.kind == 1 && meta.targetId >= 0 && meta.targetId < static_cast<int8_t>(kNumCharAttrs)) {
                            a[static_cast<size_t>(meta.targetId)] += st.options[k].optValue;
                        }
                    }
                }
            }
        }
    }

    // 1:1 CHAR_UpdateAttrFromSkill @0x77014 (all 85 passive & state-gated utype==4 ACTUNITBASE rows)
    {
        std::array<ActUnitEntry, 8> aUnits{};
        for (const auto& kv : e.skillLevels) {
            const uint16_t actId = kv.first;
            const int lv = static_cast<int>(kv.second);
            if (lv <= 0) continue;
            uint8_t unlockLv = 1;
            uint8_t actCondId = 0;
            const int uc = db.actUnitsFor(actId, aUnits, &unlockLv, &actCondId);
            if (actCondId != 0 && !db.checkAnimCondition(actCondId, e.classId, slot6Id, slot7Id, 4, 0, stateMask)) {
                continue;
            }
            for (int k = 0; k < uc; ++k) {
                const auto& u = aUnits[static_cast<size_t>(k)];
                if (u.utype != 4u) continue;
                if (u.condId != 0 && !db.checkAnimCondition(u.condId, e.classId, slot6Id, slot7Id, 4, 0, stateMask)) {
                    continue;
                }
                if (u.param >= kNumCharAttrs) continue;
                const std::string& expr = db.engineTextString(u.f1Tid);
                if (expr.empty()) continue;
                const int32_t val = evalInotiaFormula(expr, lv, unlockLv);
                a[u.param] = utilCalculate(u.op, a[u.param], val);
            }
        }
    }

    // CHAR_UpdateAttrFromBuff @0x74088
    applyBuffsToAttrs(e, a, db);

    // CHAR_GetAttr @0x78030 post-clamps
    if (!hasShield) {
        a[35] = 0;
        a[36] = 0;
    }
    if (e.hasState(10)) {
        a[37] >>= 1;
    }
    for (size_t k = 0; k < kNumCharAttrs; ++k) {
        if (k == 30 || k == 32) continue;
        if (a[k] < 0) a[k] = 0;
    }
    a[19] = (slot6Id > 0 && minWeaponDmg > 0) ? minWeaponDmg : a[2];

    // Sync ComputedStats from unified attrs[]
    e.stats.effectivePrimary = {effStr, effDex, effVit, effInt, effMen, effLuk};
    e.stats.maxHp = std::max(50, a[21]);
    e.stats.maxMp = std::max(20, a[22]);
    const int avgWpn = (a[19] + a[2]) / 2;
    e.stats.minPhysDmg = std::max(1, ((a[19] + a[3]) * (1000 + a[12])) / 1000);
    e.stats.physDmg = std::max(1, ((avgWpn + a[3]) * (1000 + a[12])) / 1000);
    e.stats.minMagDmg = std::max(1, ((a[19] + a[13]) * (1000 + a[18])) / 1000);
    e.stats.magDmg = std::max(1, ((avgWpn + a[13]) * (1000 + a[18])) / 1000);
    e.stats.physDef = std::max(1, (a[7] * (1000 + a[8])) / 1000);
    // Armor magic resist (a[15]) combined with base magic resistance (a[16]) for display (UNVERIFIED exact merge in libgame.so)
    e.stats.magDef = std::max(0, a[16] + a[15]);
    e.stats.critPct = std::clamp((a[10] + a[11]) / 10, 0, 100);
    e.stats.magCritPct = std::clamp((a[10] + a[17]) / 10, 0, 100);
    e.stats.evadePct = std::clamp(a[6] / 10, 0, 100);
    e.stats.weaponBlockPct = std::clamp(a[34] / 10, 0, 100);
    e.stats.shieldBlockPct = std::clamp(a[35] / 10, 0, 100);
    e.stats.hpRegen = std::max(0, a[23]);
    e.stats.mpRegen = std::max(0, a[24]);
    e.stats.hitPermille = a[4];
}

int rollAttackBaseDamage(const Entity& attacker, bool isMagic, uint32_t& rngSeed) {
    // 1:1 CHAR_GetAttackDamage @0x7848a / CHAR_GetMagicAttackDamage @0x78460
    int lo = attacker.getAttr(19);
    int hi = attacker.getAttr(2);
    if (hi < lo) std::swap(lo, hi);
    int rolled = lo;
    if (hi > lo) {
        rolled = lo + static_cast<int>(nextCombatRng(rngSeed) % static_cast<uint32_t>(hi - lo + 1));
    }
    return std::max(1, rolled + attacker.getAttr(isMagic ? 13 : 3));
}

void applySummonMasterAttrs(Entity& summon, const Entity& caster, const GameDatabase& db) {
    // 1:1 CHAR_GetAttrFromSummonMonster @0x786da
    rebuildCharAttrs(summon, nullptr, nullptr, db);
    const int slv = std::max(1, caster.skillLevel(95));
    const int gmLv = caster.skillLevel(109);
    summon.attrs[0] = caster.getAttr(0);
    summon.attrs[1] = caster.getAttr(1);
    summon.attrs[29] = caster.getAttr(29);
    const int casterMag = std::max(5, caster.getAttr(2));
    summon.attrs[2] = (casterMag * (slv + 29)) / 100 + 3;
    summon.attrs[19] = std::max(1, (summon.attrs[2] * 85) / 100);
    int def = (caster.level * 80) / 6 + 40;
    if (gmLv > 0) def = (def * (110 * gmLv)) / 100;
    summon.attrs[7] = def;
    int maxHp = (std::max(100, caster.getAttr(21)) * (2 * (slv + 34))) / 100;
    summon.attrs[21] = std::max(120, maxHp);
    int a37 = caster.getAttr(37);
    if (gmLv > 0) a37 = (a37 * (100 + 5 * gmLv)) / 100;
    summon.attrs[37] = a37;
    summon.attrs[78] = std::max<int32_t>(1000, summon.attrs[78]) * 20;

    // Re-apply active summon buffs (e.g., Infuse Essence buffId=32)
    std::array<BuffUnitEntry, 6> bUnits{};
    for (const auto& b : summon.buffs) {
        if (b.remainingSec <= 0.0f) continue;
        const int bc = db.buffUnitsFor(b.buffId, bUnits, nullptr, nullptr, b.skillLevel);
        for (int k = 0; k < bc; ++k) {
            const auto& bu = bUnits[static_cast<size_t>(k)];
            if (bu.type != 0u || bu.attrOrState >= kNumCharAttrs) continue;
            const std::string& expr = db.engineTextString(bu.exprTid);
            const int32_t val = expr.empty() ? 0 : evalInotiaFormula(expr, std::max<int>(1, b.skillLevel));
            summon.attrs[bu.attrOrState] = utilCalculate(bu.op, summon.attrs[bu.attrOrState], val);
        }
    }
    summon.stats.maxHp = std::max(1, static_cast<int>(summon.attrs[21]));
    summon.stats.physDmg = std::max(1, static_cast<int>(summon.attrs[2]));
    summon.stats.magDmg = std::max(1, static_cast<int>(summon.attrs[2]));
    summon.stats.physDef = std::max(0, static_cast<int>(summon.attrs[7]));
}

CombatResolveResult resolvePhysicalAttack(const Entity& attacker, const Entity& defender,
                                          int baseDmg, uint16_t actId,
                                          const GameDatabase& db, uint32_t& rngSeed) {
    // 1:1 CHAR_Act_DD @0x7e28c
    CombatResolveResult out{};
    const int roll = roll1to999(rngSeed);
    int accum = 0;

    const int perfEvade = defender.getAttr(26);
    if (perfEvade > 0) {
        accum += perfEvade;
        if (roll < accum) {
            out.outcome = CombatOutcome::PerfectEvade;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int lucky = attacker.getAttr(25);
        if (lucky > 0) {
            accum += lucky;
            if (roll < accum) {
                out.outcome = CombatOutcome::LuckyStrike;
            }
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        int miss = defender.getAttr(1) - attacker.getAttr(0) - attacker.getAttr(4) + 1000;
        if (actId == 62 || actId == 68) miss += attacker.getAttr(73);
        else if (actId == 47) miss += attacker.getAttr(57);
        if (miss > 0) {
            if (roll1to999(rngSeed) < attacker.getAttr(28)) miss >>= 1;
            accum += miss;
            if (roll < accum) out.outcome = CombatOutcome::Miss;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        int wb = defender.getAttr(34) + (defender.getAttr(1) - attacker.getAttr(0));
        if (wb > 0) {
            if (roll1to999(rngSeed) < defender.getAttr(28)) wb <<= 1;
            accum += wb;
            if (roll < accum) out.outcome = CombatOutcome::WeaponBlock;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int ev = defender.getAttr(6) + (defender.getAttr(1) - attacker.getAttr(0));
        if (ev > 0) {
            accum += ev;
            if (roll < accum) out.outcome = CombatOutcome::Evade;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int sbBase = defender.getAttr(35);
        if (sbBase > 0) {
            const int sb = sbBase + (defender.getAttr(1) - attacker.getAttr(0));
            if (sb > 0) {
                accum += sb;
                if (roll < accum) out.outcome = CombatOutcome::ShieldBlock;
            }
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int cr = attacker.getAttr(11) + attacker.getAttr(10) + (attacker.getAttr(0) - defender.getAttr(1));
        if (cr > 0) {
            accum += cr;
            if (roll < accum) out.outcome = CombatOutcome::Critical;
        }
    }

    // Outcome dispatch
    if (out.outcome == CombatOutcome::PerfectEvade || out.outcome == CombatOutcome::Evade) {
        if (defender.getAttr(53) > 0) {
            out.triggerEvasionBuff = true;
            out.evasionBuffLv = static_cast<uint8_t>(std::max(1, defender.getAttr(53)));
        }
        return out;
    }
    if (out.outcome == CombatOutcome::Miss) {
        return out;
    }
    if (out.outcome == CombatOutcome::WeaponBlock) {
        // 1:1 CHAR_SuccessOnWeaponBlock @0x7dc38
        out.procEffectId = 3;
        out.counterDamage = rollAttackBaseDamage(defender, false, rngSeed);
        return out;
    }

    int dmg = std::max(1, baseDmg + attacker.getAttr(51));
    if (out.outcome != CombatOutcome::LuckyStrike) {
        if (out.outcome == CombatOutcome::ShieldBlock) {
            // 1:1 CHAR_SuccessOnShieldBlock @0x7d90c
            const int mult = static_cast<int>(db.constBaseValue(3, 2));
            const int shDef = (defender.getAttr(36) * mult * (1000 + defender.getAttr(8))) / 1000;
            const int shMitig = evalDefenseMitigation(defender, shDef, db);
            const int reduced = std::max(1, (dmg * (100 - shMitig)) / 100);
            if (defender.getAttr(49) > 0) {
                out.reflectDamage = std::max(1, ((dmg - reduced) * defender.getAttr(49)) / 1000);
            }
            dmg = reduced;
        }
        // 1:1 CHAR_SuccessOnDefense @0x784b4
        const int effDef = (defender.getAttr(7) * (1000 + defender.getAttr(8))) / 1000;
        const int mitig = evalDefenseMitigation(defender, effDef, db);
        dmg = std::max(1, (dmg * (100 - mitig)) / 100);

        if (out.outcome == CombatOutcome::Critical) {
            dmg = applyCriticalDamage(attacker, defender, dmg);
            // 1:1 CHAR_SuccessOnPhysicCritical @0x7d12c
            if (attacker.getAttr(52) > 0) {
                out.triggerCritAtkBuff = true;
                out.critAtkBuffLv = static_cast<uint8_t>(std::max(1, attacker.getAttr(52)));
            }
            if (attacker.getAttr(59) > 0) {
                out.critManaRestore += attacker.getAttr(59);
            }
            if (defender.getAttr(54) > 0) {
                out.triggerCritDefBuff = true;
                out.critDefBuffLv = static_cast<uint8_t>(std::max(1, defender.getAttr(54)));
            }
        }
    }

    // Physical damage multiplier (0x7e4a4)
    int incPct = attacker.getAttr(12);
    if (actId == 62 || actId == 68) incPct += attacker.getAttr(72);
    if (incPct != 0) dmg = std::max(1, (dmg * (1000 + incPct)) / 1000);

    // Defender damage-taken modifier (0x7e4da)
    const int defMod = defender.getAttr(32);
    if (defMod != 0) dmg = std::max(1, (dmg * (1000 - defMod)) / 1000);

    // 1:1 CHAR_SuccessOnPhysicAttack @0x7d9dc
    if (attacker.getAttr(45) > 0) {
        out.hpSteal += std::max(1, (dmg * attacker.getAttr(45)) / 1000);
        if (attacker.getAttr(46) > 0) out.mpSteal += attacker.getAttr(46);
    }
    if (attacker.getAttr(44) > 0 && roll1to999(rngSeed) < attacker.getAttr(44)) {
        out.triggerCooldownReset = true;
    }
    if (attacker.getAttr(42) > 0 && roll1to999(rngSeed) < attacker.getAttr(42)) {
        out.bonusProcDamage = std::max(1, (attacker.getAttr(2) * (attacker.getAttr(18) + attacker.getAttr(47))) / 1000);
        if (attacker.getAttr(50) > 0 && roll1to999(rngSeed) < attacker.getAttr(50)) {
            out.bonusProcIsAoe = true;
        }
    }
    if (attacker.getAttr(55) > 0 && roll1to999(rngSeed) < attacker.getAttr(55)) {
        out.triggerStun = true;
        out.stunSec = std::max(1, attacker.getAttr(56));
    }
    if (attacker.getAttr(60) > 0 && roll1to999(rngSeed) < attacker.getAttr(60)) {
        out.triggerKnockback = true;
    }
    rollDefenderReactiveProcs(defender, out, rngSeed);

    // Direct lifesteal / manasteal (0x7e500..0x7e53e)
    if (attacker.getAttr(82) > 0) out.hpSteal += (dmg * attacker.getAttr(82)) / 1000;
    if (attacker.getAttr(83) > 0) out.mpSteal += (dmg * attacker.getAttr(83)) / 1000;

    out.damage = dmg;
    return out;
}

CombatResolveResult resolveMagicAttack(const Entity& attacker, const Entity& defender,
                                       int baseDmg, uint16_t actId,
                                       const GameDatabase& db, uint32_t& rngSeed) {
    // 1:1 CHAR_Act_M_DD @0x7df40
    CombatResolveResult out{};
    const int roll = roll1to999(rngSeed);
    int accum = 0;

    const int perfEvade = defender.getAttr(26);
    if (perfEvade > 0) {
        accum += perfEvade;
        if (roll < accum) out.outcome = CombatOutcome::PerfectEvade;
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int lucky = attacker.getAttr(25);
        if (lucky > 0) {
            accum += lucky;
            if (roll < accum) out.outcome = CombatOutcome::LuckyStrike;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        int miss = defender.getAttr(1) - attacker.getAttr(0) - attacker.getAttr(4) + 1000;
        if (miss > 0) {
            if (roll1to999(rngSeed) < attacker.getAttr(28)) miss >>= 1;
            accum += miss;
            if (roll < accum) out.outcome = CombatOutcome::Miss;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int ev = (defender.getAttr(6) + (defender.getAttr(1) - attacker.getAttr(0))) >> 1;
        if (ev > 0) {
            accum += ev;
            if (roll < accum) out.outcome = CombatOutcome::Evade;
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int sbBase = defender.getAttr(35);
        if (sbBase > 0) {
            const int sb = sbBase + (defender.getAttr(1) - attacker.getAttr(0));
            if (sb > 0) {
                accum += sb;
                if (roll < accum) out.outcome = CombatOutcome::ShieldBlock;
            }
        }
    }
    if (out.outcome == CombatOutcome::Normal && accum <= roll) {
        const int cr = attacker.getAttr(17) + attacker.getAttr(10) + (attacker.getAttr(0) - defender.getAttr(1));
        if (cr > 0) {
            accum += cr;
            if (roll < accum) out.outcome = CombatOutcome::Critical;
        }
    }

    if (out.outcome == CombatOutcome::PerfectEvade || out.outcome == CombatOutcome::Evade) {
        if (defender.getAttr(53) > 0) {
            out.triggerEvasionBuff = true;
            out.evasionBuffLv = static_cast<uint8_t>(std::max(1, defender.getAttr(53)));
        }
        return out;
    }
    if (out.outcome == CombatOutcome::Miss) {
        return out;
    }

    int scaledBase = baseDmg;
    if (actId == 87 || actId == 103) {
        scaledBase = (scaledBase * (1000 + attacker.getAttr(64))) / 1000;
    }
    int dmg = std::max(1, scaledBase + attacker.getAttr(51));

    if (out.outcome != CombatOutcome::LuckyStrike) {
        if (out.outcome == CombatOutcome::ShieldBlock) {
            const int mult = static_cast<int>(db.constBaseValue(3, 2));
            const int shDef = (defender.getAttr(36) * mult * (1000 + defender.getAttr(8))) / 1000;
            const int shMitig = evalDefenseMitigation(defender, shDef, db);
            const int reduced = std::max(1, (dmg * (100 - shMitig)) / 100);
            if (defender.getAttr(49) > 0) {
                out.reflectDamage = std::max(1, ((dmg - reduced) * defender.getAttr(49)) / 1000);
            }
            dmg = reduced;
        }
        // Magic Resistance (0x7e106)
        const int mres = std::clamp(defender.getAttr(16), 0, 1000);
        if (mres > 0) dmg = std::max(1, (dmg * (1000 - mres)) / 1000);

        if (out.outcome == CombatOutcome::Critical) {
            dmg = applyCriticalDamage(attacker, defender, dmg);
            // 1:1 CHAR_SuccessOnMagicCritical @0x7ca98
            if (actId == 79) {
                out.triggerStun = true;
                out.stunSec = 2;
            }
            if (attacker.getAttr(59) > 0) {
                out.critManaRestore += attacker.getAttr(59);
            }
        }
    }

    // Magic damage multiplier (0x7e146)
    const int magPct = attacker.getAttr(18);
    if (magPct != 0) dmg = std::max(1, (dmg * (1000 + magPct)) / 1000);

    // Defender damage-taken modifier (0x7e164)
    const int defMod = defender.getAttr(32);
    if (defMod != 0) dmg = std::max(1, (dmg * (1000 - defMod)) / 1000);

    // 1:1 CHAR_SuccessOnMagicAttack @0x7ce4c
    rollDefenderReactiveProcs(defender, out, rngSeed);

    out.damage = dmg;
    return out;
}

DotTickResult evalEntityDotTick(const Entity& e, const GameDatabase& db) {
    // 1:1 CHAR_ApplyDot @0x7dc7c (BUFFUNITBASE type=2 HP DoT/HoT, type=3 MP tick)
    DotTickResult out{};
    std::array<BuffUnitEntry, 6> units{};
    for (const auto& b : e.buffs) {
        if (b.remainingSec <= 0.0f) continue;
        const int uc = db.buffUnitsFor(b.buffId, units, nullptr, nullptr, b.skillLevel);
        for (int k = 0; k < uc; ++k) {
            const auto& u = units[static_cast<size_t>(k)];
            if (u.type != 2u && u.type != 3u) continue;
            const std::string& expr = db.engineTextString(u.exprTid);
            if (expr.empty()) continue;
            const int32_t val = evalInotiaFormula(expr, std::max<int>(1, b.skillLevel));
            if (val <= 0) continue;
            if (u.type == 2u) {
                if (u.op == 3u) out.hpDamage += static_cast<int>(val);
                else if (u.op == 2u) out.hpHeal += static_cast<int>(val);
            } else {
                if (u.op == 2u) out.mpDelta += static_cast<int>(val);
                else if (u.op == 3u) out.mpDelta -= static_cast<int>(val);
            }
        }
    }
    return out;
}

} // namespace inotia3::native
