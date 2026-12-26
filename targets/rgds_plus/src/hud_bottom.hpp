#pragma once

#include "native_hud_types.hpp"
#include "input_rgds.hpp"
// native_hud_types.hpp provides LivePartyState
#include "tile_renderer.hpp"
#include "ui_assets.hpp"

#include <SDL.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3 {

enum class BottomScreenMode {
    CommandDeck,
    CutsceneDeck,
    MenuDeck,
    TitleDeck,
    ClassSelectDeck,
    ShopDeck,
    MixtureDeck,
    WorldMapDeck,
    GameOverDeck,
};

enum class BottomOverlayView {
    None,
    SaveStatePanel,
    UpscalePanel,
    QuestLogPanel,
    MapPanel,
    HelpGuidePanel,
};

struct BottomHudAction {
    int switchPartyIndex = -1;
    int selectBag = -1;
    int selectEquipSlot = -1;
    int selectMenuChar = -1;   // 0..2 Skill page party switcher (does not change field leader)
    int castSlotIndex = -1;
    int assignBindTarget = -1; // 0=X, 1=Y, 2=R2
    int assignBindSlot = -1;   // 0..5
    int journalTab=-1, journalIndex=0, cycleAi=-1;
    int selectMenuTab = -1;    // 0=Status, 1=Equip, 2=Skill, 3=Party, 4=Quest, 5=System
    int assignSkillSlot = -1;  // 0..5 direct skill bind target
    bool openSkillBind = false;
    int selectedLearnedSkill = -1; // 0..7 index into LivePartyState::learnedSkills
    bool openFullMap = false;
    bool openMenu = false;
    bool safeBack = false;
    bool togglePage = false;
    bool toggleFastForward = false;
    bool quickSave = false;
    bool quickLoad = false;
    bool deleteSave = false;
    bool deleteArmed = false;
    int selectSaveSlot = -1; // 0..3 for Slot 1..4
    bool skipCutscene = false;
    bool advanceDialog = false;

    int setGraphicsScale = -1; // 0=NativeFull, 1=CloseZoom, 2=Classic32
    int setScaleFilter = -1;   // 0=PixelCrisp, 1=SoftSmooth
    bool toggleShowFps = false;
    bool swapScreens = false;
    bool openHelpGuide = false;
    bool cycleLanguage = false;
    bool overlayChanged = false;
    bool uiInteraction = false;

    // Companion decks & Pause deep controls (Phase UI-2)
    bool titleNewGame = false;
    int titleLoadSlot = -1;
    int selectClassId = -1;
    bool confirmStartClass = false;
    bool classSelectBack = false;
    int setShopTab = -1;
    bool shopConfirm = false;
    bool shopEnchant = false;
    bool mixCraft = false;
    int selectWorldNode = -1;
    bool worldWarp = false;
    bool gameOverTitle = false;
    bool gameOverResurrect = false;
    int selectStat = -1;
    bool spendStat = false;
    bool menuConfirm = false;
    int learnSkillActId = -1;
    int toggleSkillPane = -1;
    int swapReserveSlot = -1;
    int focusReserveRow = -1;
    bool toggleReserveTarget = false;
};

/// 1024x768 Bottom Touchscreen: Command Deck, Cutscene Deck, and Pause/Menu Deck (zero mirroring).
class HudBottom {
public:
    ~HudBottom() { shutdown(); }
    void shutdown();

    BottomHudAction handleTouch(const InputState& input, const MapData& map,
                                BottomScreenMode mode, bool inGameplayField = true,
                                bool inPauseMenu = false,
                                int activeSaveSlot = 0,
                                const std::array<bool, 4>& slotExists = {},
                                const LivePartyState* party = nullptr,
                                int pauseTabIdx = -1, bool confirmation = false,
                                const GameUiSnapshot* ui = nullptr);

    /// Updates transient pressed flash and critical HP blink phase; returns true when redraw needed.
    bool tickVisualState(uint32_t nowMs, const LivePartyState& party);

    void render(SDL_Renderer* ren,
                TileRenderer& tileRenderer, const MapData& map,
                const LivePartyState& party, const GameUiSnapshot& uiSnap,
                const ButtonSkillBindings& bindings,
                BottomScreenMode mode, int ffSpeed, bool dualWindow,
                const std::string& statusToast, const UiAssets* uiAssets = nullptr,
                int activeSaveSlot = 0,
                const std::array<bool, 4>& slotExists = {},
                bool isSkillEquip = false,
                bool inPauseMenu = false,
                bool screensSwapped = false,
                int graphicsScaleMode = 0,
                int languageId = 0,
                int scaleFilter = 0,
                bool showFps = false) const;

    bool isBindMode() const { return bindMode_; }
    int bindTarget() const { return bindTarget_; }
    void syncPauseSkill(int pane, int index, int focus) {
        skillPane_ = pane;
        selectedSkillIdx_ = index;
        focusedSkillIdx_ = focus;
    }
    int selectedSkillIdx() const { return selectedSkillIdx_; }
    int selectedQuestIdx() const { return selectedQuestIdx_; }
    int questScrollLine() const { return questScrollLine_; }
    int journalScroll() const { return journalScroll_; }
    int questListScroll() const { return questListScroll_; }
    int selectedMapMarker() const { return selectedMapMarker_; }
    int mapListScroll() const { return mapListScroll_; }
    void setSelectedEquipSlot(int slot) { selectedEquipSlot_ = slot; }
    int selectedEquipSlot() const { return selectedEquipSlot_; }
    int skillPane() const { return skillPane_; }
    int worldListScroll() const { return worldListScroll_; }
    void syncReserve(int target, int focus, bool hasSecondPage) {
        mercSwapTargetSlot_ = target;
        reserveFocus_ = focus;
        if (!hasSecondPage) reservePage_ = 0;
        else if (focus >= 0) reservePage_ = focus / 8;
    }
    int reservePage() const { return reservePage_; }
    int pressedId() const { return pressedId_; }
    void cancelDelete() { deleteConfirmSlot_ = -1; }
    int deleteConfirmSlot() const { return deleteConfirmSlot_; }
    bool critBlinkOn() const { return critBlinkOn_; }
    BottomOverlayView overlayView() const { return overlayView_; }
    static int resolvePauseTabIdx(const GameUiSnapshot& uiSnap, bool isSkillEquip, int fallbackTab = 0);
    void closeOverlay() { overlayView_ = BottomOverlayView::None; deleteConfirmSlot_ = -1; }
    void openHelpGuide() { overlayView_ = BottomOverlayView::HelpGuidePanel; deleteConfirmSlot_ = -1; }
    void clearSelectedSkill() { selectedSkillIdx_ = -1; }
    void onMapChanged() { selectedMapMarker_ = -1; mapListScroll_ = 0; }
    void resetSelectionState() {
        selectedSkillIdx_ = -1;
        selectedQuestIdx_ = 0;
        questScrollLine_ = 0;
        questListScroll_ = 0;
        selectedMapMarker_ = -1;
        mapListScroll_ = 0;
        selectedEquipSlot_ = 0;
    }

private:
    mutable std::string deckText_ = std::string(160, ' '); // reusable BitmapText buffer
    bool bindMode_ = false;
    BottomOverlayView overlayView_ = BottomOverlayView::None;
    int bindTarget_ = 0; // 0=X, 1=Y, 2=R2
    int selectedSkillIdx_ = -1;
    int focusedSkillIdx_ = -1;
    int selectedQuestIdx_ = 0;
    int questScrollLine_ = 0;
    int questListScroll_ = 0;
    int selectedMapMarker_ = -1;
    int mapListScroll_ = 0;
    int selectedEquipSlot_ = 0;
    int skillPane_ = 0; // 0=Active, 1=Passive
    int worldListScroll_ = 0;
    int reservePage_ = 0;
    int reserveFocus_ = -1;
    int mercSwapTargetSlot_ = 1; // 1=Slot 2, 2=Slot 3
    mutable int journalScroll_=0, journalMax_=0, journalKey_=-1;
    mutable std::string journalNotes_;
    mutable std::vector<std::string> journalLines_;
    mutable int cachedQuestMaxScroll_ = 0;
    int deleteConfirmSlot_ = -1;
    uint32_t deleteConfirmUntilMs_ = 0;
    int pressedId_ = -1;
    uint32_t pressedUntilMs_ = 0;
    bool critBlinkOn_ = false;
    mutable SDL_Texture* bgCacheTex_ = nullptr;
    mutable SDL_Renderer* bgCacheRen_ = nullptr;
    mutable bool bgCacheReady_ = false;

    void renderStaticChrome(SDL_Renderer* ren, int oy) const;
    bool ensureStaticChromeCache(SDL_Renderer* ren) const;
    void renderJournal(SDL_Renderer*,const LivePartyState&,int,const UiAssets*) const;
    void renderQuestBody(SDL_Renderer* ren, const LivePartyState& party, int oy, int topY, int bodyH) const;
    bool handleQuestBodyTouch(int tx, int ty, int topY, int bodyH, const LivePartyState* party, uint32_t nowMs);
    void renderActiveEffectsBox(SDL_Renderer* ren, const LivePartyState& party, int oy) const;
    void renderPauseStatusTab(SDL_Renderer* ren, const LivePartyState& party, int oy) const;
    void renderPauseEquipTab(SDL_Renderer* ren, const LivePartyState& party, int oy, const UiAssets* uiAssets) const;
    void renderPausePartyTab(SDL_Renderer* ren, const LivePartyState& party, int oy, const UiAssets* uiAssets) const;
    void renderPauseSystemTab(SDL_Renderer* ren, int oy, int ffSpeed, int activeSaveSlot,
                              const std::array<bool, 4>& slotExists, int graphicsScaleMode,
                              int languageId = 0, const LivePartyState* party = nullptr,
                              bool screensSwapped = false, int scaleFilter = 0,
                              bool showFps = false, const UiAssets* assets = nullptr) const;
    void renderTitleDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                         const std::array<bool, 4>& slotExists, int graphicsScaleMode,
                         int languageId, int scaleFilter, int focus, const UiAssets* assets) const;
    void renderChronicle(SDL_Renderer* ren, int oy, const GameUiSnapshot& ui, const UiAssets* assets,
                         int speed, const std::string& toast) const;
    void renderClassSelectDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                               const UiAssets* uiAssets) const;
    void renderShopDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                        const UiAssets* uiAssets) const;
    void renderMixtureDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                           const UiAssets* uiAssets) const;
    void renderWorldMapDeck(SDL_Renderer* ren, int oy, const LivePartyState& party) const;
    void renderGameOverDeck(SDL_Renderer* ren, int oy, const LivePartyState& party) const;
};

} // namespace inotia3
