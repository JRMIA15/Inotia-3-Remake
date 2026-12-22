#pragma once

#include "gpu_2d_renderer.hpp"
#include "gpu_ui_assets.hpp"
#include "hle_game_hooks.hpp"
#include "party_system.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace inotia3::android {

enum class AndroidModal {
    None,
    System,
    Quest,
    Map,
};

struct AndroidViewport {
    int x = 0;
    int y = 0;
    int w = 480;
    int h = 320;
};

struct AndroidHudAction {
    bool attackPressed = false;
    bool backPressed = false;
    bool menuPressed = false;
    bool openWorldMap = false;
    bool togglePage = false;
    bool cycleSpeed = false;
    bool advanceDialog = false;
    bool skipCutscene = false;
    bool reimportAssets = false;
    bool cycleLanguage = false;

    int castSlot = -1;
    int switchParty = -1;
    int selectSlot = -1;
    int saveSlot = -1;
    int loadSlot = -1;
    int deleteSlot = -1;
    int setScaleMode = -1; // 0=CrispFit, 1=Integer, 2=SmoothFit, 3=Full
    int setOpacityPct = -1; // 60, 80, 100

    bool passTouchToGame = false;
    int gameTouchAction = 0; // 0=down, 1=move, 2=up
    int gameTouchX = 0;
    int gameTouchY = 0;
};

/// Carnia Forged-Iron single-screen virtual gamepad, HUD & modals rendered via GLES 2.0.
class AndroidHud {
public:
    void setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, int scaleMode);
    void setOpacityPercent(int pct);
    int opacityPercent() const { return opacityPct_; }

    void setPhysicalGamepadActive(bool active) { gamepadActive_ = active; }
    bool isPhysicalGamepadActive() const { return gamepadActive_; }

    AndroidModal modal() const { return modal_; }
    void closeModal() { modal_ = AndroidModal::None; deleteConfirmSlot_ = -1; }
    void onMapChanged() { selectedMarker_ = -1; }

    float joyX() const { return joyX_; }
    float joyY() const { return joyY_; }
    bool joyActive() const { return joyPointerId_ >= 0; }

    const AndroidViewport& gameViewport() const { return vp_; }

    AndroidHudAction handleTouch(int pointerId, int action, float px, float py,
                                 const GameUiSnapshot& uiSnap, bool inField, bool inCutscene,
                                 int activeSlot, const std::array<bool, 4>& slotExists,
                                 const LivePartyState& party);

    void render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                const LivePartyState& party, const GameUiSnapshot& uiSnap,
                bool inField, bool inCutscene, bool skippable,
                int ffSpeed, int scaleMode, int languageId,
                int activeSlot, const std::array<bool, 4>& slotExists,
                const std::string& toast);

private:
    struct RectF {
        float x = 0, y = 0, w = 0, h = 0;
        bool contains(float px, float py) const {
            return px >= x && px <= x + w && py >= y && py <= y + h;
        }
        float cx() const { return x + w * 0.5f; }
        float cy() const { return y + h * 0.5f; }
    };

    int screenW_ = 1280;
    int screenH_ = 720;
    int safeL_ = 0, safeT_ = 0, safeR_ = 0, safeB_ = 0;
    AndroidViewport vp_{};

    int opacityPct_ = 85;
    bool gamepadActive_ = false;
    AndroidModal modal_ = AndroidModal::None;

    int activeSlot_ = 0;
    int deleteConfirmSlot_ = -1;
    int selectedQuestIdx_ = 0;
    int selectedMarker_ = -1;

    int joyPointerId_ = -1;
    float joyX_ = 0.0f;
    float joyY_ = 0.0f;
    int gameTouchPointerId_ = -1;

    float joyBaseCx_ = 0, joyBaseCy_ = 0, joyRadius_ = 80;
    RectF btnAtk_{}, btnBack_{}, btnPage_{};
    std::array<RectF, 6> slotRects_{};
    std::array<RectF, 3> partyRects_{};
    RectF minimapRect_{};
    RectF btnQuest_{}, btnMenu_{}, btnSpeed_{}, btnSys_{};
    RectF btnNext_{}, btnSkip_{};

    void recomputeLayout(int scaleMode);
    void screenToGame(float px, float py, int& gx, int& gy) const;
    void renderSystemModal(Gpu2dRenderer& r, int ffSpeed, int scaleMode, int languageId,
                           int activeSlot, const std::array<bool, 4>& slotExists);
    void renderQuestModal(Gpu2dRenderer& r, const LivePartyState& party);
    void renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map, const LivePartyState& party);
    uint8_t hudAlpha(uint8_t base = 220) const;
};

} // namespace inotia3::android
