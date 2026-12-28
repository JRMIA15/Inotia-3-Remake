#include "event_vm.hpp"
#include "native_save.hpp"

#include <algorithm>

namespace inotia3::native {

namespace {

bool isSpawnCommand(uint8_t op) {
    return op == 0 || op == 26 || op == 41 || op == 42 || op == 43 || op == 69;
}

inline uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::string eventText(const GameDatabase& db, const EventCallbacks& cb, uint16_t id) {
    if (cb.storyText) {
        auto translated = cb.storyText(id);
        if (!translated.empty()) return translated;
    }
    return db.rawTextString(id);
}

} // namespace

void EventVm::reset() {
    active = false;
    skippable = true;
    isCenterNarration = false;
    waitingForTimer = false;
    waitingForMove = false;
    activePortraitIdx = -1;
    activeSpeakerType = 255;
    activeSpeakerId = 0;
    activeDialogEmotion = 0;
    activeEventId = 0;
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    speaker.clear();
    dialogText.clear();
    dialogHighlight.clear();
    pageSeconds = 0;
    pageRevealed = false;
    choices.clear();
    choiceSlotIndices_.clear();
    pendingChoiceId_ = -1;
    pendingChoiceFocusIdx_ = -1;
    isDbEvent_ = false;
    activeEventFlags_ = 0;
    lastRepeatableEvId_ = 0xFFFF;
    lastRepeatableMapId_ = -1;
    lastRepeatableTileX_ = -999;
    lastRepeatableTileY_ = -999;
    flags.clear();
    completedEvents.clear();
    pendingPages_.clear();
    cmdCur_ = cmdEnd_ = 0;
    hasPendingReg_ = false;
    pendingRegType_ = 2;
    pendingRegId_ = 0;
}

size_t EventVm::visibleDialogBytes() const {
    if (!isDbEvent_ || isCenterNarration || pageRevealed) return dialogText.size();
    constexpr float glyphsPerSecond = 45.0f; // Port pacing, unverified against original timing.
    return std::min(dialogText.size(), static_cast<size_t>(pageSeconds * glyphsPerSecond));
}

void EventVm::showNextPage() {
    dialogText = std::move(pendingPages_.front().text);
    dialogHighlight = std::move(pendingPages_.front().highlight);
    pendingPages_.erase(pendingPages_.begin());
    pageSeconds = 0;
    pageRevealed = false;
}

// Explicit page breaks and soft overflow both pause the same VM command.
// Normalize before measuring so expanded ellipses and accents use renderer widths.
void EventVm::queueDialogPages(const std::string& raw, int columns, int rows) {
    pendingPages_.clear();
    const std::string text = foldLatin1Utf8ToAscii(raw);
    DialogPage block;
    bool highlight = false;
    auto flush = [&]() {
        DialogPage page;
        size_t pos = 0;
        int lines = 0;
        while (pos < block.text.size()) {
            const size_t nl = block.text.find('\n', pos);
            size_t end = std::min({block.text.size(), nl, pos + static_cast<size_t>(columns)});
            if (end < block.text.size() && end != nl) {
                const size_t space = block.text.rfind(' ', end);
                if (space != std::string::npos && space > pos) end = space;
            }
            if (lines) {
                page.text += '\n';
                page.highlight += '\0';
            }
            page.text.append(block.text, pos, end - pos);
            page.highlight.append(block.highlight, pos, end - pos);
            pos = end;
            if (pos == nl) ++pos;
            while (pos < block.text.size() && block.text[pos] == ' ') ++pos;
            if (++lines == rows || pos == block.text.size()) {
                if (page.text.find_first_not_of(" \n") != std::string::npos)
                    pendingPages_.push_back(std::move(page));
                page = {};
                lines = 0;
            }
        }
        block = {};
    };
    for (size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        const char next = i + 1 < text.size() ? text[i + 1] : '\0';
        // Two malformed tags in the shipped tables. Match the surrounding text
        // rather than treating arbitrary ampersands or dollar signs as commands.
        if (ch == '&' && text.compare(i, 7, "&She...") == 0) ch = ' ';
        if (ch == '&' && text.compare(i, 13, "&ASelendryl$B") == 0) ch = '$';
        if (ch == '$' && (next == 'A' || next == 'B')) {
            highlight = next == 'A';
            ++i;
            continue;
        }
        if (ch == '&' && (next == 'P' || next == 'p')) {
            flush();
            ++i;
            continue;
        }
        if (ch == '&' && (next == 'N' || next == 'n')) {
            ch = '\n';
            ++i;
        }
        if (ch == '\r') continue;
        block.text += ch < ' ' && ch != '\n' ? ' ' : ch;
        block.highlight += highlight ? '\1' : '\0';
    }
    flush();
}

void EventVm::markActiveEventCompleteIfOnce() {
    // 1:1 with EVTSYSTEM_UnloadEvent @0x8743c: flags & 0x04 = repeatable/story-blocker event
    if (isDbEvent_ && (activeEventFlags_ & 0x04u) == 0u) {
        completedEvents.insert(activeEventId);
    }
    isDbEvent_ = false;
    activeEventFlags_ = 0;
}

void EventVm::startEvent(uint16_t evId, uint32_t startCmd0Based, uint32_t cmdCount, uint8_t evFlags,
                         const GameDatabase& db, const EventCallbacks& cb) {
    // 1:1 with EVTSYSTEM_LoadEvent @0x86b04: 0-based startCmd direct index
    activeEventId = evId;
    activeEventFlags_ = evFlags;
    cmdCur_ = startCmd0Based;
    cmdEnd_ = cmdCur_ + cmdCount;
    pendingPages_.clear();
    choices.clear();
    choiceSlotIndices_.clear();
    pendingChoiceId_ = -1;
    pendingChoiceFocusIdx_ = -1;
    isDbEvent_ = true;
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    isCenterNarration = false;
    waitingForTimer = false;
    waitingForMove = false;
    activeSpeakerType = 255;
    activeSpeakerId = 0;
    activeDialogEmotion = 0;
    hasPendingReg_ = false;
    skippable = ((evFlags & 0x01u) == 0u);
    active = true;
    stepUntilPause(db, cb, false);
}

bool EventVm::triggerEventById(uint16_t evId, const GameDatabase& db, const EventCallbacks& cb) {
    const GameTable* tEvt = db.table(TableId::EVTINFOBASE);
    if (!tEvt || evId >= tEvt->rowCount || tEvt->rowSize < 8) return false;
    const uint8_t* er = tEvt->data.data() + static_cast<size_t>(evId) * tEvt->rowSize;
    uint16_t startCmd = readU16LE(er + 3);
    uint16_t cmdCnt = readU16LE(er + 5);
    uint8_t evFlags = er[7];
    if (cmdCnt == 0) return false;
    startEvent(evId, startCmd, cmdCnt, evFlags, db, cb);
    return true;
}

bool EventVm::checkAndTriggerEvents(const GameDatabase& db, const EventTriggerContext& ctx,
                                    const EventCallbacks& cb) {
    if (active) return false;
    const GameTable* tEvt = db.table(TableId::EVTINFOBASE);
    const GameTable* tCond = db.table(TableId::EVTCONDBASE);
    if (!tEvt || !tCond || tEvt->rowSize < 8 || tCond->rowSize < 6) return false;

    if (ctx.triggerReason == 0 &&
        (ctx.mapId != lastRepeatableMapId_ ||
         ctx.heroTileX != lastRepeatableTileX_ ||
         ctx.heroTileY != lastRepeatableTileY_)) {
        lastRepeatableEvId_ = 0xFFFF;
    }

    for (uint32_t evId = 0; evId < tEvt->rowCount; ++evId) {
        if (completedEvents.count(static_cast<uint16_t>(evId)) > 0) continue;
        const uint8_t* er = tEvt->data.data() + static_cast<size_t>(evId) * tEvt->rowSize;
        uint16_t condId = readU16LE(er);
        uint8_t condCnt = er[2];
        uint16_t startCmd = readU16LE(er + 3);
        uint16_t cmdCnt = readU16LE(er + 5);
        if (condCnt == 0 || cmdCnt == 0) continue;

        // Single-condition area and quest rows cannot answer a discrete
        // NPC, combat or choice request. Skip before looking up quest state.
        if (condCnt == 1 && condId < tCond->rowCount &&
            (ctx.triggerReason == 1 || ctx.triggerReason == 4 ||
             ctx.triggerReason == 6 || ctx.triggerReason == 7) &&
            tCond->data[static_cast<size_t>(condId) * tCond->rowSize] < 3) continue;

        bool matched = true;
        // A one-shot interaction must not be consumed by an unrelated area
        // or quest event. Those are evaluated by the regular walk/load pass.
        bool matchedTrigger = ctx.triggerReason == 0 || ctx.triggerReason == 5;
        for (uint8_t k = 0; k < condCnt; ++k) {
            uint32_t ci = static_cast<uint32_t>(condId) + k;
            if (ci >= tCond->rowCount) { matched = false; break; }
            const uint8_t* cr = tCond->data.data() + static_cast<size_t>(ci) * tCond->rowSize;
            uint8_t type = cr[0];
            uint8_t sub = cr[1];
            uint32_t param32 = readU32LE(cr + 2);

            // 1:1 with EVTSYSTEM_CheckCondition @0x87138
            if (type == 0) {
                if (static_cast<int>(sub) != ctx.mapId) { matched = false; break; }
                int maxY = static_cast<int>(cr[2]);
                int maxX = static_cast<int>(cr[3]);
                int minY = static_cast<int>(cr[4]);
                int minX = static_cast<int>(cr[5]);
                if (ctx.heroTileX < minX || ctx.heroTileX > maxX ||
                    ctx.heroTileY < minY || ctx.heroTileY > maxY) {
                    matched = false;
                    break;
                }
            } else if (type == 1) {
                uint8_t evState = (completedEvents.count(static_cast<uint16_t>(param32)) > 0) ? 1 : 0;
                if (evState != sub) { matched = false; break; }
            } else if (type == 2) {
                uint8_t qs = cb.getQuestState ? cb.getQuestState(static_cast<uint16_t>(param32)) : 0;
                if (((sub >> qs) & 1u) == 0u) { matched = false; break; }
            } else if (type == 3) {
                if (ctx.triggerReason != 1 || sub != 2 ||
                    ctx.interactedNpcId != static_cast<int>(param32)) {
                    matched = false;
                    break;
                }
                matchedTrigger = true;
            } else if (type == 4) {
                if (ctx.triggerReason != 6 || ctx.objectType != sub ||
                    ctx.objectId != static_cast<uint16_t>(param32)) {
                    matched = false;
                    break;
                }
                matchedTrigger = true;
            } else if (type == 5) {
                if (!ctx.isNewGame) { matched = false; break; }
            } else if (type == 6) {
                if (ctx.triggerReason != 4 || ctx.objectType != sub ||
                    (sub != 0 && ctx.objectId != static_cast<uint16_t>(param32))) {
                    matched = false;
                    break;
                }
                matchedTrigger = true;
            } else if (type == 7) {
                if (ctx.triggerReason != 5) { matched = false; break; }
            } else if (type == 8) {
                if (ctx.triggerReason != 7 ||
                    ctx.choiceFocusIdx != static_cast<int>(sub) ||
                    ctx.choiceId != static_cast<int>(param32)) {
                    matched = false;
                    break;
                }
                matchedTrigger = true;
            } else {
                matched = false;
                break;
            }
        }
        if (matched && matchedTrigger) {
            if ((er[7] & 0x04u) != 0u && ctx.triggerReason == 0) {
                // Re-evaluate flags before suppressing repeat dialogue. An unchanged
                // barrier still consumes the tile so a portal cannot bypass it.
                if (evId == lastRepeatableEvId_ && ctx.mapId == lastRepeatableMapId_ &&
                    ctx.heroTileX == lastRepeatableTileX_ && ctx.heroTileY == lastRepeatableTileY_) {
                    if (ctx.checkingPortal) return true;
                    continue;
                }
                lastRepeatableEvId_ = static_cast<uint16_t>(evId);
                lastRepeatableMapId_ = ctx.mapId;
                lastRepeatableTileX_ = ctx.heroTileX;
                lastRepeatableTileY_ = ctx.heroTileY;
            }
            startEvent(static_cast<uint16_t>(evId), startCmd, cmdCnt, er[7], db, cb);
            return true;
        }
    }
    return false;
}

// Completed events are an unordered set. Only infer a missing actor when the
// recorded party commands are unambiguous, without replaying any story effects.
uint16_t EventVm::soleJoinedActor(const GameDatabase& db) const {
    const auto* info = db.table(TableId::EVTINFOBASE);
    const auto* cmds = db.table(TableId::EVENTDATABASE);
    if (!info || info->rowSize < 8 || !cmds || cmds->rowSize < 10) return 0;
    std::unordered_set<uint16_t> joined, departed;
    for (uint16_t event : completedEvents) {
        if (event >= info->rowCount) continue;
        const auto* row = info->data.data() + event * info->rowSize;
        const uint32_t first = readU16LE(row + 3), end = first + readU16LE(row + 5);
        if (end > cmds->rowCount) return 0;
        for (uint32_t j = first; j < end; ++j) {
            const auto* op = cmds->data.data() + j * cmds->rowSize;
            if (op[0] == 18) joined.insert(readU16LE(op + 2));
            if (op[0] == 32) departed.insert(readU16LE(op + 2));
        }
    }
    for (auto id : departed) joined.erase(id);
    return joined.size() == 1 ? *joined.begin() : 0;
}

// Existing saves retain completed event IDs, but not map visibility overrides.
// In the shipped scripts the hide/reveal pairs are ordered by event ID.
// Rebuild only these two commands, never replay dialogue, rewards or warps.
void EventVm::restoreActorVisibility(const GameDatabase& db, std::unordered_set<uint64_t>& hidden) const {
    hidden.clear();
    const auto* info = db.table(TableId::EVTINFOBASE);
    const auto* cmds = db.table(TableId::EVENTDATABASE);
    if (!info || info->rowSize < 8 || !cmds || cmds->rowSize < 10) return;
    for (uint32_t i = 0; i < info->rowCount; ++i) {
        if (!completedEvents.count(static_cast<uint16_t>(i))) continue;
        const auto* row = info->data.data() + i * info->rowSize;
        const uint32_t start = readU16LE(row + 3);
        const uint32_t end = start + readU16LE(row + 5);
        if (end > cmds->rowCount) continue;
        for (uint32_t j = start; j < end; ++j) {
            const auto* op = cmds->data.data() + j * cmds->rowSize;
            if (op[0] != 38 && op[0] != 39) continue;
            const uint64_t key = (static_cast<uint64_t>(readU16LE(op + 4)) << 32)
                               | (static_cast<uint64_t>(op[1]) << 16) | readU16LE(op + 2);
            if (op[0] == 38) hidden.insert(key);
            else hidden.erase(key);
        }
    }
}

// Read only unambiguous walk triggers. Events with extra requirements,
// dialogue choices or combat conditions must not yield speculative markers.
EventVm::QuestArea EventVm::nextQuestArea(const GameDatabase& db, uint16_t questId) const {
    const auto* info=db.table(TableId::EVTINFOBASE);
    const auto* cond=db.table(TableId::EVTCONDBASE);
    if (!info || info->rowSize<8 || !cond || cond->rowSize<6) return {};
    for (uint32_t i=0;i<info->rowCount;++i) {
        const auto* event=info->data.data()+i*info->rowSize;
        const uint32_t first=readU16LE(event);
        if (first+event[2]>cond->rowCount || completedEvents.count(i)) continue;
        const auto* row=cond->data.data()+first*cond->rowSize;
        // Q0's two prologue waves are area-only, gated by the preceding battles.
        if (questId==0) {
            if (event[2]!=1 || !((i==3 && completedEvents.count(1)) ||
                                (i==5 && completedEvents.count(4)))) continue;
        } else {
            if (event[2]!=2 || row[0]!=2 || row[1]!=14 || readU16LE(row+2)!=questId) continue;
            row+=cond->rowSize;
        }
        if (row[0]==0 && row[3]>=row[5] && row[2]>=row[4])
            return {row[1],(row[3]+row[5])/2,(row[2]+row[4])/2};
    }
    return {};
}

// Older saves and map re-entry have objective counters but no live actors.
// Only recover verified single-wave events. Never replay other script effects.
void EventVm::restoreQuestBattle(const GameDatabase& db, int mapId, const SaveQuestRecord& quest,
                                 const EventCallbacks& cb) const {
    struct Wave { uint16_t map, quest, event; };
    static constexpr Wave waves[] = {
        {10,13,0}, {10,14,3}, {10,15,5}, {16,19,19}, {19,40,29}, {45,83,88},
        {48,84,92}, {91,109,175}, {67,110,181}, {68,153,234}, {107,156,240}
    };
    if (quest.complete || !cb.onSpawnActor) return;
    for (const auto& wave : waves) {
        if (mapId != wave.map || quest.questId != wave.quest || !completedEvents.count(wave.event)) continue;
        const auto* info = db.table(TableId::EVTINFOBASE);
        const auto* cmds = db.table(TableId::EVENTDATABASE);
        if (!info || info->rowSize < 8 || wave.event >= info->rowCount || !cmds || cmds->rowSize < 10) return;
        const auto* row = info->data.data() + wave.event * info->rowSize;
        const uint32_t start = readU16LE(row + 3);
        const uint32_t end = start + readU16LE(row + 5);
        if (end > cmds->rowCount) return;
        const auto meta = db.questMeta(wave.quest);
        if (meta.completeType != 4 || meta.objectives.size() > quest.objProgress.size()) return;
        auto defeated = quest.objProgress;
        for (uint32_t j = start; j < end; ++j) {
            const auto* op = cmds->data.data() + j * cmds->rowSize;
            if (!isSpawnCommand(op[0]) || op[1] != 1) continue;
            const auto id = readU16LE(op + 2);
            for (size_t k = 0; k < meta.objectives.size(); ++k) {
                if (meta.objectives[k].targetId != id) continue;
                if (defeated[k]) --defeated[k];
                else cb.onSpawnActor(1, id, op[5], op[4], true, true);
                break;
            }
        }
        return;
    }
}

bool EventVm::hasMatchingNpcEvent(const GameDatabase& db, int mapId, uint16_t npcId, const EventCallbacks& cb) const {
    const GameTable* tEvt = db.table(TableId::EVTINFOBASE);
    const GameTable* tCond = db.table(TableId::EVTCONDBASE);
    if (!tEvt || !tCond || tEvt->rowSize < 8 || tCond->rowSize < 6) return false;
    for (uint32_t evId = 0; evId < tEvt->rowCount; ++evId) {
        if (completedEvents.count(static_cast<uint16_t>(evId)) > 0) continue;
        const uint8_t* er = tEvt->data.data() + static_cast<size_t>(evId) * tEvt->rowSize;
        const uint16_t condId = readU16LE(er);
        const uint8_t condCnt = er[2];
        const uint16_t cmdCnt = readU16LE(er + 5);
        if (condCnt == 0 || cmdCnt == 0) continue;
        bool matched = true;
        bool matchedNpc = false;
        for (uint8_t k = 0; k < condCnt; ++k) {
            const uint32_t ci = static_cast<uint32_t>(condId) + k;
            if (ci >= tCond->rowCount) { matched = false; break; }
            const uint8_t* cr = tCond->data.data() + static_cast<size_t>(ci) * tCond->rowSize;
            const uint8_t type = cr[0];
            const uint8_t sub = cr[1];
            const uint32_t param32 = readU32LE(cr + 2);
            if (type == 0) {
                if (static_cast<int>(sub) != mapId) { matched = false; break; }
            } else if (type == 1) {
                const uint8_t evState = (completedEvents.count(static_cast<uint16_t>(param32)) > 0) ? 1 : 0;
                if (evState != sub) { matched = false; break; }
            } else if (type == 2) {
                const uint8_t qs = cb.getQuestState ? cb.getQuestState(static_cast<uint16_t>(param32)) : 0;
                if (((sub >> qs) & 1u) == 0u) { matched = false; break; }
            } else if (type == 3) {
                if (sub != 2 || param32 != static_cast<uint32_t>(npcId)) { matched = false; break; }
                matchedNpc = true;
            } else {
                matched = false;
                break;
            }
        }
        if (matched && matchedNpc) return true;
    }
    return false;
}

void EventVm::stepUntilPause(const GameDatabase& db, const EventCallbacks& cb, bool skipDialogs) {
    dialogText.clear();
    dialogHighlight.clear();
    pageSeconds = 0;
    pageRevealed = false;
    speaker.clear();
    activePortraitIdx = -1;
    const GameTable* tCmd = db.table(TableId::EVENTDATABASE);
    const GameTable* tCmdMeta = db.table(TableId::EVTCMDBASE);
    const GameTable* tChoice = db.table(TableId::CHOICEBASE);
    const GameTable* tTip = db.table(TableId::TIPBASE);
    if (!tCmd || tCmd->rowSize < 10) {
        markActiveEventCompleteIfOnce();
        active = false;
        return;
    }

    uint32_t limit = std::min(cmdEnd_, tCmd->rowCount);
    while (cmdCur_ < limit) {
        const uint8_t* r = tCmd->data.data() + static_cast<size_t>(cmdCur_) * tCmd->rowSize;
        ++cmdCur_;
        uint8_t op = r[0];
        uint8_t opHi = r[1];
        uint16_t a = readU16LE(r + 2);
        uint32_t param32 = readU32LE(r + 4);
        uint16_t seq = readU16LE(r + 8);
        int tx = static_cast<int>((param32 >> 8) & 0xffu);
        int ty = static_cast<int>(param32 & 0xffu);

        // 1:1 with EVTSYSTEM_Process @0x87e4e: respect EVTCMDBASE when skipping
        // Events 59, 284 and 293 are skippable but branch via mandatory
        // choices. In particular event 284's selection starts quests 208-211.
        if (skipDialogs && op != 52 && tCmdMeta && op < tCmdMeta->rowCount && tCmdMeta->rowSize >= 1) {
            uint8_t mode = tCmdMeta->data[static_cast<size_t>(op) * tCmdMeta->rowSize];
            if ((mode & 2u) != 0u && (mode & 1u) == 0u) {
                continue;
            }
        }

        if (isSpawnCommand(op)) {
            const bool forceNew = (op == 42 || op == 26);
            if (cb.onSpawnActor) cb.onSpawnActor(opHi, a, tx, ty, opHi == 1, forceNew);
        } else if (op == 1) {
            if (cb.onFaceActor) cb.onFaceActor(opHi, a, static_cast<int>(param32 & 0x03u));
        } else if (op == 2 && !skipDialogs) {
            isCenterNarration = false;
            activeSpeakerType = opHi;
            activeSpeakerId = a;
            activeDialogEmotion = static_cast<int>(param32 & 0x03u);
            const uint16_t swappedRef = (opHi == 0 && cb.getMainPlayerRefId) ? cb.getMainPlayerRefId() : 0u;
            if (swappedRef != 0u) {
                activeSpeakerType = 2;
                activeSpeakerId = swappedRef;
            }
            if (opHi == 0 && swappedRef == 0u) {
                activeSpeakerId = 0;
                speaker = cb.getHeroName ? cb.getHeroName() : "Lucio";
                activePortraitIdx = db.portraitIconForChar(0, 0);
            } else if (activeSpeakerType == 2 || activeSpeakerType == 1) {
                const bool npc = activeSpeakerType == 2;
                const uint16_t id = activeSpeakerId;
                const auto* names = db.table(npc ? TableId::NPCINFOBASE : TableId::MONDATABASE);
                if (names && names->rowSize >= 2 && id < names->rowCount)
                    speaker = eventText(db, cb, readU16LE(&names->data[size_t(id) * names->rowSize]));
                if (speaker.empty()) speaker = npc ? (id == 283 ? "Lasiel" : "Villager") : "Monster";
                activePortraitIdx = db.portraitIconForChar(activeSpeakerType, id);
            } else {
                speaker.clear();
                activePortraitIdx = -1;
            }
            // T47 #45 is the anonymous voice marker (e.g. T58 #712).
            if ((activeSpeakerType == 2 && activeSpeakerId == 45) ||
                (cb.isActorNameHidden && cb.isActorNameHidden(activeSpeakerType, activeSpeakerId))) {
                speaker = "???";
            }
            queueDialogPages(eventText(db, cb, seq), std::clamp((cb.dialogWidth - 68) / 6, 16, 42), 4);
            if (!pendingPages_.empty()) {
                showNextPage();
                active = true;
                return;
            }
        } else if (op == 3 || op == 27 || op == 48) {
            if (cb.onMoveActor && param32 > 0) {
                cb.onMoveActor(opHi, a, tx, ty);
                if (!skipDialogs && cb.hasActiveActorMove && cb.hasActiveActorMove()) {
                    waitingForMove = true;
                    active = true;
                    return;
                }
            }
        } else if (op == 6 && !skipDialogs && cb.onPanCamera && cb.onPanCamera(tx, ty, false, a)) {
            // EVTSYSTEM_Process 0x8836e dispatches MAP_MoveFocus for 6/8.
            waitingForMove = true;
            return;
        } else if (op == 8) {
            if (!skipDialogs && cb.onPanCamera && cb.onPanCamera(opHi, ty, true, a)) {
                waitingForMove = true;
                return;
            }
            if (cb.onFocusActor) cb.onFocusActor(opHi, a);
        } else if (op == 4 || op == 7) {
            if (cb.onFocusActor) cb.onFocusActor(opHi, a);
        } else if (op == 5 || op == 6 || op == 73) {
            if (cb.onSetCameraTile) cb.onSetCameraTile(tx, ty);
        } else if (op == 9) {
            if (cb.onSetQuestState) cb.onSetQuestState(a, opHi);
            else if (cb.onQuestOp) cb.onQuestOp(a, opHi >= 2);
        } else if (op == 10) {
            if (cb.onLoadMap) cb.onLoadMap(static_cast<int>(a));
            // Some scripts load, wait, then place the hero. Prime the new map
            // before that wait without consuming commands or crossing a scene cut.
            if (cb.onMoveHero && !skipDialogs) {
                bool wait = false;
                for (auto j = cmdCur_; j < limit; ++j) {
                    const auto* next = tCmd->data.data() + static_cast<size_t>(j) * tCmd->rowSize;
                    if (next[0] == 14) wait = true;
                    else if (next[0] == 0 || next[0] == 41) {
                        if (next[1] != 0) continue;
                        if (wait) cb.onMoveHero(next[5], next[4]);
                        break;
                    } else if (next[0] != 55 && next[0] != 54) break;
                }
            }
        } else if (op == 11 || op == 12 || op == 13) {
            if (cb.onFade) cb.onFade(op == 11 || op == 13);
        } else if (op == 46) {
            if (!skipDialogs && cb.onScreenFlash) cb.onScreenFlash(param32);
        } else if (op == 14) {
            if (!skipDialogs && param32 > 0 && cb.onWaitFrames) {
                cb.onWaitFrames(static_cast<int>(param32));
                waitingForTimer = true;
                active = true;
                return;
            }
        } else if (op == 15) {
            if (cb.onShowTip && tTip && param32 < tTip->rowCount && tTip->rowSize >= 2) {
                uint16_t tid = readU16LE(tTip->data.data() + static_cast<size_t>(param32) * tTip->rowSize);
                std::string tip = GameDatabase::cleanGameText(eventText(db, cb, tid));
                if (!tip.empty()) cb.onShowTip(tip);
            }
        } else if (op == 16) {
            if (cb.onShowTip) {
                std::string msg = GameDatabase::cleanGameText(eventText(db, cb, seq));
                if (!msg.empty()) cb.onShowTip(msg);
            }
        } else if (op == 17) {
            int cnt = (opHi > 0) ? static_cast<int>(opHi) : 1;
            if (cb.onGiveItem) cb.onGiveItem(a, cnt);
            else if (cb.onItemOp) cb.onItemOp(a, cnt);
        } else if (op == 18) {
            if (cb.onPartyInclude) cb.onPartyInclude(opHi, a);
            else if (cb.onPartyOp) cb.onPartyOp(a, true);
        } else if (op == 21) {
            if (cb.onAddEffect) cb.onAddEffect(opHi, a, static_cast<uint16_t>(param32));
        } else if (op == 23) {
            if (cb.onActorAction) cb.onActorAction(opHi, a, static_cast<uint8_t>(param32 & 0xffu));
        } else if (op == 24 || op == 37 || op == 40) {
            if (cb.onDespawnActor) cb.onDespawnActor(opHi, a);
        } else if (op == 25) {
            if (cb.onActorHate) cb.onActorHate(opHi, a, tx, ty);
        } else if (op == 30) {
            if (cb.onSpawnActor) cb.onSpawnActor(opHi, a, tx, ty, false, false);
            if (cb.onDespawnActor) cb.onDespawnActor(opHi, a);
        } else if (op == 31) {
            if (cb.onQuestEvent) cb.onQuestEvent(a, param32);
        } else if (op == 32) {
            if (cb.onPartyExclude) cb.onPartyExclude(opHi, a);
            else if (cb.onPartyOp) cb.onPartyOp(a, false);
        } else if (op == 33) {
            pendingRegType_ = opHi;
            pendingRegId_ = a;
            hasPendingReg_ = true;
        } else if (op == 34) {
            if (hasPendingReg_ && cb.onRegisterMapNpc) {
                const int8_t pose = (opHi > 0) ? static_cast<int8_t>(opHi) : int8_t{-1};
                cb.onRegisterMapNpc(pendingRegType_, pendingRegId_, static_cast<int>(a), tx, ty, pose);
            }
            hasPendingReg_ = false;
        } else if (op == 35) {
            if (cb.onUnregisterMapNpc) cb.onUnregisterMapNpc(opHi, a);
        } else if (op == 36) {
            if (cb.onCameraShake) cb.onCameraShake(static_cast<int>(param32));
        } else if (op == 38) {
            if (cb.onHideMapActor) cb.onHideMapActor(opHi, a, static_cast<int>(param32));
        } else if (op == 39) {
            if (cb.onShowMapActor) cb.onShowMapActor(opHi, a, static_cast<int>(param32));
        } else if (op == 44) {
            markActiveEventCompleteIfOnce();
            triggerEventById(a, db, cb);
            return;
        } else if ((op == 45 || op == 72) && !skipDialogs) {
            isCenterNarration = true;
            speaker.clear();
            activePortraitIdx = -1;
            activeSpeakerType = 255;
            activeSpeakerId = 0;
            activeDialogEmotion = 0;
            queueDialogPages(eventText(db, cb, seq), std::clamp((cb.dialogWidth - 48) / 6, 16, 60), 6);
            if (!pendingPages_.empty()) {
                showNextPage();
                active = true;
                return;
            }
        } else if (op == 49) {
            if (cb.onSwapMainPlayer) cb.onSwapMainPlayer(opHi, a);
        } else if (op == 50) {
            if (cb.onMapEffect) cb.onMapEffect(1);
        } else if (op == 51) {
            if (cb.onMapEffect) cb.onMapEffect(0);
        } else if (op == 52) {
            choices.clear();
            choiceSlotIndices_.clear();
            activeChoiceId = static_cast<int>(opHi);
            selectedChoiceIdx = 0;
            if (tChoice && opHi < tChoice->rowCount && tChoice->rowSize >= 10) {
                const uint8_t* cr = tChoice->data.data() + static_cast<size_t>(opHi) * tChoice->rowSize;
                for (int i = 0; i < 5; ++i) {
                    uint16_t tid = readU16LE(cr + static_cast<size_t>(i) * 2u);
                    if (tid == 0) continue;
                    std::string label = GameDatabase::cleanGameText(eventText(db, cb, tid));
                    if (!label.empty()) {
                        choices.push_back(std::move(label));
                        choiceSlotIndices_.push_back(i);
                    }
                }
            }
            if (!choices.empty()) {
                active = true;
                return;
            }
            activeChoiceId = -1;
        } else if (op == 54) {
            if (cb.onPrologueBlock) cb.onPrologueBlock(true);
        } else if (op == 55) {
            if (cb.onPrologueBlock) cb.onPrologueBlock(false);
        } else if (op == 56) {
            // 1:1 EVTSYSTEM_Process @0x889e6: CHAR_AddLife(target, -param32)
            if (cb.onActorHeal) cb.onActorHeal(opHi, a, -static_cast<int>(param32));
        } else if (op == 57) {
            if (cb.onActorEquip) cb.onActorEquip(opHi, a, static_cast<uint16_t>(param32), true);
        } else if (op == 58) {
            if (cb.onActorEquip) cb.onActorEquip(opHi, a, static_cast<uint16_t>(param32), false);
        } else if (op == 61 || op == 76) {
            if (cb.onPlayBgm) cb.onPlayBgm(static_cast<uint8_t>(a));
        } else if (op == 62 || op == 77) {
            if (cb.onStopBgm) cb.onStopBgm();
        } else if (op == 65) {
            if (opHi != 0) completedEvents.insert(a);
            else completedEvents.erase(a);
        } else if (op == 66) {
            if (cb.onPartyBuff) cb.onPartyBuff(a, opHi);
        } else if (op == 67) {
            if (cb.onActorSetLevel) cb.onActorSetLevel(opHi, a, static_cast<int>(param32));
        } else if (op == 68) {
            if (cb.onRemoveItemOrGold) cb.onRemoveItemOrGold(a, static_cast<int>(param32));
        } else if (op == 22) {
            // 1:1 EVTSYSTEM_Process @0x88714: CHAR_RemoveEffect
            if (cb.onRemoveEffect) cb.onRemoveEffect(opHi, a);
        } else if (op == 47) {
            // 1:1 EVTSYSTEM_Process @0x88962: ITEMSYSTEM_CreateItem + MAPITEMSYSTEM_Add
            if (cb.onSpawnMapItem) cb.onSpawnMapItem(a, tx, ty);
        } else if (op == 53) {
            // 1:1 EVTSYSTEM_Process @0x88948: set char->faction (+0x211)
            if (cb.onSetActorFaction) cb.onSetActorFaction(opHi, a, static_cast<uint8_t>(param32 & 0xffu));
        } else if (op == 63 || op == 64) {
            // 1:1 EVTSYSTEM_Process @0x88b40/@0x88b4a: NAMEHIDESYSTEM_Add / RemoveSlot
            if (cb.onSetActorNameHidden) cb.onSetActorNameHidden(opHi, a, op == 63);
        } else if (op == 70) {
            // 1:1 EVTSYSTEM_Process @0x88ba4: CHARSYSTEM_ProduceRandomBoss
            if (cb.onSpawnRandomBoss) cb.onSpawnRandomBoss(tx, ty);
        } else if (op == 75) {
            // 1:1 EVTSYSTEM_Process @0x88d52: clear-game flag + save prompt (popup UI UNVERIFIED)
            if (cb.onGameClear) cb.onGameClear();
        } else if (op == 19 || op == 20 || op == 28 || op == 29 || op == 59 || op == 60 || op == 71 || op == 74) {
            // 1:1 no-ops (19/20/28) or UNVERIFIED ending portrait overlay (71) / legacy mobile-only opcodes
        }
    }

    markActiveEventCompleteIfOnce();
    pendingPages_.clear();
    choices.clear();
    choiceSlotIndices_.clear();
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    isCenterNarration = false;
    activeSpeakerType = 255;
    activeSpeakerId = 0;
    activeDialogEmotion = 0;
    hasPendingReg_ = false;
    active = false;
}

void EventVm::dispatchPendingChoiceIfIdle(const GameDatabase& db, const EventCallbacks& cb) {
    if (!active && pendingChoiceId_ >= 0) {
        EventTriggerContext cctx{};
        cctx.triggerReason = 7;
        cctx.choiceId = pendingChoiceId_;
        cctx.choiceFocusIdx = pendingChoiceFocusIdx_;
        pendingChoiceId_ = -1;
        pendingChoiceFocusIdx_ = -1;
        checkAndTriggerEvents(db, cctx, cb);
    }
}

void EventVm::startCutscene(const std::string& who, const std::string& text, bool canSkip,
                            uint8_t spkType, uint16_t spkId, int portraitIdx) {
    active = true;
    isDbEvent_ = false;
    activeEventFlags_ = 0;
    skippable = canSkip;
    isCenterNarration = who.empty();
    waitingForTimer = false;
    waitingForMove = false;
    activePortraitIdx = portraitIdx;
    activeSpeakerType = spkType;
    activeSpeakerId = spkId;
    activeDialogEmotion = 0;
    speaker = who;
    dialogText = text;
    dialogHighlight.clear();
    pageSeconds = 0;
    pageRevealed = true;
    pendingPages_.clear();
    choices.clear();
    choiceSlotIndices_.clear();
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    cmdCur_ = cmdEnd_ = 0;
}

void EventVm::resumeAfterMove(const GameDatabase& db, const EventCallbacks& cb) {
    if (!active || !waitingForMove) return;
    waitingForMove = false;
    stepUntilPause(db, cb, false);
    dispatchPendingChoiceIfIdle(db, cb);
}

void EventVm::advanceDialog(const GameDatabase& db, const EventCallbacks& cb) {
    if (!active) return;
    if (waitingForMove || !choices.empty()) return;
    if (waitingForTimer) {
        waitingForTimer = false;
        stepUntilPause(db, cb, false);
        dispatchPendingChoiceIfIdle(db, cb);
        return;
    }
    if (!pendingPages_.empty()) {
        showNextPage();
        return;
    }
    if (cmdCur_ < cmdEnd_) {
        stepUntilPause(db, cb, false);
    } else {
        markActiveEventCompleteIfOnce();
        active = false;
        isCenterNarration = false;
        activeSpeakerType = 255;
        activeSpeakerId = 0;
        activeDialogEmotion = 0;
        choices.clear();
        choiceSlotIndices_.clear();
        activeChoiceId = -1;
    }
    dispatchPendingChoiceIfIdle(db, cb);
}

void EventVm::resumeAfterWait(const GameDatabase& db, const EventCallbacks& cb) {
    if (!active || !waitingForTimer) return;
    waitingForTimer = false;
    stepUntilPause(db, cb, false);
    dispatchPendingChoiceIfIdle(db, cb);
}

void EventVm::selectChoice(int choiceIdx, const GameDatabase& db, const EventCallbacks& cb) {
    if (!active || choices.empty()) return;
    const int cid = activeChoiceId;
    const int clampedIdx = std::clamp(choiceIdx, 0, static_cast<int>(choices.size()) - 1);
    const int origSlot = (clampedIdx < static_cast<int>(choiceSlotIndices_.size()))
                             ? choiceSlotIndices_[static_cast<size_t>(clampedIdx)]
                             : clampedIdx;
    choices.clear();
    choiceSlotIndices_.clear();
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    if (cid >= 0) {
        pendingChoiceId_ = cid;
        pendingChoiceFocusIdx_ = origSlot;
    }
    if (cmdCur_ < cmdEnd_) {
        stepUntilPause(db, cb, false);
    } else {
        markActiveEventCompleteIfOnce();
        active = false;
        isCenterNarration = false;
    }
    dispatchPendingChoiceIfIdle(db, cb);
}

void EventVm::skipIfAllowed(const GameDatabase& db, const EventCallbacks& cb) {
    if (!active || !skippable || (isDbEvent_ && !choices.empty())) return;
    pendingPages_.clear();
    choices.clear();
    choiceSlotIndices_.clear();
    activeChoiceId = -1;
    selectedChoiceIdx = 0;
    isCenterNarration = false;
    waitingForTimer = false;
    waitingForMove = false;
    activeSpeakerType = 255;
    activeSpeakerId = 0;
    activeDialogEmotion = 0;
    if (cmdCur_ < cmdEnd_) {
        stepUntilPause(db, cb, true);
    } else {
        markActiveEventCompleteIfOnce();
        active = false;
    }
    dispatchPendingChoiceIfIdle(db, cb);
}

} // namespace inotia3::native
