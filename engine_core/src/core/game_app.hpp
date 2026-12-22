#pragma once

#include "engine_types.hpp"
#include "entity.hpp"
#include "event_vm.hpp"
#include "font_loader.hpp"
#include "game_database.hpp"
#include "inventory.hpp"
#include "native_save.hpp"
#include "platform_ifaces.hpp"
#include "quest_manager.hpp"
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

    void setViewport(ViewportConfig vp) { vp_ = vp; }
    const ViewportConfig& viewport() const { return vp_; }

    void startNewGame(int classId);
    void tick(float dt, const InputSnapshot& input);
    void render(IRender2D& r) const;
    void onRenderContextLost(IRender2D* r = nullptr);

    bool saveSlot(int slot0to3);
    bool loadSlot(int slot0to3);
    bool deleteSlot(int slot0to3);
    bool slotExists(int slot0to3) const;
    void setLanguage(int langId);
    int languageId() const { return languageId_; }
    int gameSpeed() const { return gameSpeed_; }
    void setGameSpeed(int spd) { gameSpeed_ = (spd < 1) ? 1 : ((spd > 3) ? 3 : spd); }

    HudSnapshot exportHudSnapshot() const;

    const GameDatabase& database() const { return db_; }
    const SpritePack& sprites() const { return sprites_; }
    const WorldMap& worldMap() const { return map_; }
    const EventVm& eventVm() const { return events_; }
    const QuestManager& questManager() const { return quests_; }
    const Inventory& inventory() const { return inventory_; }
    const std::array<Entity, 3>& partyEntities() const { return party_; }
    const std::array<bool, 3>& partyPresentFlags() const { return partyPresent_; }
    int activePartyIndex() const { return activePartyIdx_; }
    int shortcutPageIndex() const { return shortcutPage_; }
    int pauseTab() const { return pauseTab_; }
    void setPauseTab(int t) { pauseTab_ = (t < 0) ? 0 : ((t > 5) ? 5 : t); }
    int pauseCursor() const { return pauseCursor_; }
    bool pauseDetailOpen() const { return pauseDetailOpen_; }
    bool isAudioMuted() const { return audioMuted_; }
    int menuCharIdx() const { return menuCharIdx_; }
    void setMenuCharIdx(int idx) { if (idx >= 0 && idx < 3 && partyPresent_[idx]) menuCharIdx_ = idx; }
    void advanceCutsceneDialog();
    void skipCutscene();
    void cancelNpcChatIfAllowed();
    const std::vector<PersistentNpcRecord>& persistentNpcs() const { return persistentNpcs_; }
    const std::vector<Entity>& monsters() const { return monsters_; }
    const std::vector<Entity>& npcs() const { return npcs_; }
    AppMode mode() const { return mode_; }
    void setMode(AppMode m) { mode_ = m; }
    void switchPartyMember(int idx0to2);
    void toggleShortcutPage() { shortcutPage_ = (shortcutPage_ == 0) ? 6 : 0; }
    bool triggerAttack();
    bool interactNearestNpc();
    bool castShortcutSlot(int slot0to5);
    bool useOrEquipBagIndex(int bagIdx);
    bool useOrEquipBagIndexForChar(int bagIdx, int targetPartyIdx);
    bool learnOrUpgradeSkill(int charIdx, uint16_t actId);
    bool assignSkillToShortcut(uint16_t actId, int slot0to5);
    void selectDialogChoice(int choiceIdx);
    int selectedClassId() const { return selectedClassId_; }
    void selectClass(int id);

    // Testing/debug helpers
    void killAllMonstersForTest();
    bool debugTriggerNpcTalk(uint16_t npcId);

private:
    struct ActiveEffect {
        Vec2 pos{};
        uint16_t effectId = 0;
        float age = 0.0f;
        float duration = 0.45f;
    };
    struct CachedSprite {
        TextureHandle tex = 0;
        int w = 0;
        int h = 0;
        int ax = 0;
        int ay = 0;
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
    QuestManager quests_;
    EventVm events_;

    AppMode mode_ = AppMode::Title;
    int languageId_ = 0;
    int gameSpeed_ = 1;
    int activePartyIdx_ = 0;
    int menuCharIdx_ = 0;
    int pauseTab_ = 0;
    int pauseCursor_ = 0;
    int pauseSubCursor_ = 0;
    int pauseQuestScroll_ = 0;
    int pauseSaveSlot_ = 0;
    bool pauseDetailOpen_ = false;
    bool audioMuted_ = false;
    float pauseNavCooldown_ = 0.0f;
    int selectedClassId_ = 1;
    int shortcutPage_ = 0;
    bool prevAttack_ = false;
    bool prevBack_ = false;
    bool prevMenu_ = false;
    bool prevPageToggle_ = false;
    bool prevCycleParty_ = false;
    float portalCooldownSec_ = 0.0f;
    float animTime_ = 0.0f;
    float fadeAlpha_ = 0.0f;
    float fadeTarget_ = 0.0f;
    bool eventCombatActive_ = false;
    bool prologueBlockActive_ = false;
    bool hasSavedMainHero_ = false;
    int mapEffectMode_ = 0;
    uint32_t nextEntityId_ = 2000;
    Entity savedMainHero_{};
    std::string eventTipToast_;
    float eventTipTimer_ = 0.0f;
    bool cameraOverrideActive_ = false;
    Vec2 cameraOverridePos_{};
    uint32_t rngSeed_ = 0x13579bdfu;

    std::array<Entity, 3> party_{};
    std::array<bool, 3> partyPresent_{};
    std::vector<Entity> npcs_;
    std::vector<Entity> monsters_;
    std::vector<PersistentNpcRecord> persistentNpcs_;
    std::unordered_set<uint64_t> hiddenMapActors_;
    std::unordered_set<uint16_t> defeatedEventMonsters_;
    std::vector<ActiveEffect> activeEffects_;
    std::vector<FloatingNumber> floatNums_;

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
        bool stunned = false;
    };
    mutable bool titleUploaded_ = false;
    mutable bool pendingSpriteClear_ = false;
    mutable uint64_t frameCounter_ = 0;
    mutable std::vector<DrawableProp> renderProps_;
    mutable std::vector<YDrawable> drawList_;
    mutable TextureHandle titleTex_ = 0;
    mutable int titleW_ = 0, titleH_ = 0;
    mutable std::unordered_map<uint64_t, CachedSprite> spriteTexCache_;
    mutable std::unordered_map<const RgbaImage*, TextureHandle> sheetTexCache_;

    void recomputePartyStats();
    void populateMapEntities(int mapId);
    void dealDamageToMonster(Entity& attacker, Entity& m, const ActSkillData* skill = nullptr, int skillLv = 1);
    void onCutsceneEnded(float portalGraceSec = 0.8f);
    void renderPauseMenu(IRender2D& r) const;
    bool findSpeakerWorldPos(uint8_t spkType, uint16_t spkId, Vec2& outPos) const;
    static std::vector<std::string> wrapDialogLines(const std::string& text, int maxCols, int maxLines);
    void drawSpeechBubble(IRender2D& r, float anchorX, float anchorY, const std::string& speakerName,
                          const std::vector<std::string>& lines, bool showNextIndicator,
                          float maxBottomY) const;
    void drawStoryDialog(IRender2D& r, const WorldView& wv) const;
    CachedSprite getPartySprite(IRender2D& r, int partyIdx, uint8_t actKind, int facing, uint32_t step) const;
    TextureHandle getSheetTex(IRender2D& r, const RgbaImage& img) const;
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
