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
    Map,
    Help,
    Sound,
};

struct AndroidViewport {
    int x = 0;
    int y = 0;
    int w = 480;
    int h = 320;
};

struct AndroidHudAction {
    bool attackPressed = false;
    bool interactPressed = false;
    bool menuPressed = false;
    int soundChannel = -1;
    int soundLevel = 0;
    bool toggleAutoBattle = false;
    bool openWorldMap = false;
    bool togglePage = false;
    bool openSettings = false;
    bool returnTitle = false;
    bool cycleAttack = false;
    bool skipCutscene = false;
    bool reimportAssets = false;
    bool cycleLanguage = false;

    int castSlot = -1;
    int switchParty = -1;
    int selectSlot = -1;
    int saveSlot = -1;
    int loadSlot = -1;
    int deleteSlot = -1;
    int setOpacityPct = -1;   // 0..100 on release

    bool passTouchToGame = false;
    int gameTouchAction = 0; // 0=down, 1=move, 2=up
    float gameLogicalX = 0.0f;
    float gameLogicalY = 0.0f;
};

/// Carnia Forged-Iron single-screen adaptive touch HUD, virtual gamepad, and modals (GLES 2.0).
class AndroidHud {
public:
    void setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, float density = 2.0f);
    void setTome(int i,const std::string& role,const std::string& area) {
        tomeClass_[i]=role;
        tomeMap_[i]=area;
    }
    void setOpacityPercent(int pct);
    int opacityPercent() const { return opacityPct_; }
    void setSoundLevels(int bgm, int sfx) { soundLevels_ = {bgm, sfx}; }
    void openSound();
    int soundChannel() const { return soundChannel_; }
    void selectSoundChannel(int channel) { soundChannel_ = channel; }
    void setAttackStyle(int style) { attackStyle_ = style; }
    bool isAttackHeld() const { return atkPointerId_ >= 0; }

    void setPhysicalGamepadActive(bool active) { gamepadActive_ = active; }
    bool isPhysicalGamepadActive() const { return gamepadActive_; }

    AndroidModal modal() const { return modal_; }
    void cancelDelete() { deleteConfirmSlot_ = -1; }
    void expireDelete(double now) {
        inputTimeMs_ = now;
        if (now >= deleteDeadlineMs_) cancelDelete();
    }
    void setMarkers(int mapId,std::vector<native::HudMarkerView> points);
    void setCheckpointSlot(int slot) { checkpointSlot_=slot; }
    void openSystem() { modal_=AndroidModal::System; cancelDelete(); resetPointers(); }
    void openHelp() { modal_ = AndroidModal::Help; deleteConfirmSlot_ = -1; resetPointers(); }
    void closeModal() {
        modal_ = returnToSystem_ ? AndroidModal::System : AndroidModal::None;
        returnToSystem_ = false;
        resetPointers();
        deleteConfirmSlot_ = -1;
    }
    void resetPointers();

    float joyX() const { return joyX_; }
    float joyY() const { return joyY_; }
    bool joyActive() const { return joyPointerId_ >= 0; }

    const AndroidViewport& gameViewport() const { return vp_; }
    float dialogControlsBottom() const { return btnSkip_.y + btnSkip_.h + 4.0f * unit_; }
    float noticeLeft() const { return btnMenu_.x + btnMenu_.w + 6*unit_; }
    float noticeRight() const { return partyRects_[0].x - 6*unit_; }
    int logicalW() const { return logicalW_; }
    int logicalH() const { return logicalH_; }

    AndroidHudAction handleTouch(int pointerId, int action, float px, float py,
                                 const native::HudSnapshot& snap,
                                 int activeSlot, const std::array<bool, 4>& slotExists);

    void render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                const native::HudSnapshot& snap,
                const std::array<native::SaveSlotSummary, 4>& saveSummaries,
                int ffSpeed,
                int activeSlot, const std::array<bool, 4>& slotExists,
                const std::string& toast);

private:
    struct RectF {
        float x = 0, y = 0, w = 0, h = 0;
        bool contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
        bool roundHit(float px,float py) const {
            float dx=px-cx(),dy=py-cy();
            return dx*dx+dy*dy<=w*w*.25f;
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

    int opacityPct_ = 80, opacityPointer_ = -1;
    bool gamepadActive_ = false;
    AndroidModal modal_ = AndroidModal::None;

    int activeSlot_ = 0;
    double inputTimeMs_ = 0, deleteDeadlineMs_ = 0;
    int deleteConfirmSlot_ = -1;

    int joyPointerId_ = -1;
    int atkPointerId_ = -1;
    float joyX_ = 0.0f;
    float joyY_ = 0.0f;
    int gameTouchPointerId_ = -1;

    float joyBaseCx_ = 0, joyBaseCy_ = 0, joyRadius_ = 84;
    RectF btnAtk_{}, btnPage_{}, btnInteract_{};
    bool fieldDimmed_=false;
    std::array<int,2> soundLevels_{100,100};
    int soundPointer_ = -1, soundChannel_ = 0;
    struct SoundLayout {
        RectF frame, back;
        std::array<RectF,2> sliders;
    } sound_;
    void renderSound(Gpu2dRenderer& r) const;
    int attackStyle_ = 0;
    int checkpointSlot_ = -1;
    bool returnToSystem_ = false;
    float unit_=1;
    struct SystemLayout {
        RectF frame,close,left,right,audio,autoBattle,attack,settings,title,help,reimport;
        std::array<RectF,4> slots;
        std::array<RectF,3> actions;
        RectF opacity;
        RectF track() const {
            return {opacity.x+.15f*opacity.w,opacity.y,.64f*opacity.w,opacity.h};
        }
        bool compact=false;
    } sys_;
    std::array<std::string,4> tomeClass_,tomeMap_;
    int memberForRow(int row,int leader) const {
        return row==0 ? leader : row==leader ? 0 : row;
    }
    std::vector<native::HudMarkerView> markers_;
    int markerMap_=-1, pin_=-1, mapPage_=0;
    RectF mapFit_{};
    int mapCols_=0,mapRows_=0;
    RectF mapRow(int i) const;
    RectF mapNav(int i) const;
    void touchMap(float x,float y,AndroidHudAction& out);
    void drawMarkers(Gpu2dRenderer& r,const native::HudSnapshot& snap,RectF fit,bool mini);
    RectF worldMapButton() const;
    void layoutSystem(float width,float height);
    void handleSystem(float x,float y,bool field,const std::array<bool,4>& exists,AndroidHudAction& out);
    std::array<RectF, 6> slotRects_{};
    std::array<RectF, 3> partyRects_{};
    RectF minimapRect_{};
    RectF btnSys_{}, btnMenu_{};
    RectF btnMenuSys_{}, btnSkip_{};

    void recomputeLayout();
    void screenToLogical(float px, float py, float& lx, float& ly) const;
    void renderSystemModal(Gpu2dRenderer& r,GpuUiAssets& assets,bool field,bool autoBattle,int languageId,
                           int activeSlot, const std::array<bool, 4>& slotExists,
                           const std::array<native::SaveSlotSummary, 4>& saveSummaries);
    void renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map, const native::HudSnapshot& snap);
    uint8_t hudAlpha(uint8_t base = 220) const;
};

} // namespace inotia3::android
