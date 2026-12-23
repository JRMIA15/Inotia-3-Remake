#include "native_hud_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace inotia3 {

namespace {

inline void hashMix(uint64_t& h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
}

inline void hashStr(uint64_t& h, const std::string& s) {
    for (unsigned char c : s) hashMix(h, c);
}

} // namespace

void buildNativeHudState(const native::GameApp& app,
                         LivePartyState& outParty,
                         GameUiSnapshot& outUi) {
    const auto& db = app.database();
    const auto& party = app.partyEntities();
    const auto& present = app.partyPresentFlags();
    const auto& inv = app.inventory();
    const int activeIdx = std::clamp(app.activePartyIndex(), 0, 2);
    int menuIdx = std::clamp(app.menuCharIdx(), 0, 2);
    if (!present[static_cast<size_t>(menuIdx)]) menuIdx = activeIdx;

    outUi = GameUiSnapshot{};
    if (app.mode() == native::AppMode::PauseMenu) {
        outUi.gameState = 3;
        outUi.uiViewState = app.pauseTab() + 1;
        outUi.inSkillEquip = (app.pauseTab() == 2);
    } else if (app.mode() == native::AppMode::Shop) {
        outUi.gameState = 4;
        outUi.uiViewState = app.shop().isSellMode() ? 2 : 1;
    } else if (app.mode() == native::AppMode::Mixture) {
        outUi.gameState = 5;
        outUi.uiViewState = app.mixture().cursor() + 1;
    } else if (app.mode() == native::AppMode::Cutscene) {
        outUi.inStoryCutscene = (app.eventVm().activeEventId != 0);
        outUi.cutsceneSkipAvailable = app.eventVm().skippable;
    }

    outParty = LivePartyState{};
    outParty.activeIndex = activeIdx;
    outParty.menuCharIndex = menuIdx;
    outParty.menuCharName = party[static_cast<size_t>(menuIdx)].name;
    outParty.mapId = app.worldMap().mapId();
    outParty.mapName = app.worldMap().mapName();
    outParty.camX = static_cast<int>(app.worldMap().camera().x);
    outParty.camY = static_cast<int>(app.worldMap().camera().y);
    outParty.shortcutPage = static_cast<uint8_t>(app.shortcutPageIndex());

    int pSize = 0;
    for (int i = 0; i < 3; ++i) {
        if (!present[static_cast<size_t>(i)]) continue;
        ++pSize;
        const auto& e = party[static_cast<size_t>(i)];
        LivePartyMember m;
        m.present = true;
        m.active = (i == activeIdx);
        m.ptr = static_cast<uint32_t>(i + 1);
        m.classId = e.classId;
        m.className = db.className(e.classId);
        m.name = e.name;
        m.hp = e.hp;
        m.maxHp = std::max(1, e.stats.maxHp);
        m.mp = e.mp;
        m.maxMp = std::max(1, e.stats.maxMp);
        m.level = e.level;
        m.exp = e.exp;
        m.nextExp = std::max(1u, native::nextExpForLevel(e.level));
        m.expPercent = std::clamp(static_cast<int>((static_cast<uint64_t>(m.exp) * 100ULL) / m.nextExp), 0, 100);
        m.portraitIdx = e.portraitIdx;
        m.worldX = static_cast<int>(e.pos.x);
        m.worldY = static_cast<int>(e.pos.y);
        outParty.members[static_cast<size_t>(i)] = std::move(m);
    }
    outParty.partySize = pSize;

    // 6-slot active shortcut bar with real-time item counters & cooldowns
    const int pageBase = app.shortcutPageIndex();
    const int heroMp = party[static_cast<size_t>(activeIdx)].mp;
    for (int i = 0; i < 6; ++i) {
        const auto& sc = inv.shortcuts[static_cast<size_t>(pageBase + i)];
        LiveShortcutSlot sl;
        sl.occupied = (sc.kind != 0);
        sl.kind = sc.kind;
        sl.itemOrActId = sc.id;
        sl.cooldownRemainingSec = sc.cooldownSec;
        sl.cooldownRatio = (sc.maxCooldownSec > 0.0f) ? std::clamp(sc.cooldownSec / sc.maxCooldownSec, 0.0f, 1.0f) : 0.0f;
        if (sc.kind == 1) {
            int slv = party[static_cast<size_t>(activeIdx)].skillLevel(sc.id);
            auto meta = db.actSkillMeta(sc.id, std::max(1, slv));
            sl.iconAtlasIdx = static_cast<int16_t>(db.skillAtlasIndexForAct(sc.id));
            sl.label = meta.name;
            sl.disabled = (slv <= 0);
            sl.lowMp = (heroMp < meta.mpCost);
            sl.colorR = 64; sl.colorG = 98; sl.colorB = 148;
        } else if (sc.kind == 2) {
            sl.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(sc.id));
            sl.itemCount = inv.itemCount(sc.id);
            sl.label = db.itemName(sc.id);
            sl.disabled = (sl.itemCount <= 0);
            sl.colorR = 112; sl.colorG = 86; sl.colorB = 54;
        }
        outParty.slots[static_cast<size_t>(i)] = std::move(sl);
    }

    // Learned skills for the currently selected menu party member (independent of field leader)
    const auto& menuChar = party[static_cast<size_t>(menuIdx)];
    const auto& cskills = db.activeSkillsForClass(static_cast<uint8_t>(menuChar.classId));
    for (size_t i = 0; i < 8 && i < cskills.size(); ++i) {
        int slv = menuChar.skillLevel(cskills[i].actId);
        outParty.learnedSkills[i] = {slv > 0, cskills[i].actId, static_cast<int16_t>(cskills[i].iconId),
                                     static_cast<uint8_t>(slv), cskills[i].name};
    }

    // Active buffs: ONLY timed buffs (remainingSec > 0), no passive clutter
    uint64_t bh = 14695981039346656037ULL;
    for (const auto& b : party[static_cast<size_t>(activeIdx)].buffs) {
        if (b.remainingSec <= 0.0f) continue;
        int remSec = static_cast<int>(std::ceil(b.remainingSec));
        float ratio = (b.durationSec > 0.0f) ? std::clamp(b.remainingSec / b.durationSec, 0.0f, 1.0f) : 0.0f;
        outParty.activeEffects.push_back({b.name, b.isDebuff, true, remSec, ratio});
        hashStr(bh, b.name);
        hashMix(bh, static_cast<uint64_t>(remSec));
        hashMix(bh, b.isDebuff ? 1ULL : 0ULL);
    }
    outParty.activeEffectsHash = bh;

    // Structured Quest Journal with specific target monster/item names & progress
    uint64_t qh = 14695981039346656037ULL;
    for (const auto& aq : app.questManager().active) {
        QuestMetaInfo meta = db.questMeta(aq.questId);
        LiveQuestEntry qe;
        qe.questId = aq.questId;
        qe.isMainQuest = meta.isMainQuest;
        qe.complete = (aq.complete != 0);
        qe.completeType = meta.completeType;
        qe.beginNpcId = meta.beginNpcId;
        qe.endNpcId = meta.endNpcId;
        qe.targetMapId = meta.targetMapId;
        qe.title = meta.title.empty() ? ("Quest " + std::to_string(aq.questId)) : meta.title;
        qe.summary = meta.summary;
        qe.completeSummary = meta.completeSummary;
        if (meta.endNpcId >= 0) qe.turnInNpc = db.npcName(static_cast<uint16_t>(meta.endNpcId));
        if (meta.targetMapId >= 0) qe.targetMapName = db.mapName(static_cast<uint16_t>(meta.targetMapId));

        if (!meta.objectives.empty()) {
            for (size_t oi = 0; oi < meta.objectives.size(); ++oi) {
                const auto& obj = meta.objectives[oi];
                LiveQuestObjective lo;
                lo.required = std::max<int>(1, obj.requiredCount);
                if (meta.completeType == 1 || meta.completeType == 2) {
                    lo.label = db.itemName(obj.targetId);
                    lo.current = std::min(lo.required, inv.itemCount(obj.targetId));
                    const auto& drops = db.questDropMonstersForItem(obj.targetId);
                    if (!drops.empty()) {
                        lo.dropSource = db.monsterName(drops[0]);
                    }
                } else if (meta.completeType == 4) {
                    lo.label = db.monsterName(obj.targetId);
                    int pval = (oi < 4) ? static_cast<int>(aq.objProgress[oi]) : 0;
                    if (pval == 0 && oi == 0 && aq.progress > 0 && meta.objectives.size() == 1) {
                        pval = static_cast<int>(aq.progress);
                    }
                    lo.current = std::min(lo.required, pval);
                } else {
                    lo.label = qe.turnInNpc.empty() ? qe.title : ("Talk to " + qe.turnInNpc);
                    lo.current = qe.complete ? 1 : 0;
                    lo.required = 1;
                }
                if (lo.label.empty()) lo.label = qe.title;
                lo.done = (lo.current >= lo.required) || qe.complete;
                qe.objectives.push_back(std::move(lo));
            }
        } else {
            LiveQuestObjective lo;
            lo.label = qe.turnInNpc.empty() ? qe.title : ("Report to " + qe.turnInNpc);
            lo.current = qe.complete ? 1 : 0;
            lo.required = 1;
            lo.done = qe.complete;
            qe.objectives.push_back(std::move(lo));
        }

        if (qe.complete) {
            qe.actionHint = qe.turnInNpc.empty() ? "Ready to turn in" : ("Turn in to " + qe.turnInNpc);
        } else if (!qe.objectives.empty()) {
            const auto& first = qe.objectives[0];
            if (meta.completeType == 4) qe.actionHint = "Hunt " + first.label;
            else if (meta.completeType == 1 || meta.completeType == 2) qe.actionHint = "Collect " + first.label;
            else qe.actionHint = first.label;
        }
        hashMix(qh, qe.questId);
        hashMix(qh, qe.complete ? 1ULL : 0ULL);
        for (const auto& o : qe.objectives) {
            hashMix(qh, static_cast<uint64_t>(o.current));
            hashMix(qh, static_cast<uint64_t>(o.required));
        }
        outParty.quests.push_back(std::move(qe));
    }
    outParty.questStateHash = qh;

    // Deduplicated Map Markers (cluster portals by destination map so markers never stack)
    uint64_t mh = 14695981039346656037ULL;
    struct PortalCluster { int sumX = 0, sumY = 0, count = 0; uint16_t destMapId = 0; };
    std::unordered_map<uint16_t, PortalCluster> portalClusters;
    for (const auto& p : app.worldMap().data().portals) {
        auto& c = portalClusters[p.destMapId];
        c.sumX += p.x;
        c.sumY += p.y;
        c.count += 1;
        c.destMapId = p.destMapId;
    }
    for (const auto& kv : portalClusters) {
        const auto& c = kv.second;
        LiveMapMarker mk;
        mk.kind = MapMarkerKind::Portal;
        mk.tileX = c.sumX / std::max(1, c.count);
        mk.tileY = c.sumY / std::max(1, c.count);
        mk.refId = c.destMapId;
        std::string destName = db.mapName(c.destMapId);
        mk.title = destName.empty() ? ("Area " + std::to_string(c.destMapId)) : destName;
        mk.detail = "Exit";
        hashMix(mh, mk.refId);
        hashMix(mh, static_cast<uint64_t>((mk.tileX << 8) | mk.tileY));
        outParty.mapMarkers.push_back(std::move(mk));
    }

    // Quest NPC markers on current map
    for (const auto& npc : app.npcs()) {
        for (const auto& q : outParty.quests) {
            if (q.endNpcId == static_cast<int16_t>(npc.refId)) {
                LiveMapMarker mk;
                mk.kind = q.complete ? MapMarkerKind::QuestNpcTurnIn : MapMarkerKind::QuestNpcActive;
                mk.tileX = static_cast<int>(npc.pos.x) / 16;
                mk.tileY = static_cast<int>(npc.pos.y) / 16;
                mk.refId = npc.refId;
                mk.questLinked = true;
                mk.title = npc.name;
                mk.detail = q.complete ? "Turn In Quest" : q.title;
                hashMix(mh, mk.refId);
                hashMix(mh, static_cast<uint64_t>(mk.kind));
                outParty.mapMarkers.push_back(std::move(mk));
                break;
            }
        }
    }
    if (!outParty.quests.empty() && outParty.quests[0].targetMapId >= 0 &&
        outParty.quests[0].targetMapId != outParty.mapId && !outParty.quests[0].targetMapName.empty()) {
        outParty.offMapQuestHint = "Quest in " + outParty.quests[0].targetMapName;
    }
    outParty.mapMarkersHash = mh;

    // Pause Tab Stats for menuCharIndex
    const auto& me = party[static_cast<size_t>(menuIdx)];
    outParty.menuStats.valid = true;
    outParty.menuStats.className = db.className(me.classId);
    outParty.menuStats.level = me.level;
    outParty.menuStats.baseStat = {me.baseStats.str, me.baseStats.dex, me.baseStats.vit, me.baseStats.intel, me.baseStats.men};
    outParty.menuStats.bonusStat = {me.bonusStats.str, me.bonusStats.dex, me.bonusStats.vit, me.bonusStats.intel, me.bonusStats.men};
    for (int k = 0; k < 5; ++k) {
        outParty.menuStats.totalStat[static_cast<size_t>(k)] =
            outParty.menuStats.baseStat[static_cast<size_t>(k)] + outParty.menuStats.bonusStat[static_cast<size_t>(k)];
    }
    outParty.menuStats.physDmg = me.stats.physDmg;
    outParty.menuStats.magDmg = me.stats.magDmg;
    outParty.menuStats.physDef = me.stats.physDef;
    outParty.menuStats.magDef = me.stats.magDef;
    outParty.menuStats.physCritTenths = static_cast<int>(me.stats.critPct * 10.0f);
    outParty.menuStats.magCritTenths = static_cast<int>(me.stats.critPct * 10.0f);
    outParty.menuStats.physEvdTenths = static_cast<int>(me.stats.evadePct * 10.0f);
    outParty.menuStats.magEvdTenths = static_cast<int>(me.stats.evadePct * 10.0f);
    uint64_t sh = 14695981039346656037ULL;
    hashMix(sh, static_cast<uint64_t>(menuIdx));
    hashMix(sh, static_cast<uint64_t>(me.level));
    hashMix(sh, static_cast<uint64_t>(me.stats.physDmg));
    hashMix(sh, static_cast<uint64_t>(me.stats.physDef));
    hashMix(sh, static_cast<uint64_t>(me.statPoints));
    hashMix(sh, static_cast<uint64_t>(me.skillPoints));
    for (const auto& ls : outParty.learnedSkills) {
        hashMix(sh, static_cast<uint64_t>(ls.learned ? ls.level : 0));
    }
    outParty.menuStatsHash = sh;

    // Pause Tab Equip for menuCharIndex
    outParty.menuEquip.valid = true;
    outParty.menuEquip.gold = inv.gold;
    uint64_t eh = 14695981039346656037ULL;
    hashMix(eh, static_cast<uint64_t>(inv.gold));
    hashMix(eh, static_cast<uint64_t>(app.pauseCursor()));
    hashMix(eh, app.pauseDetailOpen() ? 1ULL : 0ULL);
    for (int s = 0; s < 8; ++s) {
        uint16_t eid = inv.equipped[static_cast<size_t>(menuIdx)][static_cast<size_t>(s)];
        if (eid > 0) {
            LiveItemSummary is;
            int d = 0, md = 0;
            int pwr = db.itemBasePower(eid, d, md);
            is.minDmg = pwr;
            is.maxDmg = pwr;
            is.equipLevel = db.itemReqLevel(eid);
            is.def = d;
            is.magDef = md;
            is.present = true;
            is.itemId = eid;
            is.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(eid));
            is.equipSlot = s;
            is.name = db.itemName(eid);
            outParty.menuEquip.equipped[static_cast<size_t>(s)] = std::move(is);
            hashMix(eh, eid);
        }
    }
    if (app.mode() == native::AppMode::PauseMenu && app.pauseTab() == 1 &&
        app.pauseDetailOpen() && app.pauseCursor() >= 0 &&
        app.pauseCursor() < static_cast<int>(inv.bag.size())) {
        uint16_t bid = inv.bag[static_cast<size_t>(app.pauseCursor())].itemId;
        LiveItemSummary sel;
        int d = 0, md = 0;
        int pwr = db.itemBasePower(bid, d, md);
        sel.minDmg = pwr;
        sel.maxDmg = pwr;
        sel.equipLevel = db.itemReqLevel(bid);
        sel.def = d;
        sel.magDef = md;
        sel.present = true;
        sel.itemId = bid;
        sel.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(bid));
        sel.equipSlot = db.itemEquipSlot(bid);
        sel.name = db.itemName(bid);
        outParty.menuEquip.selectedFromInventory = true;
        outParty.menuEquip.compareSlot = sel.equipSlot;
        outParty.menuEquip.selectedItem = std::move(sel);
        hashMix(eh, bid);
    }
    outParty.menuEquipHash = eh;

    uint64_t ph = 14695981039346656037ULL;
    hashMix(ph, static_cast<uint64_t>(outParty.partySize));
    hashMix(ph, static_cast<uint64_t>(activeIdx));
    hashMix(ph, app.autoBattleEnabled() ? 1ULL : 0ULL);
    for (int i = 0; i < 3; ++i) {
        if (!present[static_cast<size_t>(i)]) continue;
        hashMix(ph, static_cast<uint64_t>(party[static_cast<size_t>(i)].aiMode));
    }
    outParty.menuPartyHash = ph;
}

} // namespace inotia3
