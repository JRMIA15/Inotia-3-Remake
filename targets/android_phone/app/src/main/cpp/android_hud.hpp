#pragma once

#include "asset_formats.hpp"
#include "engine_types.hpp"
#include "gpu_2d_renderer.hpp"
#include "gpu_ui_assets.hpp"
#include "native_save.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace inotia3::android {

enum class AndroidModal {
    None,
    System,
    Quest,
    Map,
    Help,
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
    bool toggleAutoBattle = false;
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
    int setViewportMode = -1; // 0=Wide Fill, 1=Classic 3:2 Fit
    int setOpacityPct = -1;   // 60, 80, 100

    bool passTouchToGame = false;
    int gameTouchAction = 0; // 0=down, 1=move, 2=up
    float gameLogicalX = 0.0f;
    float gameLogicalY = 0.0f;
};

/// Carnia Forged-Iron single-screen adaptive touch HUD, virtual gamepad, and modals (GLES 2.0).
class AndroidHud {
public:
    void setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, int viewportMode, float density = 2.0f);
    void setOpacityPercent(int pct);
    int opacityPercent() const { return opacityPct_; }

    void setPhysicalGamepadActive(bool active) { gamepadActive_ = active; }
    bool isPhysicalGamepadActive() const { return gamepadActive_; }

    AndroidModal modal() const { return modal_; }
    void cancelDelete() { deleteConfirmSlot_ = -1; }
    void expireDelete(double now) {
        inputTimeMs_ = now;
        if (now >= deleteDeadlineMs_) cancelDelete();
    }
    void openHelp() { modal_ = AndroidModal::Help; deleteConfirmSlot_ = -1; }
    void closeModal() { modal_ = AndroidModal::None; deleteConfirmSlot_ = -1; }
    void resetPointers();

    float joyX() const { return joyX_; }
    float joyY() const { return joyY_; }
    bool joyActive() const { return joyPointerId_ >= 0; }

    const AndroidViewport& gameViewport() const { return vp_; }
    float dialogControlsBottom() const { return btnNext_.y + btnNext_.h; }
    float noticeLeft() const { return partyRects_[0].x + partyRects_[0].w; }
    float noticeRight() const { return minimapRect_.x; }
    int logicalW() const { return logicalW_; }
    int logicalH() const { return logicalH_; }

    AndroidHudAction handleTouch(int pointerId, int action, float px, float py,
                                 const native::HudSnapshot& snap,
                                 int activeSlot, const std::array<bool, 4>& slotExists);

    void render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                const native::HudSnapshot& snap,
                const std::array<native::SaveSlotSummary, 4>& saveSummaries,
                int ffSpeed, int viewportMode,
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
    float density_ = 2.0f;
    float joyRestCx_ = 0, joyRestCy_ = 0;
    int logicalW_ = 568;
    int logicalH_ = 320;
    AndroidViewport vp_{};

    int opacityPct_ = 80;
    bool gamepadActive_ = false;
    AndroidModal modal_ = AndroidModal::None;

    int activeSlot_ = 0;
    double inputTimeMs_ = 0, deleteDeadlineMs_ = 0;
    int deleteConfirmSlot_ = -1;
    int selectedQuestIdx_ = 0;

    int joyPointerId_ = -1;
    float joyX_ = 0.0f;
    float joyY_ = 0.0f;
    int gameTouchPointerId_ = -1;

    float joyBaseCx_ = 0, joyBaseCy_ = 0, joyRadius_ = 84;
    RectF btnAtk_{}, btnBack_{}, btnPage_{};
    std::array<RectF, 6> slotRects_{};
    std::array<RectF, 3> partyRects_{};
    RectF minimapRect_{};
    RectF btnAuto_{}, btnSpeed_{}, btnSys_{}, btnQuest_{}, btnMenu_{};
    RectF btnMenuSys_{}, btnNext_{}, btnSkip_{};

    void recomputeLayout(int viewportMode);
    void screenToLogical(float px, float py, float& lx, float& ly) const;
    void renderSystemModal(Gpu2dRenderer& r, int ffSpeed, int viewportMode, int languageId,
                           int activeSlot, const std::array<bool, 4>& slotExists,
                           const std::array<native::SaveSlotSummary, 4>& saveSummaries);
    void renderQuestModal(Gpu2dRenderer& r, const native::HudSnapshot& snap);
    void renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map, const native::HudSnapshot& snap);
    uint8_t hudAlpha(uint8_t base = 220) const;
};

} // namespace inotia3::android
