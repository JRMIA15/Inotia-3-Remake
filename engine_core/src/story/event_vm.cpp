#include "event_vm.hpp"

#include <algorithm>

namespace inotia3::native {

namespace {

inline uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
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

void EventVm::queueDialogPages(const std::string& raw) {
    pendingPages_.clear();
    size_t start = 0;
    while (start <= raw.size()) {
        size_t pos = raw.find("&P", start);
        std::string page = (pos == std::string::npos) ? raw.substr(start) : raw.substr(start, pos - start);
        replaceAll(page, "&N", "\n");
        page = GameDatabase::cleanGameText(page);
        if (!page.empty()) pendingPages_.push_back(std::move(page));
        if (pos == std::string::npos) break;
        start = pos + 2;
    }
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

        bool matched = true;
        bool matchedNpc = false;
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
                matchedNpc = true;
            } else if (type == 4) {
                if (ctx.triggerReason != 6 || ctx.objectType != sub ||
                    ctx.objectId != static_cast<uint16_t>(param32)) {
                    matched = false;
                    break;
                }
            } else if (type == 5) {
                if (!ctx.isNewGame) { matched = false; break; }
            } else if (type == 6) {
                if (ctx.triggerReason != 4 || ctx.objectType != sub ||
                    (sub != 0 && ctx.objectId != static_cast<uint16_t>(param32))) {
                    matched = false;
                    break;
                }
            } else if (type == 7) {
                if (ctx.triggerReason != 5) { matched = false; break; }
            } else if (type == 8) {
                if (ctx.triggerReason != 7 ||
                    ctx.choiceFocusIdx != static_cast<int>(sub) ||
                    ctx.choiceId != static_cast<int>(param32)) {
                    matched = false;
                    break;
                }
            } else {
                matched = false;
                break;
            }
        }
        // A talk request must match the selected NPC, even inside a repeatable area.
        if (matched && (ctx.triggerReason != 1 || matchedNpc)) {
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

void EventVm::stepUntilPause(const GameDatabase& db, const EventCallbacks& cb, bool skipDialogs) {
    dialogText.clear();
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
        if (skipDialogs && tCmdMeta && op < tCmdMeta->rowCount && tCmdMeta->rowSize >= 1) {
            uint8_t mode = tCmdMeta->data[static_cast<size_t>(op) * tCmdMeta->rowSize];
            if ((mode & 2u) != 0u && (mode & 1u) == 0u) {
                continue;
            }
        }

        if (op == 0 || op == 26 || op == 41 || op == 42 || op == 43 || op == 69) {
            const bool forceNew = (op == 42 || op == 26);
            if (cb.onSpawnActor) cb.onSpawnActor(opHi, a, tx, ty, opHi == 1, forceNew);
        } else if (op == 1) {
            if (cb.onFaceActor) cb.onFaceActor(opHi, a, static_cast<int>(param32 & 0x03u));
        } else if (op == 2 && !skipDialogs) {
            isCenterNarration = false;
            activeSpeakerType = opHi;
            activeSpeakerId = a;
            activeDialogEmotion = static_cast<int>(param32 & 0x03u);
            if (opHi == 0) {
                speaker = cb.getHeroName ? cb.getHeroName() : "Lucio";
                if (cb.isPrologueActive && cb.isPrologueActive()) {
                    activePortraitIdx = db.portraitIconForChar(2, 283, 0);
                } else {
                    activePortraitIdx = db.portraitIconForChar(0, 0, cb.getHeroClassId ? cb.getHeroClassId() : 1);
                }
            } else if (opHi == 2 && a == 283) {
                speaker = (activeEventId <= 6) ? "Lasiel" : (cb.getHeroName ? cb.getHeroName() : "Lucio");
                activePortraitIdx = db.portraitIconForChar(2, 283, 0);
            } else if (opHi == 2) {
                speaker = db.npcName(a);
                if (speaker.empty()) speaker = "Villager";
                activePortraitIdx = db.portraitIconForChar(opHi, a, -1);
            } else if (opHi == 1) {
                speaker = db.monsterName(a);
                if (speaker.empty()) speaker = "Monster";
                activePortraitIdx = db.portraitIconForChar(opHi, a, -1);
            } else {
                speaker.clear();
                activePortraitIdx = -1;
            }
            queueDialogPages(db.rawTextString(seq));
            if (!pendingPages_.empty()) {
                dialogText = pendingPages_.front();
                pendingPages_.erase(pendingPages_.begin());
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
        } else if (op == 4 || op == 7 || op == 8) {
            if (cb.onFocusActor) cb.onFocusActor(opHi, a);
        } else if (op == 5 || op == 6 || op == 73) {
            if (cb.onSetCameraTile && param32 > 0) cb.onSetCameraTile(tx, ty);
        } else if (op == 9) {
            if (cb.onSetQuestState) cb.onSetQuestState(a, opHi);
            else if (cb.onQuestOp) cb.onQuestOp(a, opHi >= 2);
        } else if (op == 10) {
            if (cb.onLoadMap) cb.onLoadMap(static_cast<int>(a));
        } else if (op == 11 || op == 12 || op == 13 || op == 46) {
            if (cb.onFade) cb.onFade(op == 11 || op == 13 || op == 46);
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
                std::string tip = db.textString(tid);
                if (!tip.empty()) cb.onShowTip(tip);
            }
        } else if (op == 16) {
            if (cb.onShowTip) {
                std::string msg = db.textString(seq);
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
        } else if (op == 23 || op == 28) {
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
                cb.onRegisterMapNpc(pendingRegType_, pendingRegId_, static_cast<int>(a), tx, ty);
            }
            hasPendingReg_ = false;
        } else if (op == 35) {
            if (cb.onUnregisterMapNpc) cb.onUnregisterMapNpc(opHi, a);
        } else if (op == 36) {
            if (cb.onCameraShake) cb.onCameraShake(static_cast<int>(param32));
        } else if (op == 38) {
            if (cb.onHideMapActor) cb.onHideMapActor(opHi, a, static_cast<int>(param32));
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
            queueDialogPages(db.rawTextString(seq));
            if (!pendingPages_.empty()) {
                dialogText = pendingPages_.front();
                pendingPages_.erase(pendingPages_.begin());
                active = true;
                return;
            }
        } else if (op == 49) {
            if (cb.onSwapMainPlayer) cb.onSwapMainPlayer(opHi, a);
        } else if (op == 50) {
            if (cb.onMapEffect) cb.onMapEffect(1);
        } else if (op == 51) {
            if (cb.onMapEffect) cb.onMapEffect(0);
        } else if (op == 52 && !skipDialogs) {
            choices.clear();
            choiceSlotIndices_.clear();
            activeChoiceId = static_cast<int>(opHi);
            selectedChoiceIdx = 0;
            if (tChoice && opHi < tChoice->rowCount && tChoice->rowSize >= 10) {
                const uint8_t* cr = tChoice->data.data() + static_cast<size_t>(opHi) * tChoice->rowSize;
                for (int i = 0; i < 5; ++i) {
                    uint16_t tid = readU16LE(cr + static_cast<size_t>(i) * 2u);
                    if (tid == 0) continue;
                    std::string label = db.textString(tid);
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
            if (cb.onActorHeal) cb.onActorHeal(opHi, a, static_cast<int>(param32));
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
        } else if (op == 19) {
            if (cb.onGoldOp) cb.onGoldOp(static_cast<int>(param32));
        } else if (op == 22) {
            if (cb.onPlaySfx) cb.onPlaySfx(a);
        } else if (op == 47) {
            if (cb.onFade) cb.onFade(false);
        } else if (op == 53) {
            flags.insert(a);
        } else if (op == 63 || op == 64) {
            if (cb.onPartyFullHeal) cb.onPartyFullHeal();
        } else if (op == 70 || op == 71) {
            if (cb.onWeatherOp) cb.onWeatherOp(op == 70 ? static_cast<int>(a) : 0);
        } else if (op == 20 || op == 29 || op == 39 || op == 59 || op == 60 || op == 74 || op == 75) {
            // Explicitly accounted safe no-op / legacy mobile-only opcodes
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
        dialogText = pendingPages_.front();
        pendingPages_.erase(pendingPages_.begin());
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
    if (!active || !skippable) return;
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
