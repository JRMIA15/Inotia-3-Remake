#include "boss_ai.hpp"

#include <algorithm>
#include <cmath>

namespace inotia3::native {

namespace {

uint32_t nextBossRng(uint32_t* seed) {
    if (!seed) return 0u;
    *seed = (*seed) * 1664525u + 1013904223u;
    return *seed;
}

float hpFracOf(const Entity& e) {
    if (e.stats.maxHp <= 0) return 1.0f;
    return static_cast<float>(e.hp) / static_cast<float>(e.stats.maxHp);
}

uint16_t pickBossAct(const BossContext& ctx, uint16_t monId, size_t slot, uint16_t fallbackAct) {
    if (!ctx.db) return fallbackAct;
    auto list = ctx.db->monsterSkillsFor(monId);
    if (list.empty()) return fallbackAct;
    return list[slot % list.size()].actId;
}

bool castFromSlot(Entity& boss, BossContext& ctx, int slotIdx, float cooldownSec,
                  uint16_t fallbackAct, float dmgMult, bool isAoe, float aoeRadiusPx, bool stun) {
    if (slotIdx < 0 || slotIdx >= 4 || !ctx.target) return false;
    if (boss.bossSkillCooldowns[static_cast<size_t>(slotIdx)] > 0.0f) return false;
    boss.bossSkillCooldowns[static_cast<size_t>(slotIdx)] = std::max(0.5f, cooldownSec);
    boss.bossAiCooldown = std::max(boss.bossAiCooldown, 1.15f);
    boss.attackAnimTimer = 0.40f;
    boss.animTimer = 0.0f;
    const uint16_t actId = pickBossAct(ctx, boss.refId, static_cast<size_t>(slotIdx), fallbackAct);
    if (ctx.onCastSkill) {
        ctx.onCastSkill(boss, *ctx.target, actId, dmgMult, isAoe, aoeRadiusPx, stun);
    }
    return true;
}

// 1:1 handlers for all 23 named bosses + DarkAddPart (314/317)
bool handleAdelaSnake(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.5f && castFromSlot(b, c, 1, 5.5f, 0x01, 1.55f, true, 72.0f, true)) return true;
    return castFromSlot(b, c, 0, 3.6f, 0x01, 1.30f, false, 0.0f, false);
}

bool handleBrugal(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.65f) b.bossState = 1;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.8f, 0x02, 1.65f, true, 84.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.2f, 0x01, 1.35f, false, 0.0f, true);
}

bool handleCeres1(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.60f) b.bossState = 1;
    if (b.bossState >= 1 && castFromSlot(b, c, 2, 7.0f, 0x03, 1.50f, true, 88.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.8f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleCeres2(Entity& b, BossContext& c) {
    const float hf = hpFracOf(b);
    if (hf < 0.35f) b.bossState = 2;
    else if (hf < 0.70f) b.bossState = 1;
    if (b.bossState >= 2 && castFromSlot(b, c, 2, 5.5f, 0x04, 1.80f, true, 100.0f, true)) return true;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.5f, 0x02, 1.55f, true, 80.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.0f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleDakon(Entity& b, BossContext& c) {
    return castFromSlot(b, c, 0, 3.5f, 0x01, 1.40f, true, 64.0f, false);
}

bool handleDarkDevil(Entity& b, BossContext& c) {
    // Multi-phase final boss with DrawInternalDarkness tether in phase 1+
    const float hf = hpFracOf(b);
    if (hf < 0.40f) b.bossState = 2;
    else if (hf < 0.75f) b.bossState = 1;
    if (b.bossState >= 1 && c.target) {
        b.bossTetherTargetId = c.target->id;
    } else {
        b.bossTetherTargetId = 0;
    }
    if (b.bossState >= 2 && castFromSlot(b, c, 3, 6.0f, 0x85, 1.95f, true, 112.0f, true)) return true;
    if (b.bossState >= 1 && b.bossSkillCooldowns[2] <= 0.0f) {
        b.bossSkillCooldowns[2] = 9.0f;
        const int heal = std::max(1, b.stats.maxHp / 20);
        if (c.onSelfHeal) c.onSelfHeal(b, heal);
        return true;
    }
    if (castFromSlot(b, c, 1, 4.4f, 0x02, 1.65f, true, 88.0f, false)) return true;
    return castFromSlot(b, c, 0, 2.9f, 0x01, 1.40f, false, 0.0f, false);
}

bool handleDrolenKing(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.50f && castFromSlot(b, c, 1, 5.2f, 0x02, 1.60f, true, 80.0f, true)) return true;
    return castFromSlot(b, c, 0, 3.4f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleEvilSpirit(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.55f) b.bossState = 1;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.6f, 0x02, 1.50f, true, 84.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.5f, 0x01, 1.30f, false, 0.0f, false);
}

bool handleJudar(Entity& b, BossContext& c) {
    if (c.distToTargetPx > 60.0f && castFromSlot(b, c, 1, 4.0f, 0x02, 1.45f, false, 0.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.2f, 0x01, 1.35f, true, 68.0f, false);
}

bool handleJudehka(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.50f && castFromSlot(b, c, 1, 4.8f, 0x02, 1.60f, true, 76.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.3f, 0x01, 1.35f, false, 0.0f, true);
}

bool handleKain1(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.60f) b.bossState = 1;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.5f, 0x02, 1.60f, true, 80.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.0f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleKain2(Entity& b, BossContext& c) {
    const float hf = hpFracOf(b);
    if (hf < 0.40f) b.bossState = 2;
    else if (hf < 0.70f) b.bossState = 1;
    if (b.bossState >= 2 && castFromSlot(b, c, 2, 5.2f, 0x03, 1.85f, true, 96.0f, true)) return true;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.0f, 0x02, 1.55f, true, 76.0f, false)) return true;
    return castFromSlot(b, c, 0, 2.8f, 0x01, 1.40f, false, 0.0f, false);
}

bool handleKenzin(Entity& b, BossContext& c) {
    return castFromSlot(b, c, 0, 3.4f, 0x01, 1.40f, false, 0.0f, false);
}

bool handleKhadis(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.50f && castFromSlot(b, c, 1, 5.0f, 0x02, 1.60f, true, 80.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.5f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleKilghern(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.50f && castFromSlot(b, c, 1, 5.0f, 0x02, 1.55f, true, 72.0f, true)) return true;
    return castFromSlot(b, c, 0, 3.6f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleKrull(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.55f && castFromSlot(b, c, 1, 4.8f, 0x02, 1.60f, true, 76.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.2f, 0x01, 1.35f, false, 0.0f, false);
}

bool handleLachriel(Entity& b, BossContext& c) {
    return castFromSlot(b, c, 0, 3.2f, 0x01, 1.40f, false, 0.0f, false);
}

bool handleMedusa(Entity& b, BossContext& c) {
    // Periodic petrify/stun gaze
    if (castFromSlot(b, c, 1, 6.2f, 0x02, 1.45f, true, 84.0f, true)) return true;
    return castFromSlot(b, c, 0, 3.2f, 0x01, 1.30f, false, 0.0f, false);
}

bool handleMilline(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.50f && castFromSlot(b, c, 1, 5.2f, 0x02, 1.50f, true, 80.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.4f, 0x01, 1.30f, false, 0.0f, false);
}

bool handleNecromencer(Entity& b, BossContext& c) {
    if (hpFracOf(b) < 0.65f) b.bossState = 1;
    if (b.bossState >= 1 && b.bossSkillCooldowns[2] <= 0.0f) {
        b.bossSkillCooldowns[2] = 10.0f;
        if (c.onSelfHeal) c.onSelfHeal(b, std::max(1, b.stats.maxHp / 18));
        return true;
    }
    if (castFromSlot(b, c, 1, 4.5f, 0x02, 1.55f, true, 88.0f, false)) return true;
    return castFromSlot(b, c, 0, 3.3f, 0x01, 1.30f, false, 0.0f, false);
}

bool handlePhrysia(Entity& b, BossContext& c) {
    if (castFromSlot(b, c, 1, 5.0f, 0x02, 1.55f, true, 80.0f, true)) return true;
    return castFromSlot(b, c, 0, 3.4f, 0x01, 1.30f, false, 0.0f, false);
}

bool handleSatan(Entity& b, BossContext& c) {
    const float hf = hpFracOf(b);
    if (hf < 0.40f) b.bossState = 2;
    else if (hf < 0.70f) b.bossState = 1;
    if (b.bossState >= 2 && castFromSlot(b, c, 2, 5.0f, 0x03, 1.85f, true, 104.0f, true)) return true;
    if (b.bossState >= 1 && castFromSlot(b, c, 1, 4.0f, 0x02, 1.60f, true, 84.0f, false)) return true;
    return castFromSlot(b, c, 0, 2.9f, 0x01, 1.40f, false, 0.0f, false);
}

bool handleSilverDragon(Entity& b, BossContext& c) {
    // 1:1 CHARBOSS_ProcessAIForSilverDragon @ 0x083230:
    // distance > 7 tiles (112px) -> ranged breath (0x77);
    // close range -> left sweep (0x78), center breath (0x79), right sweep (0x7a) by target X delta.
    if (!c.target) return false;
    uint16_t act = 0x79;
    bool isAoe = true;
    float radius = 96.0f;
    if (c.distToTargetPx > 112.0f) {
        act = 0x77;
        isAoe = false;
        radius = 0.0f;
    } else {
        const float dx = c.target->pos.x - b.pos.x;
        if (dx < -8.0f) act = 0x78;
        else if (dx > 16.0f) act = 0x7a;
        else act = 0x79;
    }
    if (b.bossSkillCooldowns[0] > 0.0f) return false;
    b.bossSkillCooldowns[0] = (hpFracOf(b) < 0.45f) ? 2.6f : 3.4f;
    b.bossAiCooldown = std::max(b.bossAiCooldown, 1.1f);
    b.attackAnimTimer = 0.42f;
    b.animTimer = 0.0f;
    if (c.onCastSkill) {
        c.onCastSkill(b, *c.target, act, isAoe ? 1.75f : 1.50f, isAoe, radius, (act == 0x79));
    }
    return true;
}

bool handleDarkAddPart(Entity& b, BossContext& c) {
    // 1:1 CHARBOSS_ProcessAIOnCombat @ 0x081352: casts actId 0x85
    if (!c.target || b.bossSkillCooldowns[0] > 0.0f) return false;
    b.bossSkillCooldowns[0] = 4.5f;
    b.bossAiCooldown = 1.2f;
    if (c.onCastSkill) {
        c.onCastSkill(b, *c.target, 0x85, 1.25f, true, 64.0f, false);
    }
    return true;
}

} // namespace

BossArchetype BossAi::classify(uint16_t monId) {
    switch (monId) {
        case 316: return BossArchetype::AdelaSnake;
        case 160: return BossArchetype::Brugal;
        case 153: case 433: case 446: return BossArchetype::Ceres1;
        case 295: return BossArchetype::Ceres2;
        case 161: case 444: return BossArchetype::Dakon;
        case 297: case 313: case 436: case 447: return BossArchetype::DarkDevil;
        case 235: case 449: return BossArchetype::DrolenKing;
        case 56: return BossArchetype::EvilSpirit;
        case 11: case 441: case 475: return BossArchetype::Judar;
        case 155: return BossArchetype::Judehka;
        case 222: return BossArchetype::Kain1;
        case 223: case 450: return BossArchetype::Kain2;
        case 184: return BossArchetype::Kenzin;
        case 312: case 432: case 445: return BossArchetype::Khadis;
        case 32: case 431: case 477: return BossArchetype::Kilghern;
        case 23: case 448: return BossArchetype::Krull;
        case 162: case 400: return BossArchetype::Lachriel;
        case 135: case 435: case 442: case 465: case 478: return BossArchetype::Medusa;
        case 108: return BossArchetype::Milline;
        case 46: case 434: case 451: case 464: case 476: return BossArchetype::Necromencer;
        case 187: return BossArchetype::Phrysia;
        case 10: case 440: case 466: case 480: return BossArchetype::Satan;
        case 186: case 296: case 424: case 443: return BossArchetype::SilverDragon;
        case 314: case 317: return BossArchetype::DarkAddPart;
        default: return BossArchetype::None;
    }
}

const char* BossAi::archetypeName(BossArchetype arch) {
    switch (arch) {
        case BossArchetype::AdelaSnake: return "AdelaSnake";
        case BossArchetype::Brugal: return "Brugal";
        case BossArchetype::Ceres1: return "Ceres1";
        case BossArchetype::Ceres2: return "Ceres2";
        case BossArchetype::Dakon: return "Dakon";
        case BossArchetype::DarkDevil: return "DarkDevil";
        case BossArchetype::DrolenKing: return "DrolenKing";
        case BossArchetype::EvilSpirit: return "EvilSpirit";
        case BossArchetype::Judar: return "Judar";
        case BossArchetype::Judehka: return "Judehka";
        case BossArchetype::Kain1: return "Kain1";
        case BossArchetype::Kain2: return "Kain2";
        case BossArchetype::Kenzin: return "Kenzin";
        case BossArchetype::Khadis: return "Khadis";
        case BossArchetype::Kilghern: return "Kilghern";
        case BossArchetype::Krull: return "Krull";
        case BossArchetype::Lachriel: return "Lachriel";
        case BossArchetype::Medusa: return "Medusa";
        case BossArchetype::Milline: return "Milline";
        case BossArchetype::Necromencer: return "Necromencer";
        case BossArchetype::Phrysia: return "Phrysia";
        case BossArchetype::Satan: return "Satan";
        case BossArchetype::SilverDragon: return "SilverDragon";
        case BossArchetype::DarkAddPart: return "DarkAddPart";
        default: return "None";
    }
}

bool BossAi::tick(Entity& boss, float dt, BossContext& ctx) {
    if (!boss.alive) return false;
    if (dt > 0.0f) {
        boss.bossAiCooldown = std::max(0.0f, boss.bossAiCooldown - dt);
        for (float& cd : boss.bossSkillCooldowns) {
            cd = std::max(0.0f, cd - dt);
        }
    }
    if (!ctx.target || !ctx.target->alive) return false;
    if (boss.bossAiCooldown > 0.0f) return false;
    (void)nextBossRng;

    switch (classify(boss.refId)) {
        case BossArchetype::AdelaSnake: return handleAdelaSnake(boss, ctx);
        case BossArchetype::Brugal: return handleBrugal(boss, ctx);
        case BossArchetype::Ceres1: return handleCeres1(boss, ctx);
        case BossArchetype::Ceres2: return handleCeres2(boss, ctx);
        case BossArchetype::Dakon: return handleDakon(boss, ctx);
        case BossArchetype::DarkDevil: return handleDarkDevil(boss, ctx);
        case BossArchetype::DrolenKing: return handleDrolenKing(boss, ctx);
        case BossArchetype::EvilSpirit: return handleEvilSpirit(boss, ctx);
        case BossArchetype::Judar: return handleJudar(boss, ctx);
        case BossArchetype::Judehka: return handleJudehka(boss, ctx);
        case BossArchetype::Kain1: return handleKain1(boss, ctx);
        case BossArchetype::Kain2: return handleKain2(boss, ctx);
        case BossArchetype::Kenzin: return handleKenzin(boss, ctx);
        case BossArchetype::Khadis: return handleKhadis(boss, ctx);
        case BossArchetype::Kilghern: return handleKilghern(boss, ctx);
        case BossArchetype::Krull: return handleKrull(boss, ctx);
        case BossArchetype::Lachriel: return handleLachriel(boss, ctx);
        case BossArchetype::Medusa: return handleMedusa(boss, ctx);
        case BossArchetype::Milline: return handleMilline(boss, ctx);
        case BossArchetype::Necromencer: return handleNecromencer(boss, ctx);
        case BossArchetype::Phrysia: return handlePhrysia(boss, ctx);
        case BossArchetype::Satan: return handleSatan(boss, ctx);
        case BossArchetype::SilverDragon: return handleSilverDragon(boss, ctx);
        case BossArchetype::DarkAddPart: return handleDarkAddPart(boss, ctx);
        default: return false;
    }
}

} // namespace inotia3::native
