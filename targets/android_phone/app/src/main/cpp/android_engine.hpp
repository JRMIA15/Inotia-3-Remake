#pragma once

#include "android_hud.hpp"
#include "frame_clock.hpp"
#include "android_render2d.hpp"
#include "game_app.hpp"
#include "gpu_2d_renderer.hpp"
#include "gpu_ui_assets.hpp"

#include <array>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace inotia3::android {

struct AudioCallbacks {
    std::function<void(int id, const std::string& name, bool isStreaming)> onCreate;
    std::function<void(int id, int repeat)> onPlay;
    std::function<void(int id)> onPause;
    std::function<void(int id)> onResume;
    std::function<void(int id)> onStop;
    std::function<void(int id)> onDestroy;
    std::function<void(int vol)> onVolume;
    std::function<void(int id, int vol)> onSetVolume;
    std::function<void(int vol, bool isStreaming)> onStreamVolume;
    std::function<void(bool isStreaming)> onStopAll;
    std::function<void(const std::string& name)> onPlayAmbient;
    std::function<void()> onStopAmbient;
    std::function<void()> onReimportRequest;
};

class AndroidAudioSink final : public native::IAudioSink {
public:
    explicit AndroidAudioSink(const AudioCallbacks& cbs) : cbs_(cbs) {}
    void playBgm(const std::string& filename, bool loop) override {
        if (filename.empty()) { stopBgm(); return; }
        // onSoundCreate replaces the previous slot. Keep it for adjacent maps
        // using the same track so Android can reuse the live MediaPlayer.
        if (filename != bgmName_ && cbs_.onCreate) {
            cbs_.onCreate(1, filename, true);
            bgmName_ = filename;
        }
        if (cbs_.onPlay) cbs_.onPlay(1, loop ? -1 : 1);
    }
    void stopBgm() override {
        if (cbs_.onStop) cbs_.onStop(1);
        bgmName_.clear();
    }
    void playAmbient(const std::string& filename, bool /*loop*/) override {
        if (cbs_.onPlayAmbient) cbs_.onPlayAmbient(filename);
    }
    void stopAmbient() override {
        if (cbs_.onStopAmbient) cbs_.onStopAmbient();
    }
    void playSfx(const std::string& filename) override {
        auto it = sfxIds_.find(filename);
        int id = 0;
        if (it != sfxIds_.end()) {
            id = it->second;
        } else {
            id = nextSfx_++;
            if (nextSfx_ > 73) nextSfx_ = 10;
            sfxIds_[filename] = id;
            if (cbs_.onCreate) cbs_.onCreate(id, filename, false);
        }
        if (cbs_.onPlay) cbs_.onPlay(id, 1);
    }
    void setVolume(int bgmVol, int sfxVol) override {
        if (cbs_.onStreamVolume) cbs_.onStreamVolume(bgmVol, true);
        if (cbs_.onStreamVolume) cbs_.onStreamVolume(sfxVol, false);
    }

private:
    const AudioCallbacks& cbs_;
    std::string bgmName_;
    int nextSfx_ = 10;
    std::unordered_map<std::string, int> sfxIds_;
};

class AndroidEngine {
public:
    bool init(const std::string& hleDir, const std::string& resDir, const std::string& saveDir,
              const AudioCallbacks& audioCbs, std::string* err = nullptr);

    void onSurfaceCreated();
    void onSurfaceChanged(int w, int h, int safeL, int safeT, int safeR, int safeB, float density = 2.0f);
    void onContextLost();
    int onDrawFrame(int targetFps, int savedScale);

    void onTouch(int pointerId, int action, float x, float y);
    void onKey(int androidKeyCode, bool down);
    void onAnalog(float lx, float ly);

    void onPause();
    void onResume();
    void shutdown();

private:
    std::mutex mtx_;
    bool initialized_ = false;
    bool paused_ = false;

    std::string resDir_;
    std::string saveDir_;
    AudioCallbacks audioCbs_;
    std::unique_ptr<AndroidAudioSink> audioSink_;
    native::GameApp app_;
    Gpu2dRenderer uiRenderer_;
    GpuUiAssets uiAssets_;
    AndroidHud hud_;
    std::unique_ptr<AndroidRender2D> render2d_;

    int screenW_ = 1280, screenH_ = 720;
    int safeL_ = 0, safeT_ = 0, safeR_ = 0, safeB_ = 0;
    float density_ = 2.0f;
    int markerMap_ = -1;
    double nextMarkersMs_ = 0;
    unsigned saveRevision_ = 0;
    double quickDeadlineMs_ = 0;
    int pendingQuickSlot_ = -1;
    bool pendingLoad_ = false;
    std::array<bool, 4> slotExists_{};
    std::array<native::SaveSlotSummary, 4> saveSummaries_{};
    std::string toastText_;
    float toastTimer_ = 0.0f;

    float dpadX_ = 0.0f, dpadY_ = 0.0f;
    float analogX_ = 0.0f, analogY_ = 0.0f;
    bool atkQueued_ = false;
    bool interactQueued_ = false;
    bool btnAHeld_ = false;
    bool backQueued_ = false;
    bool pauseActionXQueued_ = false;
    bool menuQueued_ = false;
    bool prevTabQueued_ = false;
    bool autoBattleQueued_ = false;
    bool cyclePartyQueued_ = false;
    std::array<bool, 6> slotQueued_{};
    bool pageQueued_ = false;

    FrameClock frameClock_;
    double sampleStartMs_ = 0;
    int frames_ = 0, renderFps_ = 0;
    void refreshSaveSlots();
    void syncViewportTransform();
    void showToast(const std::string& msg, float sec = 1.8f);
    static double nowMs();
};

} // namespace inotia3::android
