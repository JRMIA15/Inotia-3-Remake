#include "audio_manager.hpp"
#include "bitmap_text.hpp"
#include "dual_screen.hpp"
#include "game_app.hpp"
#include "hud_bottom.hpp"
#include "input_rgds.hpp"
#include "native_hud_adapter.hpp"
#include "rgds_render2d.hpp"
#include "tile_renderer.hpp"
#include "ui_assets.hpp"

#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

namespace {

class SdlAudioSink final : public inotia3::native::IAudioSink {
public:
    explicit SdlAudioSink(inotia3::AudioManager& mgr) : mgr_(mgr) {}
    void playBgm(const std::string& filename, bool loop) override {
        if (filename.empty()) { stopBgm(); return; }
        if (currentBgm_ != filename) {
            mgr_.onSoundCreate(1, filename, true);
            currentBgm_ = filename;
        }
        mgr_.onSoundPlay(1, loop ? -1 : 0);
    }
    void stopBgm() override {
        mgr_.onSoundStop(1);
        currentBgm_.clear();
    }
    void playAmbient(const std::string& filename, bool loop = true) override {
        if (filename.empty()) { stopAmbient(); return; }
        if (currentAmb_ != filename) {
            mgr_.onSoundCreate(2, filename, false, true);
            currentAmb_ = filename;
        }
        mgr_.onSoundPlay(2, loop ? -1 : 0);
    }
    void stopAmbient() override {
        mgr_.onSoundStop(2);
        currentAmb_.clear();
    }
    void playSfx(const std::string& filename) override {
        if (filename.empty()) return;
        auto it = sfxSlots_.find(filename);
        int id = 0;
        if (it != sfxSlots_.end()) {
            id = it->second;
        } else {
            id = nextSfx_++;
            // Keep one stable slot per asset. The mixer bounds decoded data separately.
            mgr_.onSoundCreate(id, filename, false);
            sfxSlots_[filename] = id;
        }
        mgr_.onSoundPlay(id, 0);
    }
    void setVolume(int bgmVol, int sfxVol) override {
        mgr_.onSoundStreamVolume(bgmVol, true);
        mgr_.onSoundStreamVolume(sfxVol, false);
    }

private:
    inotia3::AudioManager& mgr_;
    std::string currentBgm_;
    std::string currentAmb_;
    int nextSfx_ = 10;
    std::unordered_map<std::string, int> sfxSlots_;
};

void loadBindings(const std::string& path, inotia3::ButtonSkillBindings& b) {
    std::ifstream ifs(path);
    if (!ifs) return;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.rfind("X=", 0) == 0) b.slotForX = std::clamp(std::atoi(line.c_str() + 2), 0, 5);
        else if (line.rfind("Y=", 0) == 0) b.slotForY = std::clamp(std::atoi(line.c_str() + 2), 0, 5);
        else if (line.rfind("L1=", 0) == 0 || line.rfind("R2=", 0) == 0) {
            b.slotForR2 = std::clamp(std::atoi(line.c_str() + 3), 0, 5);
        }
    }
}

void saveBindings(const std::string& path, const inotia3::ButtonSkillBindings& b) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream ofs(tmp);
        if (!ofs) return;
        ofs << "X=" << b.slotForX << "\n";
        ofs << "Y=" << b.slotForY << "\n";
        ofs << "L1=" << b.slotForR2 << "\n";
    }
    std::filesystem::rename(tmp, path, ec);
}

struct DisplayCfg {
    int viewportPreset = 0; // 0=NativeFull, 1=CloseZoom, 2=Classic32
    int scaleFilter = 0;    // 0=PixelCrisp, 1=SoftSmooth
    bool swapped = false;
    bool showFps = false;
};

DisplayCfg loadDisplayCfg(const std::string& path) {
    DisplayCfg cfg{};
    std::ifstream ifs(path);
    if (!ifs) return cfg;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.rfind("VIEWPORT=", 0) == 0) cfg.viewportPreset = std::clamp(std::atoi(line.c_str() + 9), 0, 2);
        else if (line.rfind("FILTER=", 0) == 0) cfg.scaleFilter = std::clamp(std::atoi(line.c_str() + 7), 0, 1);
        else if (line.rfind("SWAP=", 0) == 0) cfg.swapped = (std::atoi(line.c_str() + 5) != 0);
        else if (line.rfind("FPS=", 0) == 0) cfg.showFps = (std::atoi(line.c_str() + 4) != 0);
        else if (line.rfind("GFX=", 0) == 0) {
            const int legacy = std::atoi(line.c_str() + 4);
            if (legacy == 1) cfg.viewportPreset = 2;
            else if (legacy == 2) cfg.scaleFilter = 1;
        }
    }
    return cfg;
}

void saveDisplayCfg(const std::string& path, const DisplayCfg& cfg) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream ofs(tmp);
        if (!ofs) return;
        ofs << "VIEWPORT=" << std::clamp(cfg.viewportPreset, 0, 2) << "\n";
        ofs << "FILTER=" << std::clamp(cfg.scaleFilter, 0, 1) << "\n";
        ofs << "SWAP=" << (cfg.swapped ? 1 : 0) << "\n";
        ofs << "FPS=" << (cfg.showFps ? 1 : 0) << "\n";
    }
    std::filesystem::rename(tmp, path, ec);
}

void refreshSaveSlots(const inotia3::native::GameApp& app, std::array<bool, 4>& out) {
    for (int i = 0; i < 4; ++i) {
        out[static_cast<size_t>(i)] = app.slotExists(i);
    }
}

uint64_t computeBottomHudHash(inotia3::native::AppMode appMode,
                              int selectedClassId,
                              const inotia3::LivePartyState& p,
                              const inotia3::GameUiSnapshot& ui,
                              const inotia3::ButtonSkillBindings& b,
                              inotia3::BottomScreenMode mode,
                              int ffSpeed,
                              int activeSaveSlot,
                              const std::array<bool, 4>& slotExists,
                              const std::string& toast,
                              bool bindMode,
                              int bindTarget,
                              int selSkill,
                              bool inPauseMenu,
                              bool screensSwapped,
                              int pressedId,
                              int delConfirmSlot,
                              bool critBlinkOn,
                              int overlayView,
                              int graphicsScaleMode,
                              int scaleFilter,
                              bool showFps,
                              int selQuestIdx,
                              int questScrollLine,
                              int questListScroll,
                              int selMapMarker,
                              int mapListScroll,
                              int pauseTabIdx,
                              int selEquipSlot,
                              int languageId,
                              int skillPane = 0,
                              int worldListScroll = 0,
                              int mercSwapTargetSlot = 1) {
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    mix(static_cast<uint64_t>(appMode));
    mix(static_cast<uint64_t>(selectedClassId));
    mix(static_cast<uint64_t>(overlayView));
    mix(static_cast<uint64_t>(graphicsScaleMode));
    mix(static_cast<uint64_t>(scaleFilter));
    mix(showFps ? 1ULL : 0ULL);
    mix(static_cast<uint64_t>(languageId));
    mix(static_cast<uint64_t>(mode));
    mix(static_cast<uint64_t>(ffSpeed));
    mix(static_cast<uint64_t>(activeSaveSlot));
    mix(static_cast<uint64_t>(ui.gameState));
    mix(static_cast<uint64_t>(ui.uiViewState));
    mix(static_cast<uint64_t>(inPauseMenu));
    mix(static_cast<uint64_t>(screensSwapped));
    mix(static_cast<uint64_t>(bindMode));
    mix(static_cast<uint64_t>(bindTarget));
    mix(static_cast<uint64_t>(selSkill));
    mix(static_cast<uint64_t>(pressedId));
    mix(static_cast<uint64_t>(delConfirmSlot));
    mix(static_cast<uint64_t>(skillPane));
    mix(static_cast<uint64_t>(worldListScroll));
    mix(static_cast<uint64_t>(mercSwapTargetSlot));
    mix(p.companion.companionHash);
    mix(critBlinkOn ? 1ULL : 0ULL);
    mix(static_cast<uint64_t>(b.slotForX | (b.slotForY << 4) | (b.slotForR2 << 8)));
    for (bool ex : slotExists) mix(ex ? 1ULL : 0ULL);
    for (const auto& sm : p.saveSlots) {
        mix(sm.exists ? 1ULL : 0ULL);
        mix(static_cast<uint64_t>(sm.level));
        mix(static_cast<uint64_t>(sm.gold));
    }
    for (unsigned char c : toast) mix(c);
    if (appMode == inotia3::native::AppMode::Title) {
        mix(ui.titleFocus);
        for (const auto& slot : p.saveSlots) {
            for (unsigned char c : slot.heroName) mix(c);
            for (unsigned char c : slot.className) mix(c);
            for (unsigned char c : slot.mapName) mix(c);
        }
    }
    if (appMode == inotia3::native::AppMode::Title || appMode == inotia3::native::AppMode::ClassSelect ||
        mode == inotia3::BottomScreenMode::ShopDeck || mode == inotia3::BottomScreenMode::MixtureDeck ||
        mode == inotia3::BottomScreenMode::WorldMapDeck || mode == inotia3::BottomScreenMode::GameOverDeck) {
        return h;
    }
    if (mode == inotia3::BottomScreenMode::CutsceneDeck) {
        mix(ui.eventId);
        mix(ui.narration);
        mix(ui.portrait);
        for (const auto* label : {&ui.speaker, &ui.page, &ui.previousSpeaker, &ui.previousPage}) {
            mix(label->size());
            for (unsigned char c : *label) mix(c);
        }
        mix(ui.inStoryCutscene ? 1ULL : 0ULL);
        mix(ui.cutsceneSkipAvailable ? 1ULL : 0ULL);
        mix(ui.awaitingChoice ? 1ULL : 0ULL);
        mix(ui.canAdvanceDialog ? 1ULL : 0ULL);
        mix(ui.revealingDialog ? 1ULL : 0ULL);
        mix(ui.shown);
        return h;
    }
    if (overlayView == static_cast<int>(inotia3::BottomOverlayView::QuestLogPanel)) {
        mix(p.questStateHash);
        mix(static_cast<uint64_t>(selQuestIdx));
        mix(static_cast<uint64_t>(questScrollLine));
        mix(static_cast<uint64_t>(questListScroll));
        return h;
    }
    if (overlayView == static_cast<int>(inotia3::BottomOverlayView::MapPanel)) {
        mix(static_cast<uint64_t>(p.mapId));
        mix(p.mapMarkersHash);
        mix(static_cast<uint64_t>(selMapMarker + 1));
        mix(static_cast<uint64_t>(mapListScroll));
        for (unsigned char c : p.offMapQuestHint) mix(c);
        const auto& leader = p.members[static_cast<size_t>(std::clamp(p.activeIndex, 0, 2))];
        mix(static_cast<uint64_t>(leader.worldX / 16));
        mix(static_cast<uint64_t>(leader.worldY / 16));
        return h;
    }
    if (overlayView != 0) return h;

    if (mode == inotia3::BottomScreenMode::CommandDeck) {
        mix(static_cast<uint64_t>(p.partySize));
        mix(static_cast<uint64_t>(p.activeIndex));
        mix(static_cast<uint64_t>(p.mapId));
        mix(p.questStateHash);
        mix(p.mapMarkersHash);
        mix(p.activeEffectsHash);
        mix(static_cast<uint64_t>(p.shortcutPage));
        for (const auto& m : p.members) {
            mix(m.present ? 1ULL : 0ULL);
            if (!m.present) continue;
            mix(static_cast<uint64_t>(m.hp));
            mix(static_cast<uint64_t>(m.maxHp));
            mix(static_cast<uint64_t>(m.mp));
            mix(static_cast<uint64_t>(m.maxMp));
            mix(static_cast<uint64_t>(m.level));
            mix(static_cast<uint64_t>(m.expPercent));
            // Quantize minimap position to 32px cells so normal walking doesn't trigger 5Hz CPU HUD stalls
            mix(static_cast<uint64_t>(m.worldX / 32));
            mix(static_cast<uint64_t>(m.worldY / 32));
        }
        for (const auto& sl : p.slots) {
            int cdBucket = (sl.cooldownRemainingSec > 0.0f)
                               ? static_cast<int>(std::ceil(sl.cooldownRemainingSec * 2.0f))
                               : 0;
            mix(static_cast<uint64_t>(sl.occupied) | (static_cast<uint64_t>(sl.kind) << 1) |
                (static_cast<uint64_t>(sl.itemOrActId) << 4) |
                (static_cast<uint64_t>(sl.lowMp ? 1 : 0) << 20) |
                (static_cast<uint64_t>(cdBucket) << 22));
            mix(static_cast<uint64_t>(sl.itemCount + 1));
        }
    } else if (mode == inotia3::BottomScreenMode::MenuDeck && inPauseMenu) {
        mix(static_cast<uint64_t>(pauseTabIdx));
        if (pauseTabIdx == 2) {
            mix(p.shortcutPage);
            for (const auto& slot : p.slots) {
                mix(slot.kind);
                mix(slot.itemOrActId);
                mix(static_cast<uint64_t>(slot.itemCount));
            }
        }
        mix(static_cast<uint64_t>(p.menuCharIndex));
        mix(p.menuStatsHash);
        mix(p.menuEquipHash);
        mix(p.menuPartyHash);
        mix(p.questStateHash);
        mix(static_cast<uint64_t>(selQuestIdx));
        mix(static_cast<uint64_t>(questScrollLine));
        mix(static_cast<uint64_t>(questListScroll));
        mix(static_cast<uint64_t>(selEquipSlot));
    }
    return h;
}

} // namespace

int main(int argc, char** argv) {
    using namespace inotia3;
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    std::string resDir = (argc > 1 && argv[1][0]) ? argv[1]
                       : (std::getenv("INOTIA3_RES_DIR") ? std::getenv("INOTIA3_RES_DIR") : "./game_res");
    std::string saveDir = (argc > 2 && argv[2][0]) ? argv[2]
                        : (std::getenv("INOTIA3_SAVE_DIR") ? std::getenv("INOTIA3_SAVE_DIR") : "./saves");

    DualScreen screen;
    if (!screen.init("Inotia 3: Children of Carnia")) {
        return 1;
    }

    const std::string displayCfgPath = saveDir + "/display.cfg";
    const std::string controlsCfgPath = saveDir + "/controls.cfg";
    DisplayCfg dispCfg = loadDisplayCfg(displayCfgPath);

    ButtonSkillBindings bindings{};
    loadBindings(controlsCfgPath, bindings);

    AudioManager audioMgr;
    audioMgr.init(resDir);
    SdlAudioSink audioSink(audioMgr);

    UiAssets uiAssets;
    uiAssets.init(screen.bottomRenderer());

    TileRenderer minimap;
    HudBottom hudBottom;

    InputRgds input;
    input.init(screen.isDrmDual());

    int logicalW = (dispCfg.viewportPreset == 2) ? 480 : std::max(320, screen.topWidth() / 2);
    int logicalH = (dispCfg.viewportPreset == 2) ? 320 : std::max(240, screen.topHeight() / 2);
    screen.setGameResolution(logicalW, logicalH);
    screen.setViewportPreset(static_cast<ViewportPreset>(dispCfg.viewportPreset));
    screen.setScaleFilter(static_cast<ScaleFilter>(dispCfg.scaleFilter));
    screen.setSwapped(dispCfg.swapped);

    native::GameApp app;
    if (!app.init(resDir, saveDir, {logicalW, logicalH, true}, &audioSink)) {
        return 2;
    }
    uiAssets.cacheGrimoire(app.sprites());
    app.setWorldViewHeight(dispCfg.viewportPreset == 1 ? 192.0f : 240.0f);
    rgds::RgdsRender2D topFb(logicalW, logicalH);

    std::array<bool, 4> slotExists{};
    refreshSaveSlots(app, slotExists);
    unsigned saveRevision = app.saveRevision();
    int pendingQuickSlot = -1;
    bool pendingLoad = false;
    uint32_t quickDeadline = 0;
    auto syncSaveSlots = [&]() {
        if (saveRevision == app.saveRevision()) return;
        saveRevision = app.saveRevision();
        refreshSaveSlots(app, slotExists);
        pendingQuickSlot = -1;
        hudBottom.cancelDelete();
    };
    std::string statusToast;
    uint32_t toastUntilMs = 0;
    uint64_t lastBotHash = 0;
    uint32_t lastGrimoireSnapshotMs = 0;
    bool firstBotDraw = true;
    bool botRenderPending = true;
    bool prevSelect = false;
    bool selectComboUsed = false;
    int lastMapId = -1;
    LivePartyState partyState{};
    GameUiSnapshot uiSnap{};

    static const char* kVpLabels[3] = {"Native Full", "Close Zoom", "Classic 3:2"};
    const uint64_t perfFreq = SDL_GetPerformanceFrequency();
    uint64_t lastPerfCounter = SDL_GetPerformanceCounter();
    float smoothedFps = 60.0f;
    bool running = true;

    while (running) {
        const uint32_t frameStart = SDL_GetTicks();
        const uint64_t nowPerf = SDL_GetPerformanceCounter();
        const double rawDt = (perfFreq > 0)
            ? static_cast<double>(nowPerf - lastPerfCounter) / static_cast<double>(perfFreq)
            : (1.0 / 60.0);
        lastPerfCounter = nowPerf;
        const float dt = static_cast<float>(std::clamp(rawDt, 0.0, 0.05));
        if (rawDt > 0.0005 && rawDt < 0.25) {
            const float instFps = static_cast<float>(1.0 / rawDt);
            smoothedFps = smoothedFps * 0.90f + instFps * 0.10f;
        }

        InputState st{};
        input.poll(screen, st);
        if (st.quitRequested || (st.btnStart && st.btnSelect)) {
            app.autoSave(true);
            running = false;
            break;
        }

        if (st.audioWake || rawDt > 1.0) {
            screen.ensureBacklightsAwake(true);
        }
        audioMgr.update(st.audioWake || rawDt > 1.0, st.audioOutputRemoved);

        if (toastUntilMs > 0 && frameStart >= toastUntilMs) {
            statusToast.clear();
            toastUntilMs = 0;
        }

        auto showToast = [&](const std::string& msg, uint32_t ms = 1800u) {
            statusToast = msg;
            toastUntilMs = frameStart + ms;
        };

        bool urgentBotDirty = false;
        bool forceBotSwapFlush = false;

        auto applyDisplayCfg = [&]() {
            const int nw = (dispCfg.viewportPreset == 2) ? 480 : std::max(320, screen.topWidth() / 2);
            const int nh = (dispCfg.viewportPreset == 2) ? 320 : std::max(240, screen.topHeight() / 2);
            if (nw != logicalW || nh != logicalH) {
                logicalW = nw;
                logicalH = nh;
                topFb.resize(logicalW, logicalH);
                screen.setGameResolution(logicalW, logicalH);
                app.setViewport({logicalW, logicalH, true});
            }
            screen.setViewportPreset(static_cast<ViewportPreset>(dispCfg.viewportPreset));
            screen.setScaleFilter(static_cast<ScaleFilter>(dispCfg.scaleFilter));
            app.setWorldViewHeight(dispCfg.viewportPreset == 1 ? 192.0f : 240.0f);
            saveDisplayCfg(displayCfgPath, dispCfg);
            urgentBotDirty = true;
        };

        auto triggerSwapScreens = [&]() {
            dispCfg.swapped = !screen.isSwapped();
            screen.setSwapped(dispCfg.swapped);
            saveDisplayCfg(displayCfgPath, dispCfg);
            showToast(dispCfg.swapped ? "Screens Swapped (R2)" : "Screens Normal (R2)");
            urgentBotDirty = true;
            forceBotSwapFlush = true;
        };

        // Conflict-free L1 / L2 / R1 / R2 + SELECT+R1 speed combo routing
        if (!app.pauseConfirmation() && st.btnR2Pressed) {
            if (st.btnSelect) selectComboUsed = true;
            triggerSwapScreens();
        }
        bool speedComboTriggered = false;
        if (!app.pauseConfirmation() && st.btnSelect && st.btnR1Pressed) {
            app.setGameSpeed(app.gameSpeed() % 3 + 1);
            showToast("Speed " + std::to_string(app.gameSpeed()) + "x");
            selectComboUsed = true;
            speedComboTriggered = true;
            urgentBotDirty = true;
        }
        const bool selectReleasedClean = (!st.btnSelect && prevSelect && !selectComboUsed && !st.btnStart);
        if (!st.btnSelect) selectComboUsed = false;
        prevSelect = st.btnSelect;

        native::InputSnapshot in{};
        in.moveX = (std::abs(st.analogX) > 0.2f) ? st.analogX : static_cast<float>(st.moveX);
        in.moveY = (std::abs(st.analogY) > 0.2f) ? st.analogY : static_cast<float>(st.moveY);
        in.attack = st.btnA;
        in.back = st.btnB;
        in.menu = st.btnStartPressed;
        if (app.mode()==native::AppMode::PauseMenu && app.pauseTab()==1 && !app.pauseDetailOpen() &&
            !app.pauseConfirmation() && !st.btnSelect && st.btnXPressed &&
            app.inventory().equipped[std::clamp(app.menuCharIdx(),0,2)][std::clamp(app.pauseCursor(),0,7)] != 0)
            in.attack=true;
        if(st.btnYPressed && !st.btnSelect && !app.pauseConfirmation() &&
           app.mode()==native::AppMode::PauseMenu && app.pauseTab()==3) {
            if (app.reserveFocusRow() >= 0) in.back = true;
            else app.openPartyReserve();
        }
        in.pageToggle = (st.btnR1Pressed && !st.btnSelect && !speedComboTriggered);
        in.prevTab = st.btnL1JustPressed && !st.btnSelect;
        in.autoBattleToggle = selectReleasedClean;
        in.cycleParty = st.btnL2Pressed;
        in.pauseActionX = st.btnXPressed && !st.btnSelect && !app.pauseConfirmation();
        if (app.mode() == native::AppMode::Shop) {
            // Shop uses a fixed enchant command, independent of shortcut bindings.
            in.castSlot[0] = st.btnXPressed;
        } else {
            in.castSlot[bindings.slotForX] = st.btnXPressed;
            in.castSlot[bindings.slotForY] = st.btnYPressed;
        }
        if (app.mode() == native::AppMode::Gameplay) {
            in.castSlot[bindings.slotForR2] = in.castSlot[bindings.slotForR2] || (st.btnL1JustPressed && !st.btnSelect);
        }

        const int mapIdBeforeTick = app.worldMap().mapId();
        const native::AppMode modeBeforeTick = app.mode();
        const int slotBeforeInput = app.selectedSaveSlot();
        const bool completedBeforeInput=app.completedJournal();
        const int shopIndexBefore=app.shop().cursor();
        const int shopTabBefore=app.shop().tabMode();
        const int partyAiBefore=app.pauseAiMode();
        const int tabBeforeInput = app.pauseTab();
        const int cursorBeforeInput = app.pauseCursor();
        const int paneBeforeInput = app.pauseSkillPane();
        const int skillActionBeforeInput = app.pauseSkillAction();
        const bool detailBeforeInput = app.pauseDetailOpen();
        const int worldFocusBefore = app.worldMapFocusNode();
        const int mixCursorBefore = app.mixture().cursor();
        const int wipeCursorBefore = app.wipeOutCursor();
        const bool anyTouchEvent = (st.touchJustPressed || st.touchDown || st.touchJustReleased);
        // Swapped-aware touch routing: send touch to HudBottom ONLY if from the panel currently displaying HUD
        const bool touchHitsHudPanel = (!screen.isSwapped() && !st.touchFromPhysicalTop) ||
                                       (screen.isSwapped() && st.touchFromPhysicalTop);
        if (anyTouchEvent && !touchHitsHudPanel && (st.touchJustPressed || st.touchJustReleased)) {
            int gx = 0, gy = 0;
            screen.mapBottomTouchToGame(st.touchX, st.touchY, gx, gy);
            app.handleScreenTouch(static_cast<float>(gx), static_cast<float>(gy), st.touchJustPressed ? 0 : 1);
            urgentBotDirty = true;
        }
        bool hudMutated = false;

        if (mapIdBeforeTick != lastMapId) {
            lastMapId = mapIdBeforeTick;
            hudBottom.onMapChanged();
            hudMutated = true;
            urgentBotDirty = true;
        }

        BottomScreenMode botMode = BottomScreenMode::CommandDeck;
        bool inPause = (app.mode() == native::AppMode::PauseMenu);
        if (app.mode() == native::AppMode::Title) botMode = BottomScreenMode::TitleDeck;
        else if (app.mode() == native::AppMode::ClassSelect) botMode = BottomScreenMode::ClassSelectDeck;
        else if (app.mode() == native::AppMode::Cutscene) botMode = BottomScreenMode::CutsceneDeck;
        else if (inPause) botMode = BottomScreenMode::MenuDeck;
        else if (app.mode() == native::AppMode::Shop) botMode = BottomScreenMode::ShopDeck;
        else if (app.mode() == native::AppMode::Mixture) botMode = BottomScreenMode::MixtureDeck;
        else if (app.mode() == native::AppMode::WorldMap) botMode = BottomScreenMode::WorldMapDeck;
        else if (app.mode() == native::AppMode::GameOver) botMode = BottomScreenMode::GameOverDeck;

        // Handle 2nd-screen touch via unified HudBottom (Carnia Grimoire) — zero duplicate state rebuild
        syncSaveSlots();
        if (anyTouchEvent && touchHitsHudPanel) {
            if (firstBotDraw || st.touchJustPressed) {
                buildNativeHudState(app, partyState, uiSnap);
            }
            BottomHudAction act = hudBottom.handleTouch(
                st, app.worldMap().data(), botMode,
                app.mode() == native::AppMode::Gameplay, inPause,
                app.selectedSaveSlot(), slotExists, &partyState, app.pauseTab(), app.pauseConfirmation(), &uiSnap);
            if (st.touchJustPressed && !act.quickLoad && !act.quickSave) pendingQuickSlot = -1;

            if (st.touchJustPressed || st.touchJustReleased) {
                urgentBotDirty = true;
            }
            if (act.titleNewGame) { app.setMode(native::AppMode::ClassSelect); hudMutated = true; }
            if (act.titleLoadSlot >= 0 && app.slotExists(act.titleLoadSlot) && app.loadSlot(act.titleLoadSlot)) {
                showToast("Loaded Slot " + std::to_string(act.titleLoadSlot + 1));
                hudMutated = true;
            }
            if (act.selectClassId >= 0) { app.selectClass(act.selectClassId); hudMutated = true; }
            if (act.confirmStartClass) { app.startNewGame(app.selectedClassId()); hudMutated = true; }
            if (act.classSelectBack) { app.setMode(native::AppMode::Title); hudMutated = true; }
            if (act.openFullMap) { app.openWorldMap(); hudMutated = true; }
            if (act.openHelpGuide) { hudBottom.openHelpGuide(); hudMutated = true; }
            if (act.selectStat >= 0) {
                app.selectPauseStat(act.selectStat, act.spendStat);
                in.attack = false;
                in.moveX = in.moveY = 0;
                in.cycleParty = false;
            }
            if (act.menuConfirm) { in.attack = true; hudMutated = true; }
            if (act.setShopTab >= 0) { app.setShopTab(act.setShopTab); hudMutated = true; }
            if (act.shopConfirm) { app.triggerShopPrimaryAction(false); hudMutated = true; }
            if (act.shopEnchant) { app.triggerShopPrimaryAction(true); hudMutated = true; }
            if (act.mixCraft) { app.triggerMixtureCraft(); hudMutated = true; }
            if (act.selectWorldNode >= 0) { app.setWorldMapFocus(act.selectWorldNode); hudMutated = true; }
            if (act.worldWarp) { app.triggerWorldMapWarp(); hudMutated = true; }
            if (act.gameOverTitle) { app.handleWipeOutAction(false); hudMutated = true; }
            if (act.gameOverResurrect) { app.handleWipeOutAction(true); hudMutated = true; }
            if (act.toggleSkillPane >= 0) {
                app.selectPauseSkill(act.toggleSkillPane, act.selectedLearnedSkill);
                hudMutated = true;
            }
            if (act.learnSkillActId >= 0) {
                app.learnOrUpgradeSkill(app.menuCharIdx(), static_cast<uint16_t>(act.learnSkillActId));
                hudMutated = true;
            }
            if(act.cycleAi>=0) app.cyclePartyAi(act.cycleAi);
            if(act.journalTab>=0) app.selectJournalEntry(act.journalTab==1,act.journalIndex);
            if (act.toggleReserveTarget) app.toggleReserveTarget();
            if (act.focusReserveRow >= 0) app.focusReserveRow(act.focusReserveRow);
            if (act.swapReserveSlot >= 0) {
                if (app.swapReserveMercenary(act.swapReserveSlot, app.reserveTargetSlot())) {
                    showToast("Mercenary swapped");
                }
                hudMutated = true;
            }
            if (act.switchPartyIndex >= 0) {
                if (!app.switchPartyMember(act.switchPartyIndex)) showToast("Cannot lead: member fallen");
                hudMutated = true;
            }
            if (act.selectBag >= 0) { app.selectPauseBag(act.selectBag); hudMutated = true; }
            if (act.selectEquipSlot >= 0) { app.selectEquipSlot(act.selectEquipSlot); hudMutated = true; }
            if (act.selectMenuChar >= 0 && act.switchPartyIndex < 0) { app.setMenuCharIdx(act.selectMenuChar); hudMutated = true; }
            if (act.castSlotIndex >= 0) { app.castShortcutSlot(act.castSlotIndex); hudMutated = true; }
            if (act.assignBindTarget >= 0 && act.assignBindSlot >= 0) {
                if (act.assignBindTarget == 0) bindings.slotForX = act.assignBindSlot;
                else if (act.assignBindTarget == 1) bindings.slotForY = act.assignBindSlot;
                else if (act.assignBindTarget == 2) bindings.slotForR2 = act.assignBindSlot;
                saveBindings(controlsCfgPath, bindings);
                showToast("Button binding updated");
                hudMutated = true;
            }
            if (act.selectMenuTab >= 0) {
                app.setPauseTab(act.selectMenuTab);
                app.setMode(native::AppMode::PauseMenu);
                hudMutated = true;
            }
            if (act.openSkillBind) {
                app.openSkillBindMode();
                hudMutated = true;
            }
            if (act.assignSkillSlot >= 0) {
                int skillIdx = act.selectedLearnedSkill;
                if (skillIdx < 0 || skillIdx >= 8 || !partyState.learnedSkills[skillIdx].learned) {
                    skillIdx = app.bindingSkillIndex();
                }
                if (skillIdx >= 0 && skillIdx < 8 && partyState.learnedSkills[skillIdx].learned) {
                    uint16_t actId = partyState.learnedSkills[skillIdx].actId;
                    app.assignSkillToShortcut(actId, act.assignSkillSlot);
                } else {
                    app.openSkillBindMode();
                }
                hudMutated = true;
            }
            if (act.openMenu) {
                app.setMode(app.mode() == native::AppMode::PauseMenu ? native::AppMode::Gameplay : native::AppMode::PauseMenu);
                hudMutated = true;
            }
            if (act.safeBack) {
                if (hudBottom.overlayView() != BottomOverlayView::None) hudBottom.closeOverlay();
                else if (app.mode() == native::AppMode::PauseMenu) in.back = true;
                else app.closeActiveOverlayMode();
                hudMutated = true;
            }
            if (act.togglePage) { app.toggleShortcutPage(); hudMutated = true; }
            if (act.toggleFastForward) {
                app.setGameSpeed(app.gameSpeed() % 3 + 1);
                showToast("Speed " + std::to_string(app.gameSpeed()) + "x");
                hudMutated = true;
            }
            if (act.selectSaveSlot >= 0) { app.selectSaveSlot(act.selectSaveSlot); hudMutated = true; }
            const int slot = app.selectedSaveSlot();
            if (act.quickSave || act.quickLoad) {
                if (act.quickSave && !app.canManualSaveSlot(slot)) {
                    pendingQuickSlot = -1;
                    showToast("Slot 4 is reserved for Auto-Save");
                    hudMutated = true;
                } else {
                    const bool exists = app.slotExists(slot);
                    const bool confirmed = pendingQuickSlot == slot && pendingLoad == act.quickLoad &&
                        static_cast<int32_t>(quickDeadline - frameStart) > 0;
                    pendingQuickSlot = -1;
                    const auto name = (slot == 3) ? std::string("AUTO") : ("Slot " + std::to_string(slot + 1));
                    if (act.quickLoad && !exists) {
                        showToast(name + " is empty");
                    } else if (exists && !confirmed) {
                        pendingQuickSlot = slot;
                        pendingLoad = act.quickLoad;
                        quickDeadline = frameStart + 3000u;
                        showToast((act.quickLoad ? "Tap Load again: " : "Tap Save again to overwrite: ") + name, 3000u);
                    } else if (act.quickLoad) {
                        const bool ok = app.loadSlot(slot);
                        if (ok) hudBottom.resetSelectionState();
                        showToast(ok ? "Loaded " + name : "Load failed");
                    } else {
                        const bool saved = app.saveSlot(slot);
                        showToast(!saved ? "Save failed" : app.legacyExportFailed()
                                  ? "Saved locally. Legacy export failed" : "Saved " + name);
                    }
                    hudMutated = true;
                }
            }
            if (act.deleteSave && app.slotExists(slot)) {
                bool ok = app.deleteSlot(slot);
                showToast(ok ? ("Deleted Slot " + std::to_string(slot + 1)) : "Delete failed");
                hudMutated = true;
            }
            if (act.deleteArmed || act.overlayChanged || act.uiInteraction) hudMutated = true;
            if (act.advanceDialog) { app.advanceCutsceneDialog(); hudMutated = true; }
            if (act.skipCutscene) { app.skipCutscene(); hudMutated = true; }
            if (act.setGraphicsScale >= 0) {
                dispCfg.viewportPreset = std::clamp(act.setGraphicsScale, 0, 2);
                applyDisplayCfg();
                showToast(std::string("Display: ") + kVpLabels[dispCfg.viewportPreset]);
                hudMutated = true;
            }
            if (act.setScaleFilter >= 0) {
                dispCfg.scaleFilter = std::clamp(act.setScaleFilter, 0, 1);
                applyDisplayCfg();
                showToast(dispCfg.scaleFilter == 1 ? "Filter: Soft Smooth" : "Filter: Pixel Crisp");
                hudMutated = true;
            }
            if (act.toggleShowFps) {
                dispCfg.showFps = !dispCfg.showFps;
                saveDisplayCfg(displayCfgPath, dispCfg);
                showToast(dispCfg.showFps ? "FPS Counter: ON" : "FPS Counter: OFF");
                hudMutated = true;
            }
            if (act.swapScreens) {
                triggerSwapScreens();
                hudMutated = true;
            }
            if (act.cycleLanguage) {
                int nextLang = (app.languageId() + 1) % 2;
                app.setLanguage(nextLang);
                showToast(nextLang == 0 ? "Language: English" : "Language: Francais");
                hudMutated = true;
            }
        }

        if (hudBottom.overlayView() != BottomOverlayView::None && st.btnBPressed) {
            hudBottom.closeOverlay();
            in.back = false;
            urgentBotDirty = true;
        }
        const float simDt = std::min(0.1f, dt * static_cast<float>(app.gameSpeed()));
        app.tick(simDt, in, dt);
        if (app.mode() != modeBeforeTick && hudBottom.overlayView() != BottomOverlayView::None) {
            hudBottom.closeOverlay();
            urgentBotDirty = true;
        }
        if (app.worldMapFocusNode() != worldFocusBefore ||
            app.mixture().cursor() != mixCursorBefore ||
            app.wipeOutCursor() != wipeCursorBefore) {
            urgentBotDirty = true;
        }
        syncSaveSlots();
        const int activeSaveSlot = app.selectedSaveSlot();
        // Keep the dialog hash current without rebuilding the party on every word.
        if (app.mode() == native::AppMode::Cutscene) uiSnap.syncChronicle(app);
        if ((app.mode() == native::AppMode::Title && uiSnap.titleFocus != app.titleFocus()) ||
            (app.mode() == native::AppMode::ClassSelect && partyState.selectedClassId != app.selectedClassId()))
            urgentBotDirty = true;
        if (app.mode() != modeBeforeTick || activeSaveSlot != slotBeforeInput ||
            app.pauseTab() != tabBeforeInput || in.menu || in.back || in.attack || in.pageToggle || in.prevTab ||
            (st.touchJustPressed && !touchHitsHudPanel)) {
            pendingQuickSlot = -1;
            hudBottom.cancelDelete();
        }
        if(app.mode()==native::AppMode::Shop &&
           (app.shop().cursor()!=shopIndexBefore || app.shop().tabMode()!=shopTabBefore)) urgentBotDirty=true;
        if (inPause && (app.pauseAiMode()!=partyAiBefore || completedBeforeInput!=app.completedJournal() || app.pauseCursor() != cursorBeforeInput || app.pauseTab() != tabBeforeInput ||
                        app.pauseSkillPane() != paneBeforeInput || app.pauseSkillAction() != skillActionBeforeInput || app.pauseDetailOpen() != detailBeforeInput ||
                        activeSaveSlot != slotBeforeInput)) urgentBotDirty = true;
        if (in.attack || in.back || in.menu || in.pageToggle || in.prevTab ||
            in.autoBattleToggle || in.cycleParty || st.btnXPressed || st.btnYPressed || st.btnL1JustPressed ||
            app.mode() != modeBeforeTick || app.worldMap().mapId() != mapIdBeforeTick) {
            hudMutated = true;
            urgentBotDirty = true;
        }
        if (app.consumeHelpRequest()) {
            hudBottom.openHelpGuide();
            urgentBotDirty = true;
        }
        if (app.consumeDisplayCycleRequest()) {
            dispCfg.viewportPreset = (dispCfg.viewportPreset + 1) % 3;
            applyDisplayCfg();
            showToast(std::string("Display: ") + kVpLabels[dispCfg.viewportPreset]);
        }

        // Render top gameplay screen via ARM64 NEON DRM/KMS (skip redundant full clear on opaque map frame)
        if (app.mode() != native::AppMode::Gameplay || app.worldMap().mapId() < 0) {
            topFb.clear({20, 17, 15, 255});
        }
        if(app.mode()==native::AppMode::PauseMenu && app.pauseTab()==5)
            app.syncSystemDisplay(dispCfg.viewportPreset,dispCfg.scaleFilter!=0,dispCfg.showFps,screen.isSwapped());
        app.render(topFb);
        if (dispCfg.showFps) {
            char fpsBuf[24];
            std::snprintf(fpsBuf, sizeof(fpsBuf), "%d FPS", static_cast<int>(std::lround(smoothedFps)));
            const float bx = static_cast<float>(logicalW - 50);
            topFb.drawRect({bx, 4.0f, 46.0f, 13.0f}, {20, 17, 15, 200});
            topFb.drawText(bx + 4.0f, 7.0f, 1, fpsBuf, {245, 236, 216, 255});
        }
        auto fo = app.getTopCursorOverlay();
        TopCursorOverlay cursorOv{fo.active, fo.cx, fo.cy, fo.w, fo.h};
        screen.presentTop(topFb.rgbaData(), fo.active ? &cursorOv : nullptr);

        // Immediate interactive + non-stalling passive 2nd-screen pipeline (500ms passive poll)
        // These decks receive changes from input and the VM. Keep field/menu polling unchanged.
        const bool staticDeck = app.mode() == native::AppMode::Cutscene ||
            (hudBottom.overlayView() == BottomOverlayView::None &&
             (app.mode() == native::AppMode::Title || app.mode() == native::AppMode::ClassSelect));
        // A matching hash can suppress presentation for many seconds. Bound passive
        // polling independently so idle decks never rebuild on every tick.
        const bool passiveRefresh = !staticDeck && (frameStart - lastGrimoireSnapshotMs >= 500u);
        if (firstBotDraw || hudMutated || urgentBotDirty || passiveRefresh) {
            lastGrimoireSnapshotMs = frameStart;
            buildNativeHudState(app, partyState, uiSnap);
        }
        if (urgentBotDirty || hudMutated) {
            botRenderPending = true;
        }
        inPause = (app.mode() == native::AppMode::PauseMenu);
        botMode = BottomScreenMode::CommandDeck;
        if (app.mode() == native::AppMode::Title) botMode = BottomScreenMode::TitleDeck;
        else if (app.mode() == native::AppMode::ClassSelect) botMode = BottomScreenMode::ClassSelectDeck;
        else if (app.mode() == native::AppMode::Cutscene) botMode = BottomScreenMode::CutsceneDeck;
        else if (inPause) botMode = BottomScreenMode::MenuDeck;
        else if (app.mode() == native::AppMode::Shop) botMode = BottomScreenMode::ShopDeck;
        else if (app.mode() == native::AppMode::Mixture) botMode = BottomScreenMode::MixtureDeck;
        else if (app.mode() == native::AppMode::WorldMap) botMode = BottomScreenMode::WorldMapDeck;
        else if (app.mode() == native::AppMode::GameOver) botMode = BottomScreenMode::GameOverDeck;

        const int reserveFocus = app.reserveFocusRow();
        hudBottom.syncReserve(app.reserveTargetSlot(), reserveFocus,
                              inPause && app.pauseTab() == 3 && partyState.reserveMercs.size() > 8);
        const int skillFocus = inPause && app.pauseTab() == 2 ? app.pauseCursor() : -1;
        hudBottom.syncPauseSkill(app.pauseSkillPane(), inPause ? app.bindingSkillIndex() : -1, skillFocus);
        if (inPause && app.pauseTab() == 1 && !app.pauseDetailOpen()) {
            hudBottom.setSelectedEquipSlot(app.pauseCursor());
        }
        const bool visualTick = hudBottom.tickVisualState(frameStart, partyState);
        const uint64_t curHash = computeBottomHudHash(
            app.mode(), app.selectedClassId(), partyState, uiSnap, bindings, botMode, app.gameSpeed(),
            activeSaveSlot, slotExists, statusToast, hudBottom.isBindMode(), hudBottom.bindTarget(),
            hudBottom.selectedSkillIdx(), inPause, screen.isSwapped(), hudBottom.pressedId(),
            hudBottom.deleteConfirmSlot(), hudBottom.critBlinkOn(),
            static_cast<int>(hudBottom.overlayView()), dispCfg.viewportPreset,
            dispCfg.scaleFilter, dispCfg.showFps,
            hudBottom.selectedQuestIdx(), inPause && app.pauseTab()==4 ? hudBottom.journalScroll() : hudBottom.questScrollLine(), hudBottom.questListScroll(),
            hudBottom.selectedMapMarker(), hudBottom.mapListScroll(), app.pauseTab(),
            hudBottom.selectedEquipSlot(), app.languageId(),
            hudBottom.skillPane(), hudBottom.worldListScroll(), app.reserveTargetSlot()) ^
            (static_cast<uint64_t>(reserveFocus + 1) << 40) ^
            (static_cast<uint64_t>(hudBottom.reservePage()) << 48) ^
            (static_cast<uint64_t>(skillFocus + 1) << 32);

        const bool wantBotDraw = firstBotDraw || botRenderPending || curHash != lastBotHash || visualTick;
        if (wantBotDraw && (forceBotSwapFlush || screen.canPresentBottom())) {
            SDL_Renderer* br = screen.bottomRenderer();
            if (br) {
                hudBottom.render(br, minimap, app.worldMap().data(), partyState, uiSnap, bindings,
                                 botMode, app.gameSpeed(), screen.isDualWindow(), statusToast, &uiAssets,
                                 activeSaveSlot, slotExists, app.pauseTab() == 2, inPause,
                                 screen.isSwapped(), dispCfg.viewportPreset,
                                 app.languageId(), dispCfg.scaleFilter, dispCfg.showFps);
            }
            screen.presentBottom(forceBotSwapFlush);
            lastBotHash = curHash;
            firstBotDraw = false;
            botRenderPending = false;
        }

        const uint32_t elapsed = SDL_GetTicks() - frameStart;
        if (!screen.isDrmDual() && !screen.vsyncEnabled() && elapsed < 16u) {
            SDL_Delay(16u - elapsed);
        }
    }

    hudBottom.shutdown();
    minimap.shutdown();
    uiAssets.shutdown();
    audioMgr.shutdown();
    input.shutdown();
    screen.shutdown();
    return 0;
}
