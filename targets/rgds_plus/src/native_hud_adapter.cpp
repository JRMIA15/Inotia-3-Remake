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

void GameUiSnapshot::syncChronicle(const native::GameApp& app) {
    const auto& event = app.eventVm();
    if (!chronicleActive || eventId != int(event.activeEventId) || inStoryCutscene != event.isDbEvent())
        *this = GameUiSnapshot{};
    chronicleActive = true;
    eventId = int(event.activeEventId);
    inStoryCutscene = event.isDbEvent();
    awaitingChoice = !event.choices.empty();
    cutsceneSkipAvailable = !awaitingChoice && event.canSkipDialog();
    canAdvanceDialog = !awaitingChoice && event.canAdvanceDialog();
    revealingDialog = false;
    shown = 0;
    if (!canAdvanceDialog || event.dialogText.empty()) return;

    // Keep one previous page across redraws and scripted waits, never across events.
    if (page != event.dialogText || speaker != event.speaker ||
        portrait != event.activePortraitIdx || narration != event.isCenterNarration) {
        previousPage.swap(page);
        previousSpeaker.swap(speaker);
        page = event.dialogText;
        speaker = event.speaker;
        portrait = event.activePortraitIdx;
        narration = event.isCenterNarration;
    }
    shown = inStoryCutscene ? std::min<size_t>(event.visibleDialogBytes(),page.size()) : page.size();
    revealingDialog = shown < page.size();
    // Publish completed words, not every glyph. Never reveal text ahead of the VM.
    if (revealingDialog) {
        const auto end = page.find_last_of(" \n",shown);
        shown = end == std::string::npos ? 0 : end;
    }
}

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

    if (app.mode() != native::AppMode::Cutscene) outUi = GameUiSnapshot{};
    if (app.mode() == native::AppMode::Title) {
        outUi.titleFocus = app.titleFocus();
    } else if (app.mode() == native::AppMode::PauseMenu) {
        outUi.gameState = 3;
        outUi.uiViewState = app.pauseTab() + 1;
        outUi.inSkillEquip = (app.pauseTab() == 2);
    } else if (app.mode() == native::AppMode::Shop) {
        outUi.gameState = 4;
        outUi.uiViewState = app.shop().tabMode() + 1;
    } else if (app.mode() == native::AppMode::Mixture) {
        outUi.gameState = 5;
        outUi.uiViewState = app.mixture().cursor() + 1;
    } else if (app.mode() == native::AppMode::WorldMap) {
        outUi.gameState = 6;
        outUi.uiViewState = app.worldMapFocusNode() + 1;
    } else if (app.mode() == native::AppMode::Cutscene) {
        outUi.syncChronicle(app);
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
        m.nextExp = std::max(1u, native::nextExpForLevel(e.level, &db));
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

    // Learned Active & Passive skills for the currently selected menu party member (independent of field leader)
    const auto& menuChar = party[static_cast<size_t>(menuIdx)];
    const auto& cskills = db.activeSkillsForClass(static_cast<uint8_t>(menuChar.classId));
    const bool showSkills = app.mode() == native::AppMode::PauseMenu && app.pauseTab() == 2;
    for (size_t i = 0; i < 8 && i < cskills.size(); ++i) {
        int slv = menuChar.skillLevel(cskills[i].actId);
        outParty.learnedSkills[i] = {slv > 0, cskills[i].actId, static_cast<int16_t>(cskills[i].iconId),
                                     static_cast<uint8_t>(slv), std::max<uint8_t>(1, cskills[i].maxLevel),
                                     false, cskills[i].name,
                                     showSkills ? app.skillUpgradeBlock(menuIdx, cskills[i].actId, cskills[i].maxLevel) : "",
                                     showSkills ? cskills[i].description : "",
                                     showSkills && !cskills[i].isPassive ? int(db.evalActManaCost(cskills[i].actId,std::max(1,slv))) : 0,
                                     showSkills ? int(db.neededLevelForSkill(cskills[i].actId,std::min<int>(slv+1,cskills[i].maxLevel))) : 0};
    }
    const auto& pskills = db.passiveSkillsForClass(static_cast<uint8_t>(menuChar.classId));
    for (size_t i = 0; i < 8 && i < pskills.size(); ++i) {
        int slv = menuChar.skillLevel(pskills[i].actId);
        outParty.passiveSkills[i] = {slv > 0, pskills[i].actId, static_cast<int16_t>(pskills[i].iconId),
                                     static_cast<uint8_t>(slv), std::max<uint8_t>(1, pskills[i].maxLevel),
                                     true, pskills[i].name,
                                     showSkills ? app.skillUpgradeBlock(menuIdx, pskills[i].actId, pskills[i].maxLevel) : "",
                                     showSkills ? pskills[i].description : "",
                                     showSkills && !pskills[i].isPassive ? int(db.evalActManaCost(pskills[i].actId,std::max(1,slv))) : 0,
                                     showSkills ? int(db.neededLevelForSkill(pskills[i].actId,std::min<int>(slv+1,pskills[i].maxLevel))) : 0};
    }

    // Cached save slot summaries (no disk I/O per frame)
    for (int s = 0; s < 4; ++s) {
        const auto& sum = app.saveSlotSummary(s);
        outParty.saveSlots[static_cast<size_t>(s)] = {
            sum.exists, sum.heroLevel, sum.gold, sum.heroName,
            db.className(sum.heroClassId),
            db.mapName(static_cast<uint16_t>(sum.mapId))
        };
    }

    // Class Select previews when on ClassSelect screen
    outParty.selectedClassId = app.selectedClassId();
    if (app.mode() == native::AppMode::ClassSelect) {
        for (int i = 0; i < 6; ++i) {
            const auto ci = db.classStarterInfo(i);
            outParty.classPreviews[static_cast<size_t>(i)] = {
                i, ci.portraitIdx, db.skillAtlasIndexForAct(ci.starterActId),
                ci.str, ci.dex, ci.vit, ci.intel, ci.men,
                ci.name, db.actName(ci.starterActId)
            };
        }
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
        if ((meta.flags & 0x20u) != 0u) continue;
        LiveQuestEntry qe;
        qe.questId = aq.questId;
        const auto reward = db.questRewards(aq.questId, party[0].classId);
        qe.rewardLabel = std::to_string(reward.gold) + " G   " + std::to_string(reward.exp) + " EXP";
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
                    lo.current = obj.completionEventId >= 0 && oi < aq.objProgress.size()
                        ? std::min<int>(lo.required, aq.objProgress[oi])
                        : std::min(lo.required, inv.itemCount(obj.targetId));
                    const auto& drops = db.questDropMonstersForItem(obj.targetId);
                    if (meta.completeType == 1 && !drops.empty()) {
                        lo.dropSource = db.monsterName(drops[0]);
                    }
                } else if (meta.completeType == 4 || meta.completeType == 3) {
                    lo.label = meta.completeType == 4 ? db.monsterName(obj.targetId) : db.npcName(obj.targetId);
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

        if (meta.completeType == 2 && !qe.turnInNpc.empty()) {
            qe.actionHint = "Deliver to " + qe.turnInNpc;
            if (!qe.targetMapName.empty()) qe.actionHint += " - " + qe.targetMapName;
        } else if (qe.complete) {
            qe.actionHint = qe.turnInNpc.empty() ? "Ready to turn in" : ("Turn in to " + qe.turnInNpc);
        } else if (!qe.objectives.empty()) {
            const auto& first = qe.objectives[0];
            if (meta.completeType == 4) qe.actionHint = "Hunt " + first.label;
            else if (meta.completeType == 1) qe.actionHint = "Collect " + first.label;
            else if (meta.completeType == 2) qe.actionHint = "Deliver " + first.label;
            else if (meta.completeType == 3) {
                for (const auto& target : qe.objectives)
                    if (target.current < target.required) { qe.actionHint = "Interact: " + target.label; break; }
            }
            else qe.actionHint = first.label;
        }
        hashStr(qh,qe.title);
        hashStr(qh,qe.rewardLabel);
        hashMix(qh, qe.questId);
        hashMix(qh, qe.complete ? 1ULL : 0ULL);
        for (const auto& o : qe.objectives) {
            hashMix(qh, static_cast<uint64_t>(o.current));
            hashMix(qh, static_cast<uint64_t>(o.required));
        }
        outParty.quests.push_back(std::move(qe));
    }
    if(app.mode()==native::AppMode::PauseMenu && app.pauseTab()==4) {
        outParty.journalIndex=app.pauseCursor();
        outParty.journalCompleted=app.completedJournal();
        outParty.journalDetail=app.pauseDetailOpen();
        const auto& completedIds = app.completedJournalIds();
        outParty.completedCount = static_cast<int>(completedIds.size());
        hashMix(qh,outParty.journalIndex);
        hashMix(qh,outParty.journalCompleted);
        hashMix(qh,outParty.journalDetail);
        hashMix(qh,outParty.completedCount);
        if(outParty.journalCompleted && outParty.journalIndex>=0 && outParty.journalIndex<static_cast<int>(completedIds.size())) {
            auto& q=outParty.completedEntry;
            q.questId=completedIds[static_cast<size_t>(outParty.journalIndex)];
            const auto meta=db.questMeta(q.questId);
            const auto reward=db.questRewards(q.questId,party[0].classId);
            q.title=meta.title;
            q.summary=meta.summary.empty()?meta.completeSummary:meta.summary;
            q.isMainQuest=meta.isMainQuest;
            q.complete=true;
            if(meta.endNpcId>=0) q.turnInNpc=db.npcName(meta.endNpcId);
            if(meta.targetMapId>=0) q.targetMapName=db.mapName(meta.targetMapId);
            q.rewardLabel=std::to_string(reward.gold)+" G   "+std::to_string(reward.exp)+" EXP";
            hashMix(qh,q.questId);
            hashStr(qh,q.summary);
            hashStr(qh,q.rewardLabel);
        }
    }
    outParty.questStateHash = qh;

    // Cached Map Markers (keyed on map, quest state, language, and NPC count)
    static int sCachedMapId = -1;
    static int sCachedLangId = -1;
    static size_t sCachedNpcCount = 0;
    static uint64_t sCachedQuestHash = 0;
    static std::vector<LiveMapMarker> sCachedMarkers;
    static std::string sCachedOffMapHint;
    static uint64_t sCachedMarkersHash = 0;
    if (sCachedMapId == outParty.mapId && sCachedLangId == app.languageId() &&
        sCachedNpcCount == app.npcs().size() && sCachedQuestHash == outParty.questStateHash &&
        !sCachedMarkers.empty()) {
        outParty.mapMarkers = sCachedMarkers;
        outParty.offMapQuestHint = sCachedOffMapHint;
        outParty.mapMarkersHash = sCachedMarkersHash;
    } else {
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

        auto getQsMarker = [&app](uint16_t q) { return app.questManager().questState(q); };
        for (const auto& npc : app.npcs()) {
            if (!npc.alive) continue;
            bool added = false;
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
                    added = true;
                    break;
                }
            }
            if (!added && db.hasQuestOfferedByNpc(npc.refId, getQsMarker)) {
                LiveMapMarker mk;
                mk.kind = MapMarkerKind::QuestNpcAvailable;
                mk.tileX = static_cast<int>(npc.pos.x) / 16;
                mk.tileY = static_cast<int>(npc.pos.y) / 16;
                mk.refId = npc.refId;
                mk.questLinked = true;
                mk.title = npc.name;
                mk.detail = "New Quest";
                hashMix(mh, mk.refId);
                hashMix(mh, static_cast<uint64_t>(mk.kind));
                outParty.mapMarkers.push_back(std::move(mk));
            }
        }
        for (const auto& q : outParty.quests) {
            if (q.targetMapId >= 0 && q.targetMapId != outParty.mapId && !q.targetMapName.empty()) {
                outParty.offMapQuestHint = "Quest in " + q.targetMapName;
                break;
            }
        }
        outParty.mapMarkersHash = mh;
        sCachedMapId = outParty.mapId;
        sCachedLangId = app.languageId();
        sCachedNpcCount = app.npcs().size();
        sCachedQuestHash = outParty.questStateHash;
        sCachedMarkers = outParty.mapMarkers;
        sCachedOffMapHint = outParty.offMapQuestHint;
        sCachedMarkersHash = mh;
    }

    // Pause Tab Stats for menuCharIndex
    const auto& me = party[static_cast<size_t>(menuIdx)];
    outParty.menuStats.valid = true;
    outParty.menuStats.className = db.className(me.classId);
    outParty.menuStats.level = me.level;
    outParty.menuStats.statPoints = me.statPoints;
    if (app.mode() == native::AppMode::PauseMenu && app.pauseTab() == 0)
        outParty.menuStats.selectedStat = app.pauseCursor();
    outParty.menuStats.skillPoints = me.skillPoints;
    outParty.menuCharEffects.clear();
    for (const auto& b : me.buffs) {
        if (b.remainingSec <= 0.0f) continue;
        int remSec = static_cast<int>(std::ceil(b.remainingSec));
        float ratio = (b.durationSec > 0.0f) ? std::clamp(b.remainingSec / b.durationSec, 0.0f, 1.0f) : 0.0f;
        outParty.menuCharEffects.push_back({b.name, b.isDebuff, true, remSec, ratio});
    }
    outParty.menuStats.baseStat = {me.baseStats.str, me.baseStats.dex, me.baseStats.vit, me.baseStats.intel, me.baseStats.men};
    const bool hasEffective = me.stats.effectivePrimary.str > 0 || me.stats.effectivePrimary.vit > 0;
    const int effPrim[5] = {
        hasEffective ? me.stats.effectivePrimary.str : (me.baseStats.str + me.bonusStats.str),
        hasEffective ? me.stats.effectivePrimary.dex : (me.baseStats.dex + me.bonusStats.dex),
        hasEffective ? me.stats.effectivePrimary.vit : (me.baseStats.vit + me.bonusStats.vit),
        hasEffective ? me.stats.effectivePrimary.intel : (me.baseStats.intel + me.bonusStats.intel),
        hasEffective ? me.stats.effectivePrimary.men : (me.baseStats.men + me.bonusStats.men),
    };
    for (int k = 0; k < 5; ++k) {
        const auto idx = static_cast<size_t>(k);
        outParty.menuStats.totalStat[idx] = effPrim[k];
        outParty.menuStats.bonusStat[idx] = effPrim[k] - outParty.menuStats.baseStat[idx];
    }
    outParty.menuStats.hitPercent = me.stats.hitPermille / 10;
    outParty.menuStats.physDmg = me.stats.physDmg;
    outParty.menuStats.minPhysDmg = me.stats.minPhysDmg;
    outParty.menuStats.magDmg = me.stats.magDmg;
    outParty.menuStats.physDef = me.stats.physDef;
    outParty.menuStats.magDef = me.stats.magDef;
    outParty.menuStats.physCritTenths = static_cast<int>(me.stats.critPct * 10.0f);
    outParty.menuStats.magCritTenths = static_cast<int>(me.stats.magCritPct * 10.0f);
    outParty.menuStats.physEvdTenths = static_cast<int>(me.stats.evadePct * 10.0f);
    // 1:1 CHAR_Act_M_DD @0x7e008: magic evade is half physical evade
    outParty.menuStats.magEvdTenths = static_cast<int>(me.stats.evadePct * 5.0f);
    uint64_t sh = 14695981039346656037ULL;
    hashMix(sh, static_cast<uint64_t>(menuIdx));
    hashMix(sh, static_cast<uint64_t>(me.level));
    hashMix(sh, static_cast<uint64_t>(me.stats.physDmg));
    hashMix(sh, static_cast<uint64_t>(me.stats.minPhysDmg));
    hashMix(sh, static_cast<uint64_t>(me.stats.physDef));
    hashMix(sh, static_cast<uint64_t>(me.statPoints));
    hashMix(sh, static_cast<uint64_t>(outParty.menuStats.selectedStat + 1));
    hashMix(sh, static_cast<uint64_t>(me.skillPoints));
    for (const auto& ls : outParty.learnedSkills) {
        hashMix(sh, static_cast<uint64_t>(ls.learned ? ls.level : 0));
        hashMix(sh, static_cast<uint64_t>(ls.mp));
        hashMix(sh, static_cast<uint64_t>(ls.need));
        hashStr(sh, ls.upgradeBlock);
    }
    for (const auto& ls : outParty.passiveSkills) {
        hashMix(sh, static_cast<uint64_t>(ls.learned ? ls.level : 0));
        hashMix(sh, static_cast<uint64_t>(ls.mp));
        hashMix(sh, static_cast<uint64_t>(ls.need));
        hashStr(sh, ls.upgradeBlock);
    }
    for (const auto& ef : outParty.menuCharEffects) {
        hashStr(sh, ef.name);
        hashMix(sh, static_cast<uint64_t>(ef.remainingSec));
    }
    const auto& stats = outParty.menuStats;
    for (int i = 0; i < 5; ++i) {
        hashMix(sh, stats.baseStat[i]);
        hashMix(sh, stats.bonusStat[i]);
        hashMix(sh, stats.totalStat[i]);
    }
    for (int v : {stats.hitPercent,stats.magDmg,stats.magDef,stats.physCritTenths,stats.magCritTenths,
                  stats.physEvdTenths,stats.magEvdTenths,int(me.hp),int(me.stats.maxHp),int(me.mp),int(me.stats.maxMp)}) hashMix(sh,v);
    hashMix(sh,me.exp);
    hashMix(sh,outParty.members[static_cast<size_t>(menuIdx)].nextExp);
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
            const auto& est = inv.equippedItems[static_cast<size_t>(menuIdx)][static_cast<size_t>(s)];
            const uint8_t gr = (est.itemId == eid && est.hasCustomRoll()) ? est.grade : 2u;
            const uint8_t en = (est.itemId == eid && est.hasCustomRoll()) ? est.enchantLevel : 0u;
            LiveItemSummary is;
            int minD = 0, maxD = 0, d = 0, md = 0;
            db.itemComputedStats(eid, gr, en, minD, maxD, d, md);
            is.minDmg = minD;
            is.maxDmg = maxD;
            is.equipLevel = db.itemReqLevel(eid);
            is.def = d;
            is.magDef = md;
            is.present = true;
            is.itemId = eid;
            is.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(eid));
            is.equipSlot = s;
            is.name = est.itemId == eid ? native::GameApp::formatItemDisplayName(est,db) : db.itemName(eid);
            hashStr(eh,is.name);
            hashMix(eh,gr);
            hashMix(eh,en);
            outParty.menuEquip.equipped[static_cast<size_t>(s)] = std::move(is);
            hashMix(eh, eid);
        }
    }
    outParty.menuEquip.selectedFromInventory = app.mode() == native::AppMode::PauseMenu &&
        app.pauseTab() == 1 && app.pauseDetailOpen();
    const int bagIndex = outParty.menuEquip.selectedFromInventory ? inv.bagIndexForCell(app.pauseCursor()) : -1;
    if (bagIndex >= 0) {
        const auto& bst = inv.bag[static_cast<size_t>(bagIndex)];
        uint16_t bid = bst.itemId;
        const uint8_t gr = bst.hasCustomRoll() ? bst.grade : 2u;
        const uint8_t en = bst.hasCustomRoll() ? bst.enchantLevel : 0u;
        LiveItemSummary sel;
        int minD = 0, maxD = 0, d = 0, md = 0;
        db.itemComputedStats(bid, gr, en, minD, maxD, d, md);
        sel.minDmg = minD;
        sel.maxDmg = maxD;
        sel.equipLevel = db.itemReqLevel(bid);
        sel.def = d;
        sel.magDef = md;
        sel.present = true;
        sel.itemId = bid;
        sel.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(bid));
        sel.equipSlot = db.itemEquipSlot(bid);
        sel.name = native::GameApp::formatItemDisplayName(bst,db);
        outParty.menuEquip.compareSlot = sel.equipSlot;
        outParty.menuEquip.selectedItem = std::move(sel);
        hashMix(eh, bid);
        hashMix(eh, gr);
        hashMix(eh, en);
    }
    if (app.pauseTab()==1) {
        outParty.menuEquip.confirming=app.pauseConfirmation();
        outParty.menuEquip.page=app.pauseBagPage();
        outParty.menuEquip.cursor=app.pauseCursor();
        hashMix(eh,outParty.menuEquip.confirming);
        hashMix(eh,outParty.menuEquip.page);
        hashMix(eh,outParty.menuEquip.cursor);
        hashMix(eh,outParty.menuEquip.selectedFromInventory);
        hashStr(eh,outParty.menuEquip.selectedItem.name);
    }
    outParty.menuEquipHash = eh;

    uint64_t ph = 14695981039346656037ULL;
    hashMix(ph, static_cast<uint64_t>(outParty.partySize));
    hashMix(ph, static_cast<uint64_t>(activeIdx));
    hashMix(ph, app.autoBattleEnabled() ? 1ULL : 0ULL);
    for (int i = 0; i < 3; ++i) {
        if (!present[static_cast<size_t>(i)]) continue;
        outParty.partyAi[i]=int(party[i].aiMode);
        hashMix(ph,outParty.partyAi[i]);
        hashMix(ph,party[i].hp);
        hashMix(ph,party[i].stats.maxHp);
        hashMix(ph,party[i].mp);
        hashMix(ph,party[i].stats.maxMp);
        hashMix(ph,party[i].level);
        hashStr(ph,party[i].name);
        hashMix(ph,party[i].portraitIdx);
    }
    outParty.reserveMercs.clear();
    const auto& rslots = app.mercenaries().reserveSlots();
    for (int ri = 0; ri < static_cast<int>(native::MercenaryManager::kMaxReserveSlots); ++ri) {
        const auto& rm = rslots[static_cast<size_t>(ri)];
        if (!rm.occupied) continue;
        outParty.reserveMercs.push_back({ri, rm.entity.classId, rm.entity.level, rm.entity.portraitIdx,
                                         false, -1, rm.entity.name, db.className(rm.entity.classId)});
        hashStr(ph, rm.entity.name);
        hashMix(ph, static_cast<uint64_t>(rm.entity.classId));
        hashMix(ph, static_cast<uint64_t>(ri));
        hashMix(ph, static_cast<uint64_t>(rm.entity.level));
    }
    outParty.menuPartyHash = ph;

    // Companion deck state (populated only for the currently active non-field mode)
    auto& comp = outParty.companion;
    uint64_t ch = 14695981039346656037ULL;
    if (app.mode() == native::AppMode::Shop) {
        const auto& shObj = app.shop();
        comp.shopIsStorage = shObj.isStorageMode();
        comp.shopTab = shObj.tabMode();
        comp.shopCursor = shObj.cursor();
        comp.bagCount = static_cast<int>(inv.bag.size());
        comp.storageCount = static_cast<int>(inv.storage.size());
        comp.shopTitle = comp.shopIsStorage ? "Storage Box" : db.npcName(shObj.npcId());
        comp.shopCount = comp.shopIsStorage
            ? (comp.shopTab == 0 ? comp.bagCount : comp.storageCount)
            : (comp.shopTab == 0 ? static_cast<int>(shObj.catalogCount()) : comp.bagCount);
        if (comp.shopCursor >= 0 && comp.shopCursor < comp.shopCount) {
            uint16_t itemId = 0;
            uint8_t optCnt = 0, ench = 0, grade = 2;
            if (comp.shopIsStorage) {
                const auto& st = (comp.shopTab == 0) ? inv.bag[static_cast<size_t>(comp.shopCursor)]
                                                     : inv.storage[static_cast<size_t>(comp.shopCursor)];
                itemId = st.itemId; optCnt = st.optionCount; ench = st.enchantLevel;
                grade = st.hasCustomRoll() ? st.grade : 2u;
            } else if (comp.shopTab == 0) {
                const auto& slot = shObj.catalogSlot(static_cast<size_t>(comp.shopCursor));
                itemId = slot.itemId;
                comp.shopSelectedPrice = slot.buyPrice;
            } else {
                const auto& st = inv.bag[static_cast<size_t>(comp.shopCursor)];
                itemId = st.itemId; optCnt = st.optionCount; ench = st.enchantLevel;
                grade = st.hasCustomRoll() ? st.grade : 2u;
                comp.shopSelectedPrice = (comp.shopTab == 1)
                    ? db.itemSellPrice(itemId, optCnt, ench, grade)
                    : (itemId == 34u ? native::ShopSession::kRepairFlatPrice : 0);
            }
            if (itemId > 0) {
                int d = 0, md = 0;
                int pwr = db.itemBasePower(itemId, d, md);
                if(!comp.shopIsStorage && comp.shopTab==2)
                    comp.shopSellValue=db.itemSellPrice(itemId,optCnt,ench,grade);
                const auto recovery = db.itemRecoverInfo(itemId);
                if (recovery.type && (recovery.minVal || recovery.maxVal)) {
                    comp.shopUse = std::string("Restore ") + std::to_string(recovery.minVal);
                    if (recovery.maxVal > recovery.minVal)
                        comp.shopUse += "-" + std::to_string(recovery.maxVal);
                    comp.shopUse += recovery.type == 2 ? " MP" : (recovery.type == 3 ? " HP / MP" : " HP");
                } else if (db.isQuestItem(itemId)) comp.shopUse = "Quest item";
                else if (db.isMercenarySoulItem(itemId)) comp.shopUse = "Mercenary seal";
                comp.shopCanEnchant = (db.itemClassFlags(itemId) & 0x06u) != 0;
                comp.shopSelectedItem.present = true;
                comp.shopSelectedItem.itemId = itemId;
                comp.shopSelectedItem.iconAtlasIdx = static_cast<int16_t>(db.itemIconId(itemId));
                comp.shopSelectedItem.equipSlot = db.itemEquipSlot(itemId);
                comp.shopSelectedItem.equipLevel = db.itemReqLevel(itemId);
                comp.shopSelectedItem.minDmg = pwr;
                comp.shopSelectedItem.maxDmg = pwr;
                comp.shopSelectedItem.def = d;
                comp.shopSelectedItem.magDef = md;
                comp.shopSelectedItem.name = db.itemName(itemId);
                if (ench > 0) comp.shopSelectedItem.name += " +" + std::to_string(ench);
                const int eqSlot = comp.shopSelectedItem.equipSlot;
                if (eqSlot >= 0 && eqSlot < 8) {
                    comp.shopCompareSlot = eqSlot;
                    uint16_t eid = inv.equipped[static_cast<size_t>(activeIdx)][static_cast<size_t>(eqSlot)];
                    if (eid > 0) {
                        int ed = 0, emd = 0;
                        int ep = db.itemBasePower(eid, ed, emd);
                        comp.shopCompareEquipped.present = true;
                        comp.shopCompareEquipped.itemId = eid;
                        comp.shopCompareEquipped.minDmg = ep;
                        comp.shopCompareEquipped.maxDmg = ep;
                        comp.shopCompareEquipped.def = ed;
                        comp.shopCompareEquipped.magDef = emd;
                        comp.shopCompareEquipped.name = db.itemName(eid);
                    }
                }
            }
        }
        hashMix(ch, static_cast<uint64_t>(comp.shopIsStorage));
        hashMix(ch, static_cast<uint64_t>(comp.shopTab));
        hashMix(ch, static_cast<uint64_t>(comp.shopCursor));
        hashMix(ch, static_cast<uint64_t>(comp.shopCount));
        hashMix(ch, static_cast<uint64_t>(comp.shopSelectedItem.itemId));
        hashMix(ch, static_cast<uint64_t>(comp.shopSelectedPrice));
        hashStr(ch, comp.shopSelectedItem.name);
        hashStr(ch,comp.shopUse);
        hashMix(ch,comp.shopSellValue);
        hashMix(ch,comp.shopCanEnchant);
        hashMix(ch,comp.shopCompareEquipped.itemId);
        hashMix(ch, static_cast<uint64_t>(inv.gold));
    } else if (app.mode() == native::AppMode::Mixture) {
        const auto& mx = app.mixture();
        comp.mixCursor = mx.cursor();
        comp.mixCount = static_cast<int>(mx.recipeCount());
        if (comp.mixCount > 0 && comp.mixCursor >= 0 && comp.mixCursor < comp.mixCount) {
            const auto rec = db.mixtureRecipe(mx.recipeIdAt(static_cast<size_t>(comp.mixCursor)));
            comp.mixCanCraft = mx.canCraft(comp.mixCursor, inv, db);
            comp.mixResultName = db.itemName(rec.resultItemId);
            comp.mixResultIcon = static_cast<int16_t>(db.itemIconId(rec.resultItemId));
            comp.mixIngCount = 0;
            for (int s = 0; s < 5; ++s) {
                const auto& ing = rec.ingredients[static_cast<size_t>(s)];
                if (ing.itemId <= 0 || ing.count == 0) continue;
                comp.mixIngredients[static_cast<size_t>(comp.mixIngCount++)] = {
                    db.itemName(static_cast<uint16_t>(ing.itemId)),
                    static_cast<int16_t>(db.itemIconId(static_cast<uint16_t>(ing.itemId))),
                    inv.itemCount(static_cast<uint16_t>(ing.itemId)),
                    static_cast<int>(ing.count)
                };
            }
        }
        hashMix(ch, static_cast<uint64_t>(comp.mixCursor));
        hashMix(ch, static_cast<uint64_t>(comp.mixCount));
        hashMix(ch, comp.mixCanCraft ? 1ULL : 0ULL);
        for (int i = 0; i < comp.mixIngCount; ++i) {
            hashMix(ch, static_cast<uint64_t>(comp.mixIngredients[static_cast<size_t>(i)].have));
        }
    } else if (app.mode() == native::AppMode::WorldMap) {
        comp.worldFocusNode = app.worldMapFocusNode();
        const auto foc = db.worldMapNode(static_cast<uint8_t>(comp.worldFocusNode));
        comp.worldFocusName = foc.name.empty() ? ("Region " + std::to_string(comp.worldFocusNode)) : foc.name;
        comp.worldCanWarp = app.canWorldMapWarp(foc.targetMapId);
        const size_t nCnt = db.worldMapNodeCount();
        for (size_t i = 0; i < nCnt; ++i) {
            const auto node = db.worldMapNode(static_cast<uint8_t>(i));
            const bool vis = app.isMapVisited(node.targetMapId);
            const bool here = (node.targetMapId == outParty.mapId);
            if (vis || here || static_cast<int>(i) == comp.worldFocusNode) {
                comp.worldRegions.push_back({
                    static_cast<int>(i), node.targetMapId, vis, here,
                    node.name.empty() ? ("Region " + std::to_string(i)) : node.name
                });
            }
        }
        hashMix(ch, static_cast<uint64_t>(comp.worldFocusNode));
        hashMix(ch, static_cast<uint64_t>(comp.worldRegions.size()));
    } else if (app.mode() == native::AppMode::GameOver) {
        comp.wipeOutCursor = app.wipeOutCursor();
        comp.resurrectionScrolls = inv.itemCount(native::GameApp::kResurrectionScrollItemId);
        hashMix(ch, static_cast<uint64_t>(comp.wipeOutCursor));
        hashMix(ch, static_cast<uint64_t>(comp.resurrectionScrolls));
    }
    comp.companionHash = ch;
}

} // namespace inotia3
