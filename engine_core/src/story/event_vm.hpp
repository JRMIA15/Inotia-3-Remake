#pragma once

#include "game_database.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

namespace inotia3::native {

struct SaveQuestRecord;

struct EventTriggerContext {
    int mapId = -1;
    int heroTileX = 0;
    int heroTileY = 0;
    bool isNewGame = false;
    bool allEventMonstersDead = false;
    int interactedNpcId = -1;
    uint8_t triggerReason = 0; // 0=walk/area, 1=talk NPC, 4=char die/obj, 5=special, 6=monster/obj kill, 7=choice
    uint8_t objectType = 0;
    uint16_t objectId = 0;
    int choiceId = -1;
    int choiceFocusIdx = -1;
    bool checkingPortal = false;
};

struct EventCallbacks {
    std::function<void(int mapId)> onLoadMap;
    std::function<bool(int, int, bool, uint16_t)> onPanCamera;
    std::function<void(uint8_t bgmId)> onPlayBgm;
    std::function<void()> onStopBgm;
    std::function<void(uint16_t sfxId)> onPlaySfx;
    std::function<void(int weatherKind)> onWeatherOp;
    std::function<void(int goldDelta)> onGoldOp;
    std::function<void()> onPartyFullHeal;
    std::function<void(int tileX, int tileY)> onMoveHero;
    std::function<void(int tileX, int tileY)> onSetCameraTile;
    std::function<void(uint8_t actorType, uint16_t actorId)> onFocusActor;
    std::function<void(int subMode)> onCameraShake;
    std::function<void(uint8_t actorType, uint16_t actorId, int tileX, int tileY, bool hostile, bool forceNew)> onSpawnActor;
    std::function<void(uint8_t actorType, uint16_t actorId, int tileX, int tileY)> onMoveActor;
    std::function<void(uint8_t actorType, uint16_t actorId)> onDespawnActor;
    std::function<void(uint8_t actorType, uint16_t actorId, int mapId, int tileX, int tileY, int8_t actionPose)> onRegisterMapNpc;
    std::function<void(uint8_t actorType, uint16_t actorId)> onUnregisterMapNpc;
    std::function<void(uint8_t actorType, uint16_t actorId, int mapId)> onHideMapActor;
    std::function<void(uint8_t actorType, uint16_t actorId, int mapId)> onShowMapActor;
    std::function<void(uint8_t actorType, uint16_t actorId, int dir)> onFaceActor;
    std::function<void(uint8_t actorType, uint16_t actorId, uint8_t actionKind)> onActorAction;
    std::function<void(int effectType)> onMapEffect;
    std::function<void(bool fadeOut)> onFade;
    std::function<void(uint32_t rgb)> onScreenFlash;
    std::function<void(uint16_t itemId, int tileX, int tileY)> onSpawnMapItem;
    std::function<void(uint8_t actorType, uint16_t actorId, uint8_t faction)> onSetActorFaction;
    std::function<void(uint8_t actorType, uint16_t actorId, bool hide)> onSetActorNameHidden;
    std::function<bool(uint8_t actorType, uint16_t actorId)> isActorNameHidden;
    std::function<void(uint8_t actorType, uint16_t actorId)> onRemoveEffect;
    std::function<void(int tileX, int tileY)> onSpawnRandomBoss;
    std::function<void()> onGameClear;
    std::function<uint16_t()> getMainPlayerRefId;
    std::function<void(uint16_t monId)> onActivateMonster;
    std::function<void(uint16_t questId, bool complete)> onQuestOp;
    std::function<void(uint16_t questId, uint8_t newState)> onSetQuestState;
    std::function<void(uint16_t paramA, uint32_t param32)> onQuestEvent;
    std::function<void(uint16_t itemId, int delta)> onItemOp;
    std::function<void(uint16_t itemId, int count)> onGiveItem;
    std::function<void(uint16_t itemId, int amount)> onRemoveItemOrGold;
    std::function<void(uint16_t partyCharId, bool join)> onPartyOp;
    std::function<void(uint8_t actorType, uint16_t actorId)> onPartyInclude;
    std::function<void(uint8_t actorType, uint16_t actorId)> onPartyExclude;
    std::function<void(uint8_t actorType, uint16_t actorId)> onSwapMainPlayer;
    std::function<void(bool enable)> onPrologueBlock;
    std::function<void(uint8_t actorType, uint16_t actorId, int tileX, int tileY)> onActorHate;
    std::function<void(uint8_t actorType, uint16_t actorId, int deltaHp)> onActorHeal;
    std::function<void(uint8_t actorType, uint16_t actorId, uint16_t itemId, bool equip)> onActorEquip;
    std::function<void(uint16_t buffId, uint8_t level)> onPartyBuff;
    std::function<void(uint8_t actorType, uint16_t actorId, int level)> onActorSetLevel;
    std::function<void(const std::string& tipText)> onShowTip;
    std::function<void(uint8_t actorType, uint16_t actorId, uint16_t effectId)> onAddEffect;
    std::function<void(int frames)> onWaitFrames;
    std::function<bool()> hasActiveActorMove;
    std::function<bool()> isPrologueActive;
    std::function<bool(uint16_t questId)> isQuestActive;
    std::function<bool(uint16_t questId)> isQuestCompleted;
    std::function<uint8_t(uint16_t questId)> getQuestState;
    std::function<bool(uint16_t monId)> isMonsterDefeated;
    std::function<int(uint16_t itemId)> getItemCount;
    std::function<std::string()> getHeroName;
    std::function<int()> getHeroClassId;
    std::function<std::string(uint16_t)> storyText;
    int dialogWidth = 480;
};

class EventVm {
public:
    bool active = false;
    bool skippable = true;
    bool isCenterNarration = false;
    bool waitingForTimer = false;
    bool waitingForMove = false;
    int activePortraitIdx = -1;
    uint8_t activeSpeakerType = 255; // 0=Hero, 1=Monster, 2=NPC, 255=none
    uint16_t activeSpeakerId = 0;
    int activeDialogEmotion = 0;     // 0..3 from EVENTDATABASE op==2 param32
    uint16_t activeEventId = 0;
    int activeChoiceId = -1;
    int selectedChoiceIdx = 0;
    std::string speaker;
    std::string dialogText;
    std::string dialogHighlight; // One flag per ASCII glyph, including line breaks.
    float pageSeconds = 0.0f;
    bool pageRevealed = false;
    size_t visibleDialogBytes() const;
    bool canSkipDialog() const { return active && skippable && choices.empty(); }
    bool canAdvanceDialog() const {
        return active && choices.empty() && !waitingForMove && !waitingForTimer && !dialogText.empty();
    }
    std::vector<std::string> choices;
    std::unordered_set<uint16_t> flags;
    std::unordered_set<uint16_t> completedEvents;

    uint16_t soleJoinedActor(const GameDatabase& db) const;
    struct QuestArea { int map=-1, x=0, y=0; };
    QuestArea nextQuestArea(const GameDatabase& db, uint16_t questId) const;
    void restoreActorVisibility(const GameDatabase& db, std::unordered_set<uint64_t>& hidden) const;
    void restoreQuestBattle(const GameDatabase& db, int mapId, const SaveQuestRecord& quest,
                            const EventCallbacks& cb) const;
    void reset();
    bool checkAndTriggerEvents(const GameDatabase& db, const EventTriggerContext& ctx, const EventCallbacks& cb);
    bool hasMatchingNpcEvent(const GameDatabase& db, int mapId, uint16_t npcId, const EventCallbacks& cb) const;
    bool triggerEventById(uint16_t evId, const GameDatabase& db, const EventCallbacks& cb);
    void startCutscene(const std::string& who, const std::string& text, bool canSkip = true,
                       uint8_t spkType = 255, uint16_t spkId = 0, int portraitIdx = -1);
    void advanceDialog(const GameDatabase& db, const EventCallbacks& cb);
    void resumeAfterWait(const GameDatabase& db, const EventCallbacks& cb);
    void resumeAfterMove(const GameDatabase& db, const EventCallbacks& cb);
    void selectChoice(int choiceIdx, const GameDatabase& db, const EventCallbacks& cb);
    void skipIfAllowed(const GameDatabase& db, const EventCallbacks& cb);
    void setFlag(uint16_t flagId) { flags.insert(flagId); }
    bool hasFlag(uint16_t flagId) const { return flags.count(flagId) > 0; }
    bool isDbEvent() const { return isDbEvent_; }

private:
    uint32_t cmdCur_ = 0;
    uint32_t cmdEnd_ = 0;
    bool isDbEvent_ = false;
    uint8_t activeEventFlags_ = 0;
    uint16_t lastRepeatableEvId_ = 0xFFFF;
    int lastRepeatableMapId_ = -1;
    int lastRepeatableTileX_ = -999;
    int lastRepeatableTileY_ = -999;
    int pendingChoiceId_ = -1;
    int pendingChoiceFocusIdx_ = -1;
    std::vector<int> choiceSlotIndices_;
    bool hasPendingReg_ = false;
    uint8_t pendingRegType_ = 2;
    uint16_t pendingRegId_ = 0;
    struct DialogPage { std::string text, highlight; };
    std::vector<DialogPage> pendingPages_;
    void showNextPage();

    void startEvent(uint16_t evId, uint32_t startCmd0Based, uint32_t cmdCount, uint8_t evFlags,
                    const GameDatabase& db, const EventCallbacks& cb);
    void markActiveEventCompleteIfOnce();
    void stepUntilPause(const GameDatabase& db, const EventCallbacks& cb, bool skipDialogs);
    void dispatchPendingChoiceIfIdle(const GameDatabase& db, const EventCallbacks& cb);
    void queueDialogPages(const std::string& raw, int columns, int rows);
};

} // namespace inotia3::native
