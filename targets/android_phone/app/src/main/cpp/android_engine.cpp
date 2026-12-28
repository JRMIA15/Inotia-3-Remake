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

void AndroidEngine::showToast(const std::string& msg, float sec) {
    toastText_ = msg;
    toastTimer_ = sec;
}

void AndroidEngine::refreshSaveSlots() {
    hud_.cancelDelete();
    saveRevision_ = app_.saveRevision();
    pendingQuickSlot_ = -1;
    for (int i = 0; i < 4; ++i) {
        slotExists_[static_cast<size_t>(i)] = app_.slotExists(i);
        auto& sm=saveSummaries_[i];
        sm=app_.saveSlotSummary(i);
        if(sm.exists) hud_.setTome(i,app_.database().className(sm.heroClassId),
                                  app_.database().mapName(static_cast<uint16_t>(sm.mapId)));
    }
}

void AndroidEngine::syncViewportTransform() {
    hud_.setScreenMetrics(screenW_, screenH_, safeL_, safeT_, safeR_, safeB_, density_);
    const int lw = hud_.logicalW();
    const int lh = hud_.logicalH();
    const auto& vp = hud_.gameViewport();
    app_.setViewport({lw, lh, false, false, hud_.isPhysicalGamepadActive(),
                      float(vp.w) / lw, float(vp.h) / lh});
    if (render2d_) {
        const float logicalPerX = static_cast<float>(lw) / std::max(1, vp.w);
        const float logicalPerY = static_cast<float>(lh) / std::max(1, vp.h);
        app_.setDialogTopInset((hud_.dialogControlsBottom() - vp.y) * logicalPerY);
        app_.setNoticeBounds(std::max(0.0f, (hud_.noticeLeft() - vp.x) * logicalPerX),
                             std::min(static_cast<float>(lw), (hud_.noticeRight() - vp.x) * logicalPerX),
                             (hud_.dialogControlsBottom() - vp.y) * logicalPerY);
        render2d_->setTransform(static_cast<float>(vp.x), static_cast<float>(vp.y),
                                static_cast<float>(vp.w) / static_cast<float>(std::max(1, lw)),
                                static_cast<float>(vp.h) / static_cast<float>(std::max(1, lh)));
    }
}

bool AndroidEngine::init(const std::string&, const std::string& resDir, const std::string& saveDir,
                         const AudioCallbacks& audioCbs, std::string* err) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (initialized_) return true;

    resDir_ = resDir;
    saveDir_ = saveDir;
    audioCbs_ = audioCbs;
    audioSink_ = std::make_unique<AndroidAudioSink>(audioCbs_);

    hud_.setScreenMetrics(screenW_, screenH_, safeL_, safeT_, safeR_, safeB_);
    // Consistent comfortable Android zoom (248px world height across all maps & interiors).
    app_.setWorldViewHeight(248.0f);
    app_.enablePhoneUI();
    if (!app_.init(resDir_, saveDir_, {hud_.logicalW(), hud_.logicalH(), false}, audioSink_.get())) {
        if (err) *err = "Failed to initialize native GameApp from " + resDir_;
        return false;
    }

    hud_.setOpacityPercent(app_.hudOpacity());
    render2d_ = std::make_unique<AndroidRender2D>(uiRenderer_);
    uiAssets_.init(resDir_,app_.sprites());
    refreshSaveSlots();
    syncViewportTransform();
    initialized_ = true;
    frameClock_.reset(nowMs());
    sampleStartMs_ = 0;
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

void AndroidEngine::onSurfaceChanged(int w, int h, int safeL, int safeT, int safeR, int safeB, float density) {
    std::lock_guard<std::mutex> lock(mtx_);
    screenW_ = std::max(1, w);
    screenH_ = std::max(1, h);
    safeL_ = safeL;
    safeT_ = safeT;
    safeR_ = safeR;
    safeB_ = safeB;
    density_ = std::clamp(density, 1.0f, 5.0f);
    syncViewportTransform();
}

void AndroidEngine::onContextLost() {
    std::lock_guard<std::mutex> lock(mtx_);
    uiRenderer_.onContextLost();
    if (render2d_) render2d_->onContextLost();
    app_.onRenderContextLost(nullptr);
    uiAssets_.onContextLost();
}

int AndroidEngine::onDrawFrame(int targetFps,int savedScale) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || paused_) return 0;
    if (!app_.phonePixelScale()) app_.setPhonePixelScale(savedScale==4 ? 4 : 5);

    const double now = nowMs();
    hud_.expireDelete(now);
    const float dt = frameClock_.tick(now);
    if (toastTimer_ > 0.0f) {
        toastTimer_ = std::max(0.0f, toastTimer_ - dt);
        if (toastTimer_ <= 0.0f) toastText_.clear();
    }

    native::InputSnapshot in{};
    if (hud_.joyActive()) {
        in.moveX = hud_.joyX();
        in.moveY = hud_.joyY();
    } else if (std::abs(analogX_) > 0.2f || std::abs(analogY_) > 0.2f) {
        in.moveX = analogX_;
        in.moveY = analogY_;
    } else {
        in.moveX = dpadX_;
        in.moveY = dpadY_;
    }
    in.attack = atkQueued_ || hud_.isAttackHeld() || btnAHeld_; atkQueued_ = false;
    in.interact = interactQueued_; interactQueued_ = false;
    in.back = backQueued_; backQueued_ = false;
    in.pauseActionX = pauseActionXQueued_; pauseActionXQueued_ = false;
    in.menu = menuQueued_; menuQueued_ = false;
    in.prevTab = prevTabQueued_; prevTabQueued_ = false;
    in.autoBattleToggle = autoBattleQueued_; autoBattleQueued_ = false;
    in.cycleParty = cyclePartyQueued_; cyclePartyQueued_ = false;
    in.pageToggle = pageQueued_; pageQueued_ = false;
    in.castSlot = slotQueued_; slotQueued_.fill(false);

    if (hud_.modal() == AndroidModal::None) {
        if (app_.mode() != native::AppMode::Gameplay && hud_.joyActive()) {
            hud_.resetPointers();
        }
        const float simDt = std::min(0.1f, dt * static_cast<float>(app_.gameSpeed()));
        app_.tick(simDt, in, dt);
    }

    if (saveRevision_ != app_.saveRevision()) refreshSaveSlots();
    const int requested = app_.consumeDisplayCycleRequest() ? (targetFps == 120 ? 60 : 120) : 0;
    if (requested || !sampleStartMs_) {
        frames_ = renderFps_ = 0;
        sampleStartMs_ = now;
    } else {
        ++frames_;
        if (now - sampleStartMs_ >= 1000.) {
            renderFps_ = int(std::lround(frames_ * 1000. / (now - sampleStartMs_)));
            sampleStartMs_ = now;
            frames_ = 0;
        }
    }
    app_.setPhoneFrameRate(requested ? requested : targetFps, renderFps_);
    if (app_.consumePhoneSystemBack()) hud_.openSystem();
    if (app_.consumeSoundRequest()) hud_.openSound();
    if (app_.consumeHelpRequest()) {
        hud_.openHelp();
    }

    uiRenderer_.beginFrame(screenW_, screenH_);
    if (render2d_) app_.render(*render2d_);

    // No quest database scans on the 120 Hz hot path. The expanded map is
    // paused, so it needs a fresh snapshot only when opened.
    const bool refresh = app_.mode()==native::AppMode::Gameplay &&
        (app_.worldMap().mapId()!=markerMap_ || now>=nextMarkersMs_);
    auto snap = app_.exportHudSnapshot(refresh ? native::HudScope::Map : native::HudScope::Field);
    if (refresh) {
        markerMap_=snap.mapId;
        nextMarkersMs_=now+500.;
        hud_.setMarkers(markerMap_,std::move(snap.markers));
    }
    if (snap.mode == native::AppMode::Gameplay) {
        uiAssets_.prepareMinimap(app_.worldMap().data(), snap.mapId);
    }
    hud_.setCheckpointSlot(app_.checkpointSlot());
    hud_.setSoundLevels(app_.bgmVolume(), app_.sfxVolume());
    hud_.setAttackStyle(app_.phoneAttackStyle());
    hud_.render(uiRenderer_, uiAssets_, app_.worldMap().data(), snap, saveSummaries_,
                app_.gameSpeed(), app_.selectedSaveSlot(), slotExists_,
                toastText_);

    uiRenderer_.endFrame();
    // Single settings change per frame, with FPS taking priority.
    if (!requested && savedScale!=app_.phonePixelScale()) return app_.phonePixelScale();
    return requested;
}

void AndroidEngine::onTouch(int pointerId, int action, float x, float y) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || paused_) return;
    if (action == 3) {
        hud_.setOpacityPercent(app_.hudOpacity());
        app_.handleScreenTouch(0,0,3);
        app_.commitSoundLevels();
        pendingQuickSlot_ = -1;
        hud_.cancelDelete();
        hud_.resetPointers();
        return;
    }

    // Pointer motion/release only needs the current mode, not an inventory or quest scan.
    native::HudSnapshot snap;
    if (action == 0) {
        snap = app_.exportHudSnapshot(native::HudScope::Touch);
    } else {
        snap.mode = app_.mode();
    }
    if (saveRevision_ != app_.saveRevision()) refreshSaveSlots();
    hud_.expireDelete(nowMs());
    const auto previousModal=hud_.modal();
    const bool wasGamepad = hud_.isPhysicalGamepadActive();
    const AndroidHudAction act = hud_.handleTouch(pointerId, action, x, y, snap, app_.selectedSaveSlot(), slotExists_);
    if (wasGamepad != hud_.isPhysicalGamepadActive()) {
        syncViewportTransform();
    }

    if(previousModal!=AndroidModal::Map && hud_.modal()==AndroidModal::Map) nextMarkersMs_=0;
    if(previousModal!=AndroidModal::System && hud_.modal()==AndroidModal::System)
        refreshSaveSlots();
    if (act.passTouchToGame) {
        app_.handleScreenTouch(act.gameLogicalX, act.gameLogicalY, act.gameTouchAction);
        if (app_.consumePhoneSystemBack()) hud_.openSystem();
        if (app_.consumeSoundRequest()) hud_.openSound();
    }
    if (action == 0 && hud_.modal() == AndroidModal::None) pendingQuickSlot_ = -1;
    if (act.interactPressed) interactQueued_=true;
    if (act.attackPressed) atkQueued_ = true;
    if (act.menuPressed) {
        if (app_.mode() == native::AppMode::PauseMenu) app_.setMode(native::AppMode::Gameplay);
        else if (app_.mode() == native::AppMode::Gameplay) app_.setMode(native::AppMode::PauseMenu);
    }
    if (act.openSettings || act.returnTitle) app_.openPhoneSystem(act.returnTitle);
    if (act.cycleAttack) app_.cyclePhoneAttack();
    if (act.setOpacityPct>=0) app_.setHudOpacity(act.setOpacityPct);
    if (act.soundChannel >= 0) {
        app_.setSoundLevels(act.soundChannel == 0 ? act.soundLevel : app_.bgmVolume(),
                            act.soundChannel == 1 ? act.soundLevel : app_.sfxVolume());
        if (action == 2) {
            app_.commitSoundLevels();
            if (act.soundChannel == 1) app_.playSfxById(1);
        }
    }
    if (previousModal == AndroidModal::Sound && hud_.modal() != previousModal)
        app_.commitSoundLevels();
    if (act.toggleAutoBattle) {
        app_.setAutoBattleEnabled(!app_.autoBattleEnabled());
        showToast(app_.autoBattleEnabled() ? "Auto-Battle: ON" : "Auto-Battle: OFF");
    }
    if (act.openWorldMap) app_.openWorldMap();
    if (act.togglePage) pageQueued_ = true;
    if (act.switchParty >= 0 && !app_.switchPartyMember(act.switchParty)) showToast("Cannot lead: member fallen");
    if (act.castSlot >= 0 && act.castSlot < 6) slotQueued_[static_cast<size_t>(act.castSlot)] = true;
    if (act.skipCutscene) app_.skipCutscene();
    if (act.selectSlot >= 0) app_.selectSaveSlot(act.selectSlot);
    if (action == 0) {
        const bool load = act.loadSlot >= 0;
        const int slot = load ? act.loadSlot : act.saveSlot;
        const bool confirmed = slot == pendingQuickSlot_ && load == pendingLoad_ && nowMs() < quickDeadlineMs_;
        pendingQuickSlot_ = -1;
        if (slot >= 0 && !confirmed && app_.slotExists(slot)) {
            quickDeadlineMs_ = nowMs() + 3000.0;
            pendingQuickSlot_ = slot;
            pendingLoad_ = load;
            showToast((load ? "Tap Load again: " : "Tap Save again to overwrite: ") +
                      (slot == 3 ? std::string("AUTO") : ("Slot " + std::to_string(slot + 1))), 3.0f);
            return;
        }
    }
    if (act.saveSlot >= 0) {
        const bool ok = app_.saveSlot(act.saveSlot);
        refreshSaveSlots();
        showToast(app_.legacyExportFailed() ? "Saved locally. Legacy export failed" : ok ? ("Saved Slot " + std::to_string(act.saveSlot + 1)) : "Save failed");
    }
    if (act.loadSlot >= 0) {
        const bool ok = app_.loadSlot(act.loadSlot);
        if (ok) {
            refreshSaveSlots();
            nextMarkersMs_=0;
            hud_.closeModal();
        }
        const std::string slotName = act.loadSlot == 3 ? "AUTO" : ("Slot " + std::to_string(act.loadSlot + 1));
        showToast(ok ? ("Loaded " + slotName) : "Load failed");
    }
    if (act.deleteSlot >= 0) {
        const bool ok = app_.deleteSlot(act.deleteSlot);
        refreshSaveSlots();
        const std::string slotName = act.deleteSlot == 3 ? "AUTO" : ("Slot " + std::to_string(act.deleteSlot + 1));
        showToast(ok ? ("Deleted " + slotName) : "Delete failed");
    }
    if (act.cycleLanguage) {
        const int nextLang = (app_.languageId() + 1) % 2;
        app_.setLanguage(nextLang);
        refreshSaveSlots();
        showToast(nextLang == 0 ? "Language: English" : "Language: Francais");
    }
    if (act.reimportAssets && audioCbs_.onReimportRequest) {
        audioCbs_.onReimportRequest();
    }
}

void AndroidEngine::onKey(int keyCode, bool down) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || paused_) return;
    const bool wasGamepad = hud_.isPhysicalGamepadActive();
    if (keyCode != 4) hud_.setPhysicalGamepadActive(true);
    if (wasGamepad != hud_.isPhysicalGamepadActive()) {
        syncViewportTransform();
    }

    if (down) {
        pendingQuickSlot_ = -1;
        hud_.cancelDelete();
    }

    if (down && hud_.modal() == AndroidModal::Sound) {
        if (keyCode == 4 || keyCode == 97) {
            app_.commitSoundLevels();
            hud_.closeModal();
        } else if (keyCode == 19 || keyCode == 20) {
            hud_.selectSoundChannel(keyCode == 19 ? 0 : 1);
        } else if (keyCode == 21 || keyCode == 22) {
            const int change = keyCode == 21 ? -5 : 5;
            const bool music = hud_.soundChannel() == 0;
            app_.setSoundLevels(app_.bgmVolume() + (music ? change : 0),
                                app_.sfxVolume() + (music ? 0 : change));
            if (!music) app_.playSfxById(1);
        }
        return;
    }

    if (down && hud_.modal()==AndroidModal::System && (keyCode==21 || keyCode==22)) {
        hud_.setOpacityPercent(hud_.opacityPercent()+(keyCode==21?-5:5));
        app_.setHudOpacity(hud_.opacityPercent());
        return;
    }

    // Held D-Pad directions
    if (keyCode == 19) { dpadY_ = down ? -1.0f : (dpadY_ < 0.0f ? 0.0f : dpadY_); return; }
    if (keyCode == 20) { dpadY_ = down ? 1.0f : (dpadY_ > 0.0f ? 0.0f : dpadY_); return; }
    if (keyCode == 21) { dpadX_ = down ? -1.0f : (dpadX_ < 0.0f ? 0.0f : dpadX_); return; }
    if (keyCode == 22) { dpadX_ = down ? 1.0f : (dpadX_ > 0.0f ? 0.0f : dpadX_); return; }

    if (!down) {
        if (keyCode == 96) btnAHeld_ = false;
        return;
    }
    switch (keyCode) {
        case 96: btnAHeld_ = true; atkQueued_ = true; break; // A
        case 97:                                    // B: Back
            if (hud_.modal() != AndroidModal::None) hud_.closeModal();
            else if (app_.mode()==native::AppMode::Gameplay) interactQueued_=true;
            else backQueued_ = true;
            break;
        case 4:                                     // Android BACK
            if (hud_.modal() != AndroidModal::None) hud_.closeModal();
            else if (app_.mode() == native::AppMode::Gameplay) app_.setMode(native::AppMode::PauseMenu);
            else backQueued_ = true;
            break;
        case 99:                                    // X
            if (app_.mode() == native::AppMode::PauseMenu) pauseActionXQueued_ = true;
            else slotQueued_[0] = true;
            break;
        case 100:                                   // Y
            if (app_.mode() == native::AppMode::PauseMenu && app_.pauseTab() == 3) app_.openPartyReserve();
            else slotQueued_[1] = true;
            break;
        case 102: prevTabQueued_ = true; break;     // L1
        case 103: pageQueued_ = true; break;        // R1
        case 104: cyclePartyQueued_ = true; break;  // L2
        case 105: slotQueued_[5] = true; break;     // R2
        case 108: menuQueued_ = true; break;        // START
        case 109: autoBattleQueued_ = true; break;  // SELECT
        default: break;
    }
}

void AndroidEngine::onAnalog(float lx, float ly) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_ || paused_) return;
    if (std::abs(lx) > 0.2f || std::abs(ly) > 0.2f) {
        const bool wasGamepad = hud_.isPhysicalGamepadActive();
        hud_.setPhysicalGamepadActive(true);
        if (wasGamepad != hud_.isPhysicalGamepadActive()) {
            syncViewportTransform();
        }
        analogX_ = lx;
        analogY_ = ly;
    } else {
        analogX_ = 0.0f;
        analogY_ = 0.0f;
    }
}

void AndroidEngine::onPause() {
    std::lock_guard<std::mutex> lock(mtx_);
    app_.handleScreenTouch(0,0,3);
    hud_.setOpacityPercent(app_.hudOpacity());
    app_.commitSoundLevels();
    paused_ = true;
    pendingQuickSlot_ = -1;
    hud_.cancelDelete();
    hud_.resetPointers();
    dpadX_ = dpadY_ = analogX_ = analogY_ = 0.0f;
    btnAHeld_ = false;
    pauseActionXQueued_ = autoBattleQueued_ = cyclePartyQueued_ = false;
    slotQueued_.fill(false);
    interactQueued_ = atkQueued_ = backQueued_ = menuQueued_ = pageQueued_ = prevTabQueued_ = false;
}

void AndroidEngine::onResume() {
    std::lock_guard<std::mutex> lock(mtx_);
    paused_ = false;
    frameClock_.reset(nowMs());
    sampleStartMs_ = 0;
}

void AndroidEngine::shutdown() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!initialized_) return;
    app_.commitSoundLevels();
    uiRenderer_.onContextLost();
    if (render2d_) render2d_->onContextLost();
    app_.onRenderContextLost(nullptr);
    uiAssets_.onContextLost();
    initialized_ = false;
}

} // namespace inotia3::android
