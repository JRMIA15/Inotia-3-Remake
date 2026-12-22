#pragma once

#include "android_render2d.hpp"
#include "game_app.hpp"
#include "gpu_2d_renderer.hpp"
#include "gpu_ui_assets.hpp"

#include <array>
#include <functional>
#include <mutex>
#include <string>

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
    std::function<void()> onReimportRequest;
};

class AndroidAudioSink final : public native::IAudioSink {
public:
    explicit AndroidAudioSink(const AudioCallbacks& cbs) : cbs_(cbs) {}
    void playBgm(const std::string& filename, bool loop) override {
        if (cbs_.onDestroy && bgmCreated_) cbs_.onDestroy(1);
        if (cbs_.onCreate) cbs_.onCreate(1, filename, true);
        if (cbs_.onPlay) cbs_.onPlay(1, loop ? -1 : 1);
        bgmCreated_ = true;
    }
    void stopBgm() override { if (cbs_.onStop) cbs_.onStop(1); }
    void playSfx(const std::string& filename) override {
        int id = nextSfx_++;
        if (nextSfx_ > 200) nextSfx_ = 10;
        if (cbs_.onCreate) cbs_.onCreate(id, filename, false);
        if (cbs_.onPlay) cbs_.onPlay(id, 1);
    }
    void setVolume(int bgmVol, int sfxVol) override {
        if (cbs_.onStreamVolume) cbs_.onStreamVolume(bgmVol, true);
        if (cbs_.onStreamVolume) cbs_.onStreamVolume(sfxVol, false);
    }

private:
    const AudioCallbacks& cbs_;
    bool bgmCreated_ = false;
    int nextSfx_ = 10;
};

class AndroidEngine {
public:
    bool init(const std::string& hleDir, const std::string& resDir, const std::string& saveDir,
              const AudioCallbacks& audioCbs, std::string* err = nullptr);

    void onSurfaceCreated();
    void onSurfaceChanged(int w, int h, int safeL, int safeT, int safeR, int safeB);
    void onContextLost();
    void onDrawFrame();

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
    std::unique_ptr<AndroidRender2D> render2d_;

    int screenW_ = 1280, screenH_ = 720;
    int safeL_ = 0, safeT_ = 0, safeR_ = 0, safeB_ = 0;
    bool menuOpen_ = false;
    std::string toastText_;
    float toastTimer_ = 0.0f;

    int joyPointerId_ = -1;
    float joyX_ = 0.0f, joyY_ = 0.0f;
    float joyCx_ = 140.0f, joyCy_ = 580.0f, joyR_ = 90.0f;
    bool atkQueued_ = false;
    bool backQueued_ = false;
    std::array<bool, 6> slotQueued_{};
    bool pageQueued_ = false;

    double lastFrameMs_ = 0.0;
    static double nowMs();
};

} // namespace inotia3::android
