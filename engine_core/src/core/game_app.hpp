#pragma once

#include "boss_ai.hpp"
#include "engine_types.hpp"
#include "entity.hpp"
#include "event_vm.hpp"
#include "font_loader.hpp"
#include "game_database.hpp"
#include "ground_loot.hpp"
#include "inventory.hpp"
#include "mercenary_manager.hpp"
#include "native_save.hpp"
#include "platform_ifaces.hpp"
#include "quest_manager.hpp"
#include "shop_mixture.hpp"
#include "sprite_pack.hpp"
#include "world_map.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace inotia3::native {

/// Standalone 60 FPS cleanroom C++17 Inotia 3 engine (zero libgame.so dependency).
class GameApp {
public:
    bool init(const std::string& resDir, const std::string& saveDir,
              ViewportConfig vp, IAudioSink* audio = nullptr);

    void enablePhoneUI() { phoneUi_ = true; map_.setExtendEdges(true); }
    void setPhoneFrameRate(int target,int measured) { targetFps_ = target; renderFps_ = measured; }
    void openPhoneSystem(bool returnToTitle);
    void cyclePhoneAttack() { phoneAttack_ = (phoneAttack_ + 1) % 3; }
    bool consumePhoneSystemBack() { bool b=phoneSystemBack_; phoneSystemBack_=false; return b; }
    int checkpointSlot() const { return checkpointSlot_; }
    int visibleSaveSlots() const { return phoneUi_ && !tomeLabels_[kAutoSaveSlot].present ? 3 : 4; }
    int phoneAttackStyle() const { return phoneAttack_; }
    void setViewport(ViewportConfig vp);
    void setPhonePixelScale(int factor);
    int phonePixelScale() const { return map_.pixelScale(); }
    void setWorldViewHeight(float h);
    const ViewportConfig& viewport() const { return vp_; }

    void startNewGame(int classId);
    void tick(float dt, const InputSnapshot& input, float elapsed = -1.0f);
    void setDialogTopInset(float y) { dialogTopInset_ = y; }
    void setNoticeBounds(float left, float right, float top) {
        noticeLeft_ = left;
        noticeRight_ = right;
        noticeTop_ = top;
    }
    void render(IRender2D& r) const;
    void onRenderContextLost(IRender2D* r = nullptr);

    // Phase 13D: Auto-Save slot separation (0..2 manual S1..S3, 3 dedicated AUTO)
    static constexpr int kManualSaveSlotCount = 3;
    static constexpr int kAutoSaveSlot = 3;

    bool saveSlot(int slot0to3);
    bool canManualSaveSlot(int slot) const { return slot >= 0 && slot < kManualSaveSlotCount; }
    void autoSave(bool force = false);
    bool legacyExportFailed() const { return legacyExportFailed_; }
    bool loadSlot(int slot0to3);
    bool deleteSlot(int slot0to3);
    bool slotExists(int slot0to3) const;
    const SaveSlotSummary& saveSlotSummary(int slot0to3) const;
    bool handleScreenTouch(float logicalX, float logicalY, int action);
    void setLanguage(int langId);
    int languageId() const { return languageId_; }
    int gameSpeed() const { return gameSpeed_; }
    void setGameSpeed(int spd) { gameSpeed_ = (spd < 1) ? 1 : ((spd > 3) ? 3 : spd); }

    HudSnapshot exportHudSnapshot(HudScope scope = HudScope::Full) const;

    const GameDatabase& database() const { return db_; }
    const SpritePack& sprites() const { return sprites_; }
    const WorldMap& worldMap() const { return map_; }
    const EventVm& eventVm() const { return events_; }
    const QuestManager& questManager() const { return quests_; }
    const Inventory& inventory() const { return inventory_; }
    const GroundLootSystem& groundLoot() const { return groundLoot_; }
    const ShopSession& shop() const { return shop_; }
    const MixtureSession& mixture() const { return mixture_; }
    const MercenaryManager& mercenaries() const { return mercenaries_; }
    bool openShop(uint16_t npcId, bool isStall = false);
    bool openStorage(uint16_t npcId);
    bool restAtInn();
    bool openMixture();
    bool openWorldMap();
    void setWorldMapFocus(int nodeId);
    bool triggerWorldMapWarp();
    void setShopTab(int tab);
    bool triggerShopPrimaryAction(bool enchantAction = false);
    void selectMixtureRecipe(int idx);
    bool triggerMixtureCraft();
    void closeActiveOverlayMode();
    int worldMapFocusNode() const { return worldMapFocusNode_; }
    bool isMapVisited(int mapId) const;
    bool storyAllowsTravel(int destMapId) const;
    bool canWorldMapWarp(int destMapId) const;
    bool recruitMercenaryFromBag(int bagIdx);
    bool swapReserveMercenary(int reserveIdx, int partySlot1or2);
    bool reviveNearestTombstone();
    const std::array<Entity, 3>& partyEntities() const { return party_; }
    const std::array<bool, 3>& partyPresentFlags() const { return partyPresent_; }
    bool hasSummon() const { return summonActive_ && summon_.alive; }
    const Entity& summonEntity() const { return summon_; }
    int activePartyIndex() const { return activePartyIdx_; }
    int shortcutPageIndex() const { return shortcutPage_; }
    int pauseTab() const { return pauseTab_; }
    void setPauseTab(int t) {
        int clamped = (t < 0) ? 0 : ((t > 5) ? 5 : t);
        if (clamped != pauseTab_) {
            upgrade_={};
            pauseTab_ = clamped;
            systemPage_ = SystemPage::Root;
            pauseSkillAction_ = -1;
            pauseSkillPane_ = 0;
            pauseCursor_ = pauseTab_ == 3 ? menuCharIdx_ : 0;
            pauseDetailOpen_ = false;
            pauseQuestScroll_ = 0;
            pauseBagPage_ = 0;
            pauseMercPickerOpen_ = false;
        }
    }
    static std::string formatItemDisplayName(const ItemStack& st, const GameDatabase& db);
    int pauseBagPage() const {
        return pauseTab_ == 1 && pauseDetailOpen_ ? pauseCursor_ / Inventory::kBagPageSize : pauseBagPage_;
    }
    void selectPauseBag(int page) {
        if (pauseTab_ != 1 || page < 0 || page >= Inventory::kBagPages || pauseConfirmation()) return;
        pauseBagPage_ = page;
        pauseDetailOpen_ = true;
        pauseCursor_ = page * Inventory::kBagPageSize;
        playSfxById(0);
    }
    void selectEquipSlot(int slot) {
        if (pauseTab_ != 1 || slot < 0 || slot >= 8) return;
        pauseDetailOpen_ = false;
        pauseCursor_ = slot;
    }
    void selectPauseStat(int row, bool spend);
    void selectPauseSkill(int pane, int index);
    int pauseSkillPane() const { return pauseSkillPane_; }
    int pauseSkillAction() const { return pauseSkillAction_; }
    bool openSkillBindMode();
    int bindingSkillIndex() const;
    int pauseCursor() const { return pauseCursor_; }
    int reserveTargetSlot() const { return 1 + (pauseSubCursor_ & 1); }
    void toggleReserveTarget() {
        if (mode_ == AppMode::PauseMenu && pauseTab_ == 3 && mercenaries_.occupiedCount())
            pauseSubCursor_ ^= 1;
    }
    int reserveFocusRow() const {
        return mode_ == AppMode::PauseMenu && pauseTab_ == 3 && pauseMercPickerOpen_ &&
               mercenaries_.occupiedCount() ? pauseMercCursor_ : -1;
    }
    void focusReserveRow(int row);
    bool completedJournal() const { return pauseQuestShowCompleted_; }
    const std::vector<uint16_t>& completedJournalIds() const;
    void selectJournalEntry(bool completed,int index);
    void cyclePartyAi(int index);
    int pauseAiMode() const {
        return mode_==AppMode::PauseMenu && pauseTab_==3 && pauseCursor_>=0 && pauseCursor_<3 &&
               partyPresent_[pauseCursor_] ? int(party_[pauseCursor_].aiMode) : -1;
    }
    void openPartyReserve() {
        if(mode_!=AppMode::PauseMenu || pauseTab_!=3 || pauseMercPickerOpen_) return;
        pauseCursor_=3;
        pauseMercCursor_=0;
        pauseMercPickerOpen_=true;
    }
    bool pauseDetailOpen() const { return pauseDetailOpen_; }
    int selectedSaveSlot() const { return pauseSaveSlot_; }
    void selectSaveSlot(int slot) { if (slot >= 0 && slot < 4 && !pauseConfirmation()) pauseSaveSlot_ = slot; }
    unsigned saveRevision() const { return saveRevision_; }
    bool pauseConfirmation() const {
        return mode_ == AppMode::PauseMenu && (dropCount_ > 0 || (pauseTab_ == 5 && pauseDetailOpen_));
    }
    void executeSystemMenuAction(int idx);
    void syncSystemDisplay(int preset,bool smooth,bool fps,bool /*swapped*/) {
        systemDisplay_={preset,smooth,fps};
    }
    void resetOutOfCombatTimer();
    void playSfxById(int16_t sfxId) const;
    int bgmVolume() const { return bgmVolume_; }
    int sfxVolume() const { return sfxVolume_; }
    bool isAudioMuted() const { return !bgmVolume_ && !sfxVolume_; }
    void setSoundLevels(int bgm, int sfx);
    void commitSoundLevels();
    int hudOpacity() const { return hudOpacity_; }
    void setHudOpacity(int percent);
    bool consumeSoundRequest() { bool r = soundRequested_; soundRequested_ = false; return r; }
    int titleCursor() const { return titleCursor_; }
    int titleFocus() const { return titleSavePickerOpen_ ? titleSaveSlot_ + 2 : titleCursor_; }
    bool anySaveExists() const;
    bool autoBattleEnabled() const { return autoBattleEnabled_; }
    void setAutoBattleEnabled(bool en) { autoBattleEnabled_ = en; }
    FocusOverlayRect getTopCursorOverlay() const;
    bool consumeHelpRequest() { bool r = pauseHelpRequested_; pauseHelpRequested_ = false; return r; }
    bool consumeDisplayCycleRequest() { bool r = pauseDisplayCycleRequested_; pauseDisplayCycleRequested_ = false; return r; }
    bool isPartyWiped() const;
    void handleWipeOutAction(bool useReviveItem);
    int wipeOutCursor() const { return wipeOutCursor_; }
    static constexpr uint16_t kResurrectionScrollItemId = 880u;
    int menuCharIdx() const { return menuCharIdx_; }
    void setMenuCharIdx(int idx) {
        if (idx < 0 || idx >= 3 || !partyPresent_[idx]) return;
        if (idx!=menuCharIdx_) { stagedStats_={}; upgrade_={}; }
        menuCharIdx_ = idx;
        pauseSkillAction_ = -1;
        if (pauseTab_ == 3 && !pauseMercPickerOpen_) pauseCursor_ = idx;
    }
    void advanceCutsceneDialog();
    void skipCutscene();
    void cancelNpcChatIfAllowed();
    const std::vector<PersistentNpcRecord>& persistentNpcs() const { return persistentNpcs_; }
    const std::vector<Entity>& monsters() const { return monsters_; }
    const std::vector<Entity>& npcs() const { return npcs_; }
    AppMode mode() const { return mode_; }
    void setMode(AppMode m);
    bool switchPartyMember(int idx0to2);
    void toggleShortcutPage() { shortcutPage_ = (shortcutPage_ == 0) ? 6 : 0; }
    bool triggerAttack(bool buttonPress=false);
    bool interactNearestNpc();
    bool castShortcutSlot(int slot0to5,bool automatic=false);
    bool useOrEquipBagIndex(int bagIdx);
    bool useOrEquipBagIndexForChar(int bagIdx, int targetPartyIdx);
    std::string skillUpgradeBlock(int charIdx, uint16_t actId, int cachedMaxLevel = 0) const;
    bool learnOrUpgradeSkill(int charIdx, uint16_t actId);
    bool assignSkillToShortcut(uint16_t actId, int slot0to5);
    void selectDialogChoice(int choiceIdx);
    int selectedClassId() const { return selectedClassId_; }
    void selectClass(int id);

    friend struct CheckpointTest;
    // Testing/debug helpers
    void killAllMonstersForTest();
    bool debugTriggerNpcTalk(uint16_t npcId);

private:
    struct ActiveEffect {
        bool active = false;
        Vec2 pos{};
        uint16_t animChunkIdx = 0;
        uint8_t packId = 1;
        uint8_t layer = 1;
        int ownerSlot = -1;
        uint32_t ownerMonsterId = 0;
        float visualScale = 1.0f;
        uint32_t frameCount = 6;
        bool flipH = false;
        float age = 0.0f;
        float duration = 0.45f;
    };
    struct PooledFloatNumber {
        bool active = false;
        FloatingNumber fn{};
    };
    static constexpr size_t kMaxActiveEffects = 48;
    static constexpr size_t kMaxFloatNums = 48;
    struct CachedSprite {
        TextureHandle tex = 0;
        int w = 0;
        int h = 0;
        int ax = 0;
        int ay = 0;
        int visibleTop = 0;
        bool additive = false;
        uint64_t lastUsedFrame = 0;
    };

    std::string resDir_;
    std::string saveDir_;
    ViewportConfig vp_{512, 384, true};
    IAudioSink* audio_ = nullptr;

    GameDatabase db_;
    SpritePack sprites_;
    FontLoader fonts_;
    WorldMap map_;
    mutable WorldMap classSelectMap_;
    Inventory inventory_;
    GroundLootSystem groundLoot_;
    // T68 pickups must not compete with ordinary loot for the 16 transient slots.
    struct QuestPickup {
        uint16_t quest, item, needed;
        Vec2 pos;
        bool taken;
    };
    std::vector<QuestPickup> questPickups_;
    struct GuideMap {
        bool loaded=false;
        std::vector<uint16_t> exits, monsters;
    };
    std::vector<GuideMap> guideMaps_;
    struct QuestGuide {
        int quest=-1, map=-1, exit=-1, npc=-1;
        Vec2 target{}, waypoint{};
        float refresh=0;
    } guide_;
    int trackedQuest_=-1;
    bool canWalkToMap(int from, int to) const;
    bool portalBlocked(const MapPortal& portal) const;
    void refreshQuestGuide();
    void drawQuestGuide(IRender2D& r, const WorldView& view) const;
    std::vector<uint16_t> pendingQuestItems_;
    float retryGrantSec_ = 0.0f;
    ShopSession shop_;
    MixtureSession mixture_;
    MercenaryManager mercenaries_;
    int pauseMercCursor_ = 0;
    bool pauseMercPickerOpen_ = false;
    std::array<uint8_t, 7> recipeBookBits_{};
    std::array<uint8_t, 256> worldMapVisited_{};
    int worldMapFocusNode_ = 0;
    bool prevMapToggle_ = false;
    QuestManager quests_;
    EventVm events_;

    AppMode mode_ = AppMode::Title;
    int languageId_ = 0;
    int gameSpeed_ = 1;
    void activatePartyBar(int next);
    int activePartyIdx_ = 0;
    int menuCharIdx_ = 0;
    enum class SystemPage { Root, Slots, Settings };
    struct SystemDisplay {
        int preset=-1;
        bool smooth=false, fps=false;
    } systemDisplay_;
    SystemPage systemPage_ = SystemPage::Root;
    int systemRowCount() const { return systemPage_ == SystemPage::Slots ? 2 :
        (phoneTouch() && systemPage_ == SystemPage::Settings ? 5 : 4); }
    void activateSystemRow();
    void leaveSystemPage();
    // Phone navigation is transient. Party inventories and shortcut bars remain authoritative.
    bool phoneUi_ = false;
    int targetFps_ = 120, renderFps_ = 0;
    bool phoneSystemBack_ = false;
    bool phoneHome_ = false;
    bool phoneItem_ = false;
    struct BookDrag {
        int raw=-1;
        Vec2 pointer{};
    } bookDrag_;
    bool moveBook(float x,float y,int action);
    struct ItemUsePreview {
        int raw=-1, member=-1;
        uint16_t id=0, result=0;
        size_t choice=0;
        std::vector<int> targets;
        std::vector<std::string> labels;
        std::string description, warning;
        std::array<int,5> stats{};
        uint32_t seed=0;
    } use_;
    bool previewItemUse(int raw, int member);
    void applyItemUse();
    int phoneSection_ = 0;
    int phoneAttack_ = 0;
    int phoneBindPage_ = 0;
    struct UpgradePreview {
        int member=-1,rank=0;
        uint16_t act=0;
        std::array<GameDatabase::SkillChange,3> rows{};
    } upgrade_;
    void requestSkillUpgrade(int ci,uint16_t actId);
    void finishSkillUpgrade(bool confirm);
    void drawSkillUpgrade(IRender2D& r) const;
    int phoneTextPage_ = 0;
    static constexpr float phonePauseScale = 0.75f;
    bool phoneTouch() const { return phoneUi_ && !vp_.showControllerHints; }
    void openPhonePage(int tab);
    bool touchPhonePause(float x, float y);
    bool renderPhonePause(IRender2D& r) const;
    int preferredEquipSlot(int ci, uint16_t itemId) const;
    void drawPhoneItem(IRender2D& r, int ci, Rect box) const;
    int pauseTab_ = 0;
    int pauseSkillAction_ = -1; // -1 grid, 0..5 shortcut, 6 upgrade
    int pauseSkillPane_ = 0; // 0 = Active, 1 = Passive
    bool prevPauseActionX_ = false;
    int pauseCursor_ = 0;
    int pauseSubCursor_ = 0;
    int pauseQuestScroll_ = 0;
    mutable int pauseQuestMaxScroll_ = 0; // Last rendered detail, shared by touch and D-pad.
    mutable int tomeColumns_=0;
    mutable std::string tomeDescription_;
    mutable std::vector<std::string> tomeLines_;
    int pauseBagPage_ = 0;
    int pauseSaveSlot_ = 0;
    bool legacyExportFailed_ = false;
    unsigned saveRevision_ = 0;
    int dropCount_ = 0;
    void adjustDropCount(int delta);
    void confirmDrop();
    bool pauseQuestShowCompleted_ = false;
    bool pauseDetailOpen_ = false;
    bool pauseHelpRequested_ = false;
    bool pauseDisplayCycleRequested_ = false;
    int bgmVolume_ = 100, sfxVolume_ = 100;
    bool soundRequested_ = false, soundDirty_ = false;
    bool climate_=true;
    int hudOpacity_=80;
    double daySeconds_=0;
    void savePhoneOptions() const;
    bool visibleMonster(const Entity& m) const;
    void drawClimate(IRender2D& r,const WorldView& view) const;
    bool autoBattleEnabled_ = false;
    int titleCursor_ = 0;
    bool titleSavePickerOpen_ = false;
    int titleSaveSlot_ = 0;
    int wipeOutCursor_ = 0;
    void unequipFromPause(int member, int slot);
    float unequipErrorTime_ = 0;
    float pauseNavCooldown_ = 0.0f;
    int selectedClassId_ = 0;
    std::array<ClassStarterInfo, 6> classPreviews_{};
    std::array<float, 6> classAdvance_{};
    float classDescElapsed_ = 0.0f;
    struct ClassLabels {
        std::vector<std::string> lore;
        std::array<std::string,2> name, starter;
        std::array<std::string,5> stats;
    };
    std::array<ClassLabels,6> classLabels_{};
    void prepareClassLabels();
    int shortcutPage_ = 0;
    bool prevAttack_ = false;
    bool prevBack_ = false;
    bool prevMenu_ = false;
    bool prevPageToggle_ = false;
    bool prevTab_ = false;
    bool prevAutoBattleToggle_ = false;
    bool prevCycleParty_ = false;
    float portalCooldownSec_ = 0.0f;
    float cutsceneWaitTimer_ = 0.0f;
    static constexpr float kDialogTransitionSec = 0.18f;
    float dialogGuard_ = kDialogTransitionSec;
    float dialogPan_ = 0.0f;
    Vec2 dialogFrom_{};
    Vec2 dialogAnchor_{};
    uint8_t dialogActorType_ = 255;
    uint16_t dialogActorId_ = 0;
    uint8_t walkingActorType_ = 255;
    uint16_t walkingActorId_ = 0;
    void restoreViewCenter(const WorldView& before);
    bool isOffscreenCall() const;
    void updateDialogCamera(float dt);
    float regenTimerSec_ = 0.0f;
    float outOfCombatTimer_ = 0.0f;
    float outOfCombatRegenAccum_ = 0.0f;
    float animTime_ = 0.0f;
    float fadeAlpha_ = 0.0f;
    float fadeTarget_ = 0.0f;
    bool eventCombatActive_ = false;
    bool prologueBlockActive_ = false;
    bool hasSavedMainHero_ = false;
    bool hasSavedEventBlockParty_ = false;
    std::array<Entity, 2> savedBlockParty_{};
    std::array<bool, 2> savedBlockPresent_{};
    std::array<std::array<uint16_t, Inventory::kEquipSlots>, 2> savedBlockEquip_{};
    std::array<std::array<ItemStack, Inventory::kEquipSlots>, 2> savedBlockEquipItems_{};
    float flashAlpha_ = 0.0f;
    Color flashColor_{255, 255, 255, 255};
    std::unordered_set<uint32_t> hiddenActorNames_;
    bool gameCleared_ = false;
    mutable uint64_t completedQuestHash_ = 0;
    int mapEffectMode_ = 0;
    uint32_t nextEntityId_ = 2000;
    Entity savedMainHero_{};
    int savedHeroPage_ = 0;
    std::array<uint16_t, Inventory::kEquipSlots> savedHeroEquip_{};
    std::array<ItemStack, Inventory::kEquipSlots> savedHeroEquipItems_{};
    std::array<ShortcutEntry, 12> savedHeroShortcuts_{};
    std::string eventTipToast_;
    float eventTipTimer_ = 0.0f;
    float noticeElapsed_ = 0.0f;
    float noticeLeft_ = 0.0f;
    float noticeRight_ = 0.0f;
    float noticeTop_ = 0.0f;
    std::string lastNotice_;
    void drawNotifications(IRender2D& r) const;
    bool cameraOverrideActive_ = false;
    Vec2 cameraOverridePos_{};
    Vec2 panOrigin_{};
    float panRemaining_ = 0.0f;
    float panDuration_ = 0.0f;
    bool placingParty_ = false;
    uint32_t rngSeed_ = 0x13579bdfu;

    std::array<Entity, 3> party_{};
    std::array<bool, 3> partyPresent_{};
    Entity summon_{};
    bool summonActive_ = false;
    std::vector<Entity> npcs_;
    std::vector<Entity> monsters_;
    std::vector<PersistentNpcRecord> persistentNpcs_;
    std::unordered_set<uint64_t> hiddenMapActors_;
    std::unordered_set<uint16_t> defeatedEventMonsters_;
    // Phase 13D auto-save state
    float autoSaveCooldownSec_ = 0.0f;
    bool pendingAutoSave_ = false;
    // The SYS cursor only browses slots. A checkpoint follows the loaded game.
    int checkpointSlot_ = -1;
    void bindCheckpoint(int slot);
    void queueCheckpoint();
    void processCheckpoint();
    Vec2 navigate(Entity& actor, Vec2 goal, float distance);
    bool clearOfSolidNpcs(Vec2 a, Vec2 b, const Entity* actor) const;
    bool clearAttackLine(const Entity& actor, Vec2 goal, bool ranged) const;
    bool isBlockedBySolidNpc(Vec2 from, Vec2 to, const Entity* ignoreSelf = nullptr) const;
    Entity* findActivePartyByRefId(uint16_t npcRefId);
    void dedupePartyNpcs();
    void grantMonsterExpToParty(const Entity& mon);
    std::string formatQuestCollectProgress(uint16_t itemId) const;
    bool writeSlotInternal(int slot0to3);
    static constexpr size_t kMaxProjectiles = 32;
    struct ActiveProjectile {
        bool active = false;
        Vec2 pos{};
        Vec2 vel{};
        float speed = 240.0f;
        uint8_t transmitMode = 1;
        uint8_t transmitFlags = 0;
        uint16_t transmitVisualId = 0;
        uint32_t targetMonsterId = 0;
        int attackerPartyIdx = 0;
        uint16_t actId = 0;
        int skillLv = 1;
        bool isSkill = false;
        int16_t effectId = -1;
        int16_t impactEffectId = -1;
        bool aoeOnImpact = false;
        float aoeRadiusPx = 64.0f;
        bool triggersShake = false;
        bool flipH = false;
        float groundOffsetY = -10.0f;
        float age = 0.0f;
        float maxAge = 1.2f;
    };
    struct PendingStrike {
        bool active = false;
        int attackerPartyIdx = 0;
        uint32_t targetMonsterId = 0;
        uint16_t actId = 0;
        int skillLv = 1;
        bool isSkill = false;
        bool isDoubleAtk = false;
        float timer = 0.0f;
    };
    std::array<ActiveEffect, kMaxActiveEffects> effectPool_{};
    std::array<PooledFloatNumber, kMaxFloatNums> floatPool_{};
    std::array<ActiveProjectile, kMaxProjectiles> projectilePool_{};
    PendingStrike pendingStrike_{};
    uint32_t manualPassiveId_ = 0;
    std::array<int,5> stagedStats_{};
    int stagedPoints() const {
        int n=0;
        for (int x:stagedStats_) n+=x;
        return n;
    }
    void applyStats();
    uint32_t lockedTargetMonsterId_ = 0;

    struct YDrawable {
        int sortKey = 0;
        TextureHandle tex = 0;
        Rect src{};
        Rect dst{};
        bool flipH = false;
        bool hasShadow = false;
        float shadowCx = 0.0f;
        float shadowCy = 0.0f;
        float hpFrac = -1.0f;
        Color tint = {255, 255, 255, 255};
        bool additive = false;
        int visibleTop = 0;
        int mobLevel = 0;
        uint16_t lootItemId = 0;
        bool isFriendly = false;
        float dissolve = -1.0f;
    };
    mutable std::array<SaveSlotSummary, 4> saveSlotSummaries_{};
    struct TomeLabel {
        bool present = false;
        std::string first, second, level;
    };
    std::array<TomeLabel, 4> tomeLabels_{};
    mutable bool pendingSpriteClear_ = false;
    mutable uint64_t frameCounter_ = 0;
    mutable std::vector<DrawableProp> renderProps_;
    mutable std::vector<YDrawable> drawList_;
    mutable uint64_t cachedNpcBadgeStateHash_ = 0;
    mutable std::unordered_map<uint16_t, uint8_t> cachedNpcQuestBadge_;
    mutable std::unordered_map<uint16_t, MonsterDataInfo> monsterInfoCache_;
    mutable std::unordered_map<uint16_t, NpcDataInfo> npcInfoCache_;
    mutable std::unordered_map<uint16_t, NpcAbilityData> npcAbilityCache_;
    mutable std::vector<Rect> monsterLabelScratch_;
    const NpcDataInfo& cachedNpcInfo(uint16_t npcId) const;
    const NpcAbilityData& cachedNpcAbility(uint16_t npcId) const;
    mutable std::vector<uint16_t> completedQuestScratch_;
    struct JournalLayout {
        int id=-1, language=-1, columns=0;
        bool completed=false;
        size_t notesStart=0;
        std::string title, reward;
        bool main=false;
        std::vector<std::string> lines;
    };
    mutable JournalLayout journalLayout_;
    mutable std::unordered_map<uint64_t, CachedSprite> spriteTexCache_;
    mutable std::unordered_map<const RgbaImage*, TextureHandle> sheetTexCache_;
    mutable std::array<CachedSprite, 30> imgFontDigitCache_{};

    void recomputePartyStats();
    void populateMapEntities(int mapId);
    void spaceArrivingParty();
    bool hasNpcInteraction(uint16_t npcId) const;
    int revivalQuote_ = -1;
    int partyRevivalCost() const;
    void resolveRevival(bool accept);
    bool useNpcService(Entity& npc);
    void drinkSpring(Entity& npc);
    void openTreasureChest(Entity& npc);
    void snapCutsceneActorsToTargets();
    void resolvePartyAnimParams(int partyIdx, uint8_t reqActKind, AnimTypeInfo& outAi, uint8_t& outEffectiveActKind) const;
    void dealDamageToMonster(Entity& attacker, Entity& m, const ActSkillData* skill = nullptr, int skillLv = 1);
    void grantExpToParty(uint32_t expGain);
    void handleMonsterKilled(Entity& killer, Entity& m);
    int entityHateSlot(const Entity& e) const;
    void addHateToMonster(Entity& m, const Entity& source, int32_t rawAmount);
    void addHealHateToCombatMonsters(const Entity& healer, int healedAmount);
    void decayMonsterHate();
    Entity* selectMonsterTarget(const Entity& m, float& outDistSq);
    bool summonGolem(Entity& caster, int casterPartyIdx, int skillLv);
    void dismissSummon();
    void explodeGolem(Entity& caster, int skillLv);
    void updateSummon(float dt);
    void applyBuffToEntity(Entity& target, uint16_t buffId, uint8_t skillLv, bool fromSpring = false);
    bool applyCharStateToEntity(Entity& caster, Entity& target, uint8_t stateId, float durationSec,
                                int chancePermille, bool hostile);
    void executeActUnitsOnTarget(Entity& caster, Entity& target, uint16_t actId, int skillLv,
                                 bool casterIsParty, bool targetIsMonster);
    void tickEntityStatesAndDots(Entity& e, float dt, bool isMonster);
    bool applyDamageToPartyMember(Entity& attacker, Entity& target, int dmg, CombatOutcome outcome);
    void applyCombatSideEffects(Entity& attacker, Entity& defender, const CombatResolveResult& res, bool defenderIsMonster);
    void executeBossSkill(Entity& boss, Entity& target, uint16_t actId, float dmgMult, bool isAoe, float aoeRadiusPx, bool stun);
    void drawBossInternalDarkness(IRender2D& r, const Entity& boss, const WorldView& wv) const;
    void onCutsceneEnded(float portalGraceSec = 0.8f);
    void enterEventPartyBlock();
    void exitEventPartyBlock();
    void swapMainPlayer(uint8_t actorType, uint16_t actorId);
    void enterLasielPrologue();
    void exitLasielPrologue();
    bool checkMonsterLowHpTrigger(Entity& m, int prevHp);
    void applyQuestTurnInRewards(uint16_t questId, const QuestMetaInfo& meta, const QuestRewardInfo& rw);
    std::vector<size_t> visibleActiveQuestIndices() const;
    void spawnPersistentMonster(uint16_t monsterId, int tileX, int tileY, uint32_t entityId, int8_t actionPose);
    void restoreMapAudio();
    void advanceActionEffects(int slot, float dt, bool scripted);
    void applyWhirlPulse(Entity& pe);
    void spawnEffect(Vec2 pos, const EffectInfoData& ei, bool flipH,
                     int ownerSlot = -1, uint32_t ownerMonsterId = 0, float visualScale = 1.0f);
    void spawnEffectById(Vec2 pos, int16_t effectId, bool flipH = false,
                         int ownerSlot = -1, uint32_t ownerMonsterId = 0, float visualScale = 1.0f);
    void spawnFloatNum(Vec2 pos, int value, bool crit, bool heal, float ttl, bool evade = false,
                       CombatOutcome outcome = CombatOutcome::Normal, bool isPartyHit = false);
    Color computeEntityColorFilter(const Entity& e) const;
    void drawEntityOngoingAuras(IRender2D& r, const Entity& e, const WorldView& wv, bool groundPass) const;
    CachedSprite getCombatDigitSprite(IRender2D& r, int digit0to9, int style0to2) const;
    void playCombatHitSound(const Entity& attacker, int attackerPartyIdx, uint16_t actId, CombatOutcome outcome) const;
    void spawnProjectile(Vec2 start, uint32_t targetId, int attackerIdx, uint16_t actId, int skillLv, bool isSkill, int16_t effectId,
                         Vec2 fallbackDir = {0.0f, 1.0f});
    void cancelPartyAttacks(int slot);
    bool tryPartyPrayer(int slot);
    void updateProjectiles(float dt);
    void clearCombatPools();
    void drawItemIconScaled(IRender2D& r, uint16_t itemId, const Rect& dst, Color tint = {255, 255, 255, 255}) const;
    void drawSkillIconScaled(IRender2D& r, int atlasIdx, const Rect& dst, Color tint = {255, 255, 255, 255}) const;
    static Color itemGradeColor(uint8_t grade);
    bool readSlotState(int slot, NativeSaveState& state) const;
    void refreshSaveSlotSummaries();
    void renderPauseMenu(IRender2D& r) const;
    bool findSpeakerWorldPos(uint8_t spkType, uint16_t spkId, Vec2& outPos) const;
    float dialogTopInset_ = 0;
    struct SpeechLayout {
        struct Line { size_t begin, end; };
        std::vector<Line> lines;
        std::string text, speaker, name, run;
        size_t columns = 0, longest = 0;
    };
    mutable SpeechLayout speechLayout_;
    struct ChoiceRow { Rect bounds{}; std::vector<std::string> lines; };
    struct ChoiceLayout { Rect frame{}; std::vector<ChoiceRow> rows; };
    mutable ChoiceLayout choiceLayout_;
    mutable std::vector<std::string> choiceLabels_;
    mutable int choiceWidth_ = 0, choiceHeight_ = 0;
    const ChoiceLayout& dialogChoiceLayout() const;
    static std::vector<std::string> wrapDialogLines(const std::string& text, int maxCols, int maxLines);
    void drawBubbleFrame(IRender2D& r, float bx, float by, float bw, float bh,
                         bool showTail, float tailX, bool tailOnTop = false) const;
    void drawStoryDialog(IRender2D& r, const WorldView& wv) const;
    CachedSprite getPartySprite(IRender2D& r, int partyIdx, uint8_t actKind, int facing, uint32_t step) const;
    TextureHandle getSheetTex(IRender2D& r, const RgbaImage& img) const;
    bool beginQuest(uint16_t id, bool scripted = false);
    bool investigateItem(int index);
    bool initStoryMember(int slot, uint16_t actorId, Entity& ally,
                         std::array<uint16_t, Inventory::kEquipSlots>& equipment,
                         std::array<ItemStack, Inventory::kEquipSlots>& items) const;
    std::vector<StoryMemberSnapshot> absentStoryMembers_;
    EventCallbacks makeEventCallbacks();
    std::string slotPath(int slot0to3) const;
    CachedSprite getEntitySprite(IRender2D& r, uint8_t packKind, uint16_t spriteId, uint32_t stepIdx,
                                 const CostumeSelection* costume = nullptr,
                                 int16_t externalPalId = -1,
                                 bool entityFlipH = false,
                                 bool isGlobalChunkIdx = false) const;
    CachedSprite getAnimSprite(IRender2D& r, uint16_t animTypeId, uint8_t actionKind,
                               int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                               int8_t displayType, uint16_t displayInfo,
                               int facing, uint32_t stepIdx, int16_t paletteId,
                               const CostumeSelection* costume = nullptr) const;
};

} // namespace inotia3::native
