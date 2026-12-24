#pragma once

#include <SDL.h>
#include <cstdint>
#include <string>
#include <vector>

#ifdef __linux__
#include <drm/drm_mode.h>
#endif

namespace inotia3 {

struct TopCursorOverlay {
    bool active = false;
    float cx = 0.0f;
    float cy = 0.0f;
    float bw = 40.0f;
    float bh = 40.0f;
};

/// Single source of truth for mapping between native 480x320 game coordinates
/// and the scaled top-screen viewport on a 1024x768 panel.
struct GameViewportTransform {
    int vpX = 0;
    int vpY = 0;
    int vpW = 1024;
    int vpH = 768;
    int gameW = 480;
    int gameH = 320;

    float scaleX() const { return static_cast<float>(vpW) / static_cast<float>(gameW > 0 ? gameW : 1); }
    float scaleY() const { return static_cast<float>(vpH) / static_cast<float>(gameH > 0 ? gameH : 1); }

    int gameToDisplayX(float gx) const;
    int gameToDisplayY(float gy) const;
    SDL_Rect gameBoxToViewportRect(float cx, float cy, float bw, float bh, float padGamePx = 2.0f) const;
    void displayToGame(int dx, int dy, int& outGx, int& outGy) const;
};

enum class ViewportPreset : int {
    NativeFull = 0, // 512x384 -> 1024x768 exact 2x fullscreen (viewHeight = 240)
    CloseZoom  = 1, // 512x384 -> 1024x768 exact 2x fullscreen (viewHeight = 192, zoomed 2x world)
    Classic32  = 2, // 480x320 -> 960x640 centered inside Carnia Grimoire bezel
};

enum class ScaleFilter : int {
    PixelCrisp = 0, // Nearest exact integer pixel doubling
    SoftSmooth = 1, // Fast 2x integer smooth bilinear (no float LUT overhead)
};

using GraphicsScaleMode = ViewportPreset;

/// Manages RG DS Plus dual 1024x768 displays (native Linux DRM/KMS DSI-1 + DSI-2 on BananaOS)
/// with desktop single-window SDL2 fallback.
class DualScreen {
public:
    ~DualScreen();

    static constexpr int kScreenW = 1024;
    static constexpr int kScreenH = 768;
    // Internal 3:2 native Inotia 3 canvas (480x320 matching libgame.so GLES1 framebuffer)
    static constexpr int kGameW = 480;
    static constexpr int kGameH = 320;

    bool init(const char* title);
    void shutdown();

    void beginFrame(bool clearTop = true, bool clearBot = true);
    /// Presents dirty panels; when directTopRgba != nullptr on DRM dual mode, blits directly
    /// from the 480x320 framebuffer into the back dumb buffer.
    void present(bool topDirty = true, bool botDirty = true,
                 const uint8_t* directTopRgba = nullptr,
                 const TopCursorOverlay* cursorOverlay = nullptr);
    void presentTop(const uint8_t* directTopRgba,
                    const TopCursorOverlay* cursorOverlay = nullptr);
    bool canPresentBottom();
    void presentBottom(bool waitIfBusy = false);

    /// Re-awakens any dual-panel backlight/DPMS turned off by BananaOS lid-close suspend.
    void ensureBacklightsAwake(bool force = false);

    SDL_Renderer* topRenderer() const { return topRenderer_; }
    SDL_Renderer* bottomRenderer() const { return bottomRenderer_; }
    bool isDualWindow() const { return dualWindow_; }
    bool isDrmDual() const { return drmDual_; }
    bool vsyncEnabled() const { return vsyncEnabled_; }
    uint32_t bottomWindowId() const { return bottomWindowId_; }
    uint32_t topWindowId() const { return topWindowId_; }
    int topWidth() const { return topW_; }
    int topHeight() const { return topH_; }
    int botWidth() const { return botW_; }
    int botHeight() const { return botH_; }

    /// Convert window/touch coordinates to logical 1024x768 bottom-screen coordinates.
    bool mapToBottomScreen(uint32_t windowId, float normX, float normY, int& outX, int& outY) const;
    bool mapMouseToBottomScreen(uint32_t windowId, int winX, int winY, int& outX, int& outY) const;

    void setSwapped(bool swapped);
    bool isSwapped() const { return swapped_; }
    bool mapBottomTouchToGame(int tx, int ty, int& outGx, int& outGy) const;

    const GameViewportTransform& topViewport() const { return topViewport_; }
    void setGameResolution(int w, int h);
    void setViewportPreset(ViewportPreset preset);
    ViewportPreset viewportPreset() const { return viewportPreset_; }
    void setScaleFilter(ScaleFilter filter);
    ScaleFilter scaleFilter() const { return scaleFilter_; }
    void setGraphicsScaleMode(GraphicsScaleMode mode) { setViewportPreset(mode); }
    GraphicsScaleMode graphicsScaleMode() const { return viewportPreset_; }

private:
#ifdef __linux__
    struct DrmDumbBuffer {
        uint32_t handle = 0;
        uint32_t fbId = 0;
        uint32_t pitch = 0;
        uint64_t size = 0;
        uint8_t* map = nullptr;
    };

    struct DrmPanel {
        std::string name;
        uint32_t connectorId = 0;
        uint32_t crtcId = 0;
        drm_mode_modeinfo mode{};
        drm_mode_crtc savedCrtc{};
        bool hasSavedCrtc = false;
        int w = 1024;
        int h = 768;
        DrmDumbBuffer bufs[2]{};
        bool bezelDirty[2]{true, true};
        int back = 0;
        bool flipPending = false;
        bool firstFlipLogged = false;
    };

    struct SavedBacklight {
        std::string dir;
        int origPower = 0;
        int origBrightness = 0;
        bool hasPower = false;
        bool hasBrightness = false;
    };

    int drmFd_ = -1;
    DrmPanel topPanel_{};
    DrmPanel botPanel_{};
    SDL_Surface* botSurf_ = nullptr;
    std::vector<SavedBacklight> savedBacklights_;
    std::vector<int> topSrcX_;
    std::vector<int> topSrcY_;
    std::vector<int> topBilinX0_, topBilinX1_, topBilinWx_;
    std::vector<int> topBilinY0_, topBilinY1_, topBilinWy_;

    void recomputeTopViewport();

    bool initDrmDualScreen();
    void enableAllBacklights();
    void restoreBacklights();
    void drainDrmFlipEvents(int timeoutMs);
    bool waitPanelFlip(DrmPanel& panel, int maxWaitMs = 24);
    void flushPanelToDrm(DrmPanel& panel, SDL_Surface* surf, const uint8_t* directRgba, uint64_t tag,
                         const TopCursorOverlay* cursorOverlay = nullptr);
    void destroyDrmPanel(DrmPanel& panel);
#endif

    void destroyWindowsAndRenderers();

    SDL_Window* topWin_ = nullptr;
    SDL_Window* bottomWin_ = nullptr;
    SDL_Renderer* topRenderer_ = nullptr;
    SDL_Renderer* bottomRenderer_ = nullptr;
    uint32_t topWindowId_ = 0;
    uint32_t bottomWindowId_ = 0;
    int topW_ = kScreenW;
    int topH_ = kScreenH;
    int botW_ = kScreenW;
    int botH_ = kScreenH;
    int gameW_ = 512;
    int gameH_ = 384;
    GameViewportTransform topViewport_{0, 0, kScreenW, kScreenH, 512, 384};
    bool drmDual_ = false;
    bool dualWindow_ = false;
    bool vsyncEnabled_ = false;
    bool swapped_ = false;
    ViewportPreset viewportPreset_ = ViewportPreset::NativeFull;
    ScaleFilter scaleFilter_ = ScaleFilter::PixelCrisp;
};

} // namespace inotia3
