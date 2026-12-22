#include "android_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace inotia3::android {

double AndroidEngine::nowMs() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
}

bool AndroidEngine::init(const std::string&, const std::string& resDir, const std::string& saveDir,
                         const AudioCallbacks& audioCbs, std::string* err) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (initialized_) return true;

    resDir_ = resDir;
    saveDir_ = saveDir;
    audioCbs_ = audioCbs;
    audioSink_ = std::make_unique<AndroidAudioSink>(audioCbs_);

    int logicalH = 320;
    int logicalW = std::max(480, static_cast<int>(std::lround(320.0 * screenW_ / std::max(1, screenH_))));
    if (!app_.init(resDir_, saveDir_, {logicalW, logicalH, false}, audioSink_.get())) {
        if (err) *err = "Failed to initialize native GameApp from " + resDir_;
        return false;
    }

    render2d_ = std::make_unique<AndroidRender2D>(uiRenderer_);
    uiAssets_.init(resDir_);
    initialized_ = true;
    lastFrameMs_ = nowMs();
    return true;
}

void AndroidEngine::onSurfaceCreated() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_) return;
    uiRenderer_.onContextLost();
    if (render2d_) render2d_->onContextLost();
    app_.onRenderContextLost(nullptr);
    uiAssets_.onContextLost();
    uiRenderer_.init();
    uiAssets_.uploadToGpu();
}

void AndroidEngine::onSurfaceChanged(int w, int h, int safeL, int safeT, int safeR, int safeB) {
    std::lock_guard<std::mutex> lock(mtx_);
    screenW_ = std::max(1, w);
    screenH_ = std::max(1, h);
    safeL_ = safeL; safeT_ = safeT; safeR_ = safeR; safeB_ = safeB;

    int logicalH = 320;
    int logicalW = std::max(480, static_cast<int>(std::lround(320.0 * screenW_ / static_cast<double>(screenH_))));
    app_.setViewport({logicalW, logicalH, false});
    if (render2d_) {
        render2d_->setScale(static_cast<float>(screenW_) / logicalW, static_cast<float>(screenH_) / logicalH);
    }

    joyR_ = std::clamp(screenH_ * 0.145f, 64.0f, 130.0f);
    joyCx_ = static_cast<float>(safeL_) + joyR_ + 28.0f;
    joyCy_ = static_cast<float>(screenH_ - safeB_) - joyR_ - 24.0f;
}

void AndroidEngine::onContextLost() {
    std::lock_guard<std::mutex> lock(mtx_);
    uiRenderer_.onContextLost();
    if (render2d_) render2d_->onContextLost();
    app_.onRenderContextLost(nullptr);
    uiAssets_.onContextLost();
}

void AndroidEngine::onDrawFrame() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || paused_) return;

    double now = nowMs();
    float dt = static_cast<float>(std::clamp((now - lastFrameMs_) / 1000.0, 0.0, 0.05));
    lastFrameMs_ = now;
    if (toastTimer_ > 0.0f) toastTimer_ = std::max(0.0f, toastTimer_ - dt);

    native::InputSnapshot in;
    in.moveX = joyX_;
    in.moveY = joyY_;
    in.attack = atkQueued_; atkQueued_ = false;
    in.back = backQueued_; backQueued_ = false;
    in.pageToggle = pageQueued_; pageQueued_ = false;
    in.castSlot = slotQueued_; slotQueued_.fill(false);

    if (!menuOpen_) app_.tick(dt, in);

    uiRenderer_.beginFrame(screenW_, screenH_);
    if (render2d_) app_.render(*render2d_);

    // Carnia Forged-Iron HUD with authentic icons, portrait, live minimap & quick menu
    if (app_.mode() == native::AppMode::Gameplay) {
        auto snap = app_.exportHudSnapshot();
        const auto& hero = snap.party[0];
        float px = static_cast<float>(safeL_) + 14.0f;
        float py = static_cast<float>(safeT_) + 14.0f;

        // Top-left Party Card
        uiRenderer_.drawBevelPanel(px, py, 320.0f, 82.0f, {33, 28, 24, 220}, {229, 169, 60, 230}, 2.0f);
        uiAssets_.drawMiniPortrait(uiRenderer_, hero.portraitIdx, true, px + 8.0f, py + 8.0f, 58.0f, 66.0f);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "Lv.%d %s", hero.level, hero.name.c_str());
        uiRenderer_.drawText(px + 76.0f, py + 10.0f, 2, buf, {245, 236, 216, 255});
        float hpF = hero.maxHp > 0 ? std::clamp(static_cast<float>(hero.hp) / hero.maxHp, 0.0f, 1.0f) : 0.0f;
        float mpF = hero.maxMp > 0 ? std::clamp(static_cast<float>(hero.mp) / hero.maxMp, 0.0f, 1.0f) : 0.0f;
        uiRenderer_.drawRect(px + 76.0f, py + 34.0f, 228.0f, 12.0f, {20, 17, 15, 220});
        uiRenderer_.drawRect(px + 76.0f, py + 34.0f, 228.0f * hpF, 12.0f, {205, 62, 52, 255});
        uiRenderer_.drawRect(px + 76.0f, py + 50.0f, 228.0f, 10.0f, {20, 17, 15, 220});
        uiRenderer_.drawRect(px + 76.0f, py + 50.0f, 228.0f * mpF, 10.0f, {56, 122, 220, 255});
        std::snprintf(buf, sizeof(buf), "G:%d", snap.gold);
        uiRenderer_.drawText(px + 76.0f, py + 63.0f, 1, buf, {229, 169, 60, 255});

        // Top-right Live Minimap + MENU button
        float mmW = 112.0f, mmH = 78.0f;
        float mmX = static_cast<float>(screenW_ - safeR_) - mmW - 14.0f;
        float mmY = py;
        uiRenderer_.drawBevelPanel(mmX, mmY, mmW, mmH, {20, 17, 15, 210}, {148, 131, 107, 220}, 2.0f);
        uiAssets_.drawMinimapTerrain(uiRenderer_, app_.worldMap().data(), mmX + 4.0f, mmY + 4.0f, mmW - 8.0f, mmH - 8.0f);
        if (snap.mapWidth > 0 && snap.mapHeight > 0) {
            float dotX = mmX + 4.0f + (static_cast<float>(hero.worldX) / (snap.mapWidth * 16.0f)) * (mmW - 8.0f);
            float dotY = mmY + 4.0f + (static_cast<float>(hero.worldY) / (snap.mapHeight * 16.0f)) * (mmH - 8.0f);
            uiRenderer_.drawCircle(dotX, dotY, 4.0f, {229, 169, 60, 255}, 12);
        }
        float menuX = mmX - 88.0f;
        uiRenderer_.drawBevelPanel(menuX, py, 78.0f, 44.0f, {45, 38, 32, 220}, {229, 169, 60, 220}, 2.0f);
        uiRenderer_.drawTextCentered(menuX + 39.0f, py + 15.0f, 2, "MENU", {245, 236, 216, 255});

        // Virtual Joystick (bottom-left)
        uiRenderer_.drawCircle(joyCx_, joyCy_, joyR_, {20, 17, 15, 110}, 28);
        uiRenderer_.drawRing(joyCx_, joyCy_, joyR_ - 4.0f, joyR_, {148, 131, 107, 180}, 28);
        uiRenderer_.drawCircle(joyCx_ + joyX_ * joyR_ * 0.5f, joyCy_ + joyY_ * joyR_ * 0.5f,
                               joyR_ * 0.36f, {229, 169, 60, 200}, 20);

        // Bottom-right ATK button + all 6 quick slots (3x2) + PG switch
        float atkX = static_cast<float>(screenW_ - safeR_) - 92.0f;
        float atkY = static_cast<float>(screenH_ - safeB_) - 92.0f;
        uiRenderer_.drawCircle(atkX, atkY, 64.0f, {229, 169, 60, 200}, 24);
        uiRenderer_.drawTextCentered(atkX, atkY - 8.0f, 2, "ATK", {20, 17, 15, 255});

        float slotSz = 58.0f;
        float slotGap = 8.0f;
        float baseSX = atkX - 64.0f - 16.0f - slotSz;
        float baseSY = static_cast<float>(screenH_ - safeB_) - slotSz - 24.0f;
        for (int i = 0; i < 6; ++i) {
            float sx = baseSX - (i % 3) * (slotSz + slotGap);
            float sy = baseSY - (i / 3) * (slotSz + slotGap);
            uiRenderer_.drawBevelPanel(sx, sy, slotSz, slotSz, {33, 28, 24, 215},
                                       snap.slots[i].occupied ? Color4{229, 169, 60, 230} : Color4{148, 131, 107, 180}, 2.0f);
            if (snap.slots[i].occupied) {
                bool dim = snap.slots[i].cooldownSec > 0.0f;
                if (snap.slots[i].kind == 1) {
                    uiAssets_.drawSkillIcon(uiRenderer_, snap.slots[i].iconAtlasIdx, sx + 5.0f, sy + 5.0f, slotSz - 10.0f, slotSz - 10.0f, dim);
                } else if (snap.slots[i].kind == 2) {
                    uiAssets_.drawItemIcon(uiRenderer_, snap.slots[i].iconAtlasIdx, sx + 5.0f, sy + 5.0f, slotSz - 10.0f, slotSz - 10.0f, dim);
                }
            }
        }
        float pgX = atkX - 36.0f;
        float pgY = atkY - 124.0f;
        uiRenderer_.drawBevelPanel(pgX, pgY, 72.0f, 38.0f, {45, 38, 32, 220}, {148, 131, 107, 220}, 2.0f);
        uiRenderer_.drawTextCentered(pgX + 36.0f, pgY + 12.0f, 2, snap.shortcutPage == 0 ? "PG A" : "PG B", {245, 236, 216, 255});

        if (menuOpen_) {
            float dw = 420.0f, dh = 260.0f;
            float dx = (screenW_ - dw) * 0.5f;
            float dy = (screenH_ - dh) * 0.5f;
            uiRenderer_.drawRect(0.0f, 0.0f, static_cast<float>(screenW_), static_cast<float>(screenH_), {0, 0, 0, 140});
            uiRenderer_.drawBevelPanel(dx, dy, dw, dh, {33, 28, 24, 245}, {229, 169, 60, 255}, 3.0f);
            uiRenderer_.drawTextCentered(dx + dw * 0.5f, dy + 18.0f, 2, snap.mapName, {229, 169, 60, 255});
            std::snprintf(buf, sizeof(buf), "Bag: %zu  Quests: %zu", snap.bagItems.size(), snap.quests.size());
            uiRenderer_.drawTextCentered(dx + dw * 0.5f, dy + 54.0f, 2, buf, {245, 236, 216, 255});
            if (!snap.quests.empty()) {
                uiRenderer_.drawTextCentered(dx + dw * 0.5f, dy + 84.0f, 1, snap.quests[0].title.substr(0, 36), {180, 220, 170, 255});
            }
            uiRenderer_.drawBevelPanel(dx + 24.0f, dy + 126.0f, 178.0f, 54.0f, {45, 38, 32, 240}, {229, 169, 60, 240}, 2.0f);
            uiRenderer_.drawTextCentered(dx + 113.0f, dy + 146.0f, 2, "SAVE S1", {245, 236, 216, 255});
            uiRenderer_.drawBevelPanel(dx + 218.0f, dy + 126.0f, 178.0f, 54.0f, {45, 38, 32, 240}, {148, 131, 107, 240}, 2.0f);
            uiRenderer_.drawTextCentered(dx + 307.0f, dy + 146.0f, 2, "LOAD S1", {245, 236, 216, 255});
            uiRenderer_.drawBevelPanel(dx + 120.0f, dy + 194.0f, 180.0f, 48.0f, {60, 42, 34, 240}, {229, 169, 60, 240}, 2.0f);
            uiRenderer_.drawTextCentered(dx + 210.0f, dy + 210.0f, 2, "CLOSE", {245, 236, 216, 255});
        }
        if (toastTimer_ > 0.0f && !toastText_.empty()) {
            uiRenderer_.drawBevelPanel(screenW_ * 0.5f - 140.0f, static_cast<float>(safeT_) + 18.0f, 280.0f, 40.0f,
                                       {20, 17, 15, 230}, {110, 240, 130, 255}, 2.0f);
            uiRenderer_.drawTextCentered(screenW_ * 0.5f, static_cast<float>(safeT_) + 30.0f, 2, toastText_, {110, 240, 130, 255});
        }
    }

    uiRenderer_.endFrame();
}

void AndroidEngine::onTouch(int pointerId, int action, float x, float y) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_) return;
    if (app_.mode() == native::AppMode::Title && action == 0) {
        app_.setMode(native::AppMode::ClassSelect);
        return;
    }
    if (app_.mode() == native::AppMode::ClassSelect && action == 0) {
        if (x < screenW_ * 0.30f) app_.selectClass(app_.selectedClassId() - 1);
        else if (x > screenW_ * 0.70f) app_.selectClass(app_.selectedClassId() + 1);
        else atkQueued_ = true;
        return;
    }
    if (app_.mode() == native::AppMode::Cutscene && action == 0) {
        if (x > screenW_ * 0.75f && y < screenH_ * 0.25f) backQueued_ = true;
        else atkQueued_ = true;
        return;
    }

    if (menuOpen_ && action == 0) {
        float dw = 420.0f, dh = 260.0f;
        float dx = (screenW_ - dw) * 0.5f;
        float dy = (screenH_ - dh) * 0.5f;
        if (y >= dy + 126.0f && y <= dy + 180.0f) {
            if (x >= dx + 24.0f && x <= dx + 202.0f) {
                bool ok = app_.saveSlot(0);
                toastText_ = ok ? "SAVED SLOT 1" : "SAVE FAILED";
                toastTimer_ = 2.0f;
            } else if (x >= dx + 218.0f && x <= dx + 396.0f) {
                bool ok = app_.loadSlot(0);
                toastText_ = ok ? "LOADED SLOT 1" : "NO SAVE IN S1";
                toastTimer_ = 2.0f;
            }
            menuOpen_ = false;
        } else if (y >= dy + 194.0f && y <= dy + 242.0f && x >= dx + 120.0f && x <= dx + 300.0f) {
            menuOpen_ = false;
        }
        return;
    }

    if (action == 0) {
        float mmW = 112.0f;
        float mmX = static_cast<float>(screenW_ - safeR_) - mmW - 14.0f;
        float menuX = mmX - 88.0f;
        float py = static_cast<float>(safeT_) + 14.0f;
        if (x >= menuX && x <= menuX + 78.0f && y >= py && y <= py + 44.0f) {
            menuOpen_ = true;
            return;
        }
    }

    if (action == 0 && joyPointerId_ < 0 && x < screenW_ * 0.45f) {
        joyPointerId_ = pointerId;
    }
    if (pointerId == joyPointerId_) {
        if (action >= 2) {
            joyPointerId_ = -1;
            joyX_ = joyY_ = 0.0f;
        } else {
            float dx = x - joyCx_;
            float dy = y - joyCy_;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d > 8.0f) {
                float s = std::min(d, joyR_) / joyR_;
                joyX_ = (dx / d) * s;
                joyY_ = (dy / d) * s;
            } else {
                joyX_ = joyY_ = 0.0f;
            }
        }
        return;
    }
    if (action == 0 && x >= screenW_ * 0.50f) {
        float atkX = static_cast<float>(screenW_ - safeR_) - 92.0f;
        float atkY = static_cast<float>(screenH_ - safeB_) - 92.0f;
        float pgX = atkX - 36.0f, pgY = atkY - 124.0f;
        if (x >= pgX && x <= pgX + 72.0f && y >= pgY && y <= pgY + 38.0f) {
            pageQueued_ = true;
            return;
        }
        float slotSz = 58.0f, slotGap = 8.0f;
        float baseSX = atkX - 64.0f - 16.0f - slotSz;
        float baseSY = static_cast<float>(screenH_ - safeB_) - slotSz - 24.0f;
        for (int i = 0; i < 6; ++i) {
            float sx = baseSX - (i % 3) * (slotSz + slotGap);
            float sy = baseSY - (i / 3) * (slotSz + slotGap);
            if (x >= sx && x <= sx + slotSz && y >= sy && y <= sy + slotSz) {
                slotQueued_[i] = true;
                return;
            }
        }
        atkQueued_ = true;
    }
}

void AndroidEngine::onKey(int keyCode, bool down) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || !down) return;
    if (keyCode == 96) atkQueued_ = true;
    else if (keyCode == 99) slotQueued_[0] = true;
    else if (keyCode == 100) slotQueued_[1] = true;
    else if (keyCode == 103) pageQueued_ = true;
}

void AndroidEngine::onAnalog(float lx, float ly) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_) return;
    if (std::abs(lx) > 0.2f || std::abs(ly) > 0.2f) {
        joyX_ = lx; joyY_ = ly;
    } else if (joyPointerId_ < 0) {
        joyX_ = joyY_ = 0.0f;
    }
}

void AndroidEngine::onPause() {
    std::lock_guard<std::mutex> lock(mtx_);
    paused_ = true;
}

void AndroidEngine::onResume() {
    std::lock_guard<std::mutex> lock(mtx_);
    paused_ = false;
    lastFrameMs_ = nowMs();
}

void AndroidEngine::shutdown() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_) return;
    uiRenderer_.onContextLost();
    if (render2d_) render2d_->onContextLost();
    app_.onRenderContextLost(nullptr);
    uiAssets_.shutdown();
    initialized_ = false;
}

} // namespace inotia3::android
