#include "stats_formula.hpp"
#include "entity.hpp"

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
        if (ch == '-' && i + 1 < n && std::isdigit(static_cast<unsigned char>(rpn[i + 1]))) {
            ++i;
            int32_t val = 0;
            while (i < n && std::isdigit(static_cast<unsigned char>(rpn[i]))) {
                val = val * 10 + (rpn[i] - '0');
                ++i;
            }
            push(-val);
            continue;
        }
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

uint32_t nextExpForLevel(int level) {
    // 1:1 FORMULABASE[0]: "a2*40 15a*+aa*20/+10/+15 3a*+*" (Lv.1 -> 126, Lv.10 -> 1755)
    int32_t lv = std::max(1, level);
    int32_t req = evalInotiaFormula("a2*40 15a*+aa*20/+10/+15 3a*+*", lv);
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
    if (slowed) mult *= 0.5f;   // 1:1 CHAR_GetAttr(0x25) @ 0x07807c: asrs r2, r2, #1
    if (hasted) mult += 0.25f;
    return std::clamp(mult, 0.35f, 1.85f);
}

} // namespace inotia3::native
