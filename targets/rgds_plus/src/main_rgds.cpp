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

namespace {

class SdlAudioSink final : public inotia3::native::IAudioSink {
public:
    explicit SdlAudioSink(inotia3::AudioManager& mgr) : mgr_(mgr) {}
    void playBgm(const std::string& filename, bool loop) override {
        if (bgmCreated_ && currentBgm_ == filename) return;
        if (bgmCreated_) mgr_.onSoundDestroy(1);
        mgr_.onSoundCreate(1, filename, true);
        mgr_.onSoundPlay(1, loop ? -1 : 0);
        bgmCreated_ = true;
        currentBgm_ = filename;
    }
    void stopBgm() override {
        mgr_.onSoundStop(1);
        currentBgm_.clear();
    }
    void playSfx(const std::string& filename) override {
        int id = nextSfx_++;
        if (nextSfx_ > 200) nextSfx_ = 10;
        mgr_.onSoundCreate(id, filename, false);
        mgr_.onSoundPlay(id, 0);
    }
    void setVolume(int bgmVol, int sfxVol) override {
        mgr_.onSoundStreamVolume(bgmVol, true);
        mgr_.onSoundStreamVolume(sfxVol, false);
    }

private:
    inotia3::AudioManager& mgr_;
    bool bgmCreated_ = false;
    std::string currentBgm_;
    int nextSfx_ = 10;
};

void loadBindings(const std::string& path, inotia3::ButtonSkillBindings& b) {
    std::ifstream ifs(path);
    if (!ifs) return;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.rfind("X=", 0) == 0) b.slotForX = std::clamp(std::atoi(line.c_str() + 2), 0, 5);
        else if (line.rfind("Y=", 0) == 0) b.slotForY = std::clamp(std::atoi(line.c_str() + 2), 0, 5);
        else if (line.rfind("R2=", 0) == 0 || line.rfind("L1=", 0) == 0) {
            b.slotForR2 = std::clamp(std::atoi(line.c_str() + 3), 0, 5);
        }
    }
}

void saveBindings(const std::string& path, const inotia3::ButtonSkillBindings& b) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream ofs(path);
    if (!ofs) return;
    ofs << "X=" << b.slotForX << "\n";
    ofs << "Y=" << b.slotForY << "\n";
    ofs << "R2=" << b.slotForR2 << "\n";
}

int loadDisplayScale(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) return 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.rfind("GFX=", 0) == 0) return std::clamp(std::atoi(line.c_str() + 4), 0, 3);
    }
    return 0;
}

void saveDisplayScale(const std::string& path, int mode) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream ofs(path);
    if (!ofs) return;
    ofs << "GFX=" << std::clamp(mode, 0, 3) << "\n";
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
    if (appMode == inotia3::native::AppMode::Title || appMode == inotia3::native::AppMode::ClassSelect ||
        mode == inotia3::BottomScreenMode::ShopDeck || mode == inotia3::BottomScreenMode::MixtureDeck ||
        mode == inotia3::BottomScreenMode::WorldMapDeck || mode == inotia3::BottomScreenMode::GameOverDeck) {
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
            mix(static_cast<uint64_t>(m.worldX / 16));
            mix(static_cast<uint64_t>(m.worldY / 16));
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
        mix(static_cast<uint64_t>(p.menuCharIndex));
        mix(p.menuStatsHash);
        mix(p.menuEquipHash);
        mix(p.menuPartyHash);
        mix(p.questStateHash);
        mix(static_cast<uint64_t>(selQuestIdx));
        mix(static_cast<uint64_t>(questScrollLine));
        mix(static_cast<uint64_t>(questListScroll));
        mix(static_cast<uint64_t>(selEquipSlot));
    } else if (mode == inotia3::BottomScreenMode::CutsceneDeck) {
        mix(ui.inStoryCutscene ? 1ULL : 0ULL);
        mix(ui.cutsceneSkipAvailable ? 1ULL : 0ULL);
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
    screen.setGraphicsScaleMode(static_cast<GraphicsScaleMode>(loadDisplayScale(displayCfgPath)));

    ButtonSkillBindings bindings{};
    loadBindings(controlsCfgPath, bindings);

    AudioManager audioMgr;
    audioMgr.init(resDir);
    SdlAudioSink audioSink(audioMgr);

    UiAssets uiAssets;
    uiAssets.init(resDir, screen.bottomRenderer());

    TileRenderer minimap;
    HudBottom hudBottom;

    InputRgds input;
    input.init(screen.isDrmDual());

    const int logicalW = std::max(320, screen.topWidth() / 2);
    const int logicalH = std::max(240, screen.topHeight() / 2);
    screen.setGameResolution(logicalW, logicalH);

    native::GameApp app;
    if (!app.init(resDir, saveDir, {logicalW, logicalH, true}, &audioSink)) {
        return 2;
    }
    rgds::RgdsRender2D topFb(logicalW, logicalH);

    std::array<bool, 4> slotExists{};
    refreshSaveSlots(app, slotExists);
    int activeSaveSlot = 0;
    int ffSpeed = 1;
    std::string statusToast;
    uint32_t toastUntilMs = 0;
    uint64_t lastBotHash = 0;
    uint32_t lastBotDrawMs = 0;
    bool firstBotDraw = true;
    int lastMapId = -1;
    LivePartyState partyState{};
    GameUiSnapshot uiSnap{};

    static const char* kScaleLabels[4] = {"Crisp Fit", "Integer 2x", "Smooth Fit", "Full Stretch"};
    uint32_t lastTick = SDL_GetTicks();
    bool running = true;

    while (running) {
        const uint32_t frameStart = SDL_GetTicks();
        float dt = std::clamp((frameStart - lastTick) / 1000.0f, 0.0f, 0.05f);
        lastTick = frameStart;

        InputState st{};
        input.poll(screen, st);
        if (st.quitRequested || (st.btnStart && st.btnSelect)) {
            running = false;
            break;
        }

        if (toastUntilMs > 0 && frameStart >= toastUntilMs) {
            statusToast.clear();
            toastUntilMs = 0;
        }

        auto showToast = [&](const std::string& msg, uint32_t ms = 1800u) {
            statusToast = msg;
            toastUntilMs = frameStart + ms;
        };

        native::InputSnapshot in{};
        in.moveX = (std::abs(st.analogX) > 0.2f) ? st.analogX : static_cast<float>(st.moveX);
        in.moveY = (std::abs(st.analogY) > 0.2f) ? st.analogY : static_cast<float>(st.moveY);
        in.attack = st.btnA;
        in.back = st.btnB;
        in.menu = st.btnStartPressed;
        in.pageToggle = st.btnR1Pressed;
        in.prevTab = st.btnL1JustPressed;
        in.autoBattleToggle = (st.btnSelectPressed && !st.btnStart);
        in.cycleParty = st.btnL2Pressed;
        in.castSlot[bindings.slotForX] = st.btnXPressed;
        in.castSlot[bindings.slotForY] = st.btnYPressed;
        in.castSlot[bindings.slotForR2] = st.btnR2Pressed;

        const int mapIdBeforeTick = app.worldMap().mapId();
        const native::AppMode modeBeforeTick = app.mode();
        const bool anyTouchEvent = firstBotDraw || st.touchJustPressed || st.touchDown || st.touchJustReleased;
        if (anyTouchEvent || lastMapId != mapIdBeforeTick) {
            buildNativeHudState(app, partyState, uiSnap);
        }
        bool hudMutated = false;

        if (partyState.mapId != lastMapId) {
            lastMapId = partyState.mapId;
            hudBottom.onMapChanged();
            hudMutated = true;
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

        // Handle 2nd-screen touch via unified HudBottom (Carnia Grimoire)
        {
            BottomHudAction act = hudBottom.handleTouch(
                st, app.worldMap().data(), botMode,
                app.mode() == native::AppMode::Gameplay, inPause,
                activeSaveSlot, slotExists, &partyState, app.pauseTab());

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
            if (act.menuConfirm) { in.attack = true; hudMutated = true; }
            if (act.setShopTab >= 0) { app.setShopTab(act.setShopTab); hudMutated = true; }
            if (act.shopConfirm) { app.triggerShopPrimaryAction(false); hudMutated = true; }
            if (act.shopEnchant) { app.triggerShopPrimaryAction(true); hudMutated = true; }
            if (act.mixCraft) { app.triggerMixtureCraft(); hudMutated = true; }
            if (act.selectWorldNode >= 0) { app.setWorldMapFocus(act.selectWorldNode); hudMutated = true; }
            if (act.worldWarp) { app.triggerWorldMapWarp(); hudMutated = true; }
            if (act.gameOverTitle) { app.handleWipeOutAction(false); hudMutated = true; }
            if (act.gameOverResurrect) { app.handleWipeOutAction(true); hudMutated = true; }
            if (act.learnSkillActId >= 0) {
                if (app.learnOrUpgradeSkill(app.menuCharIdx(), static_cast<uint16_t>(act.learnSkillActId))) {
                    showToast("Skill upgraded");
                } else {
                    showToast("Req level or SP not met");
                }
                hudMutated = true;
            }
            if (act.swapReserveSlot >= 0) {
                if (app.swapReserveMercenary(act.swapReserveSlot, hudBottom.mercSwapTargetSlot())) {
                    showToast("Mercenary swapped");
                }
                hudMutated = true;
            }
            if (act.switchPartyIndex >= 0) app.switchPartyMember(act.switchPartyIndex);
            if (act.selectMenuChar >= 0) app.setMenuCharIdx(act.selectMenuChar);
            if (act.castSlotIndex >= 0) app.castShortcutSlot(act.castSlotIndex);
            if (act.assignBindTarget >= 0 && act.assignBindSlot >= 0) {
                if (act.assignBindTarget == 0) bindings.slotForX = act.assignBindSlot;
                else if (act.assignBindTarget == 1) bindings.slotForY = act.assignBindSlot;
                else if (act.assignBindTarget == 2) bindings.slotForR2 = act.assignBindSlot;
                saveBindings(controlsCfgPath, bindings);
                showToast("Button binding updated");
            }
            if (act.selectMenuTab >= 0) {
                app.setPauseTab(act.selectMenuTab);
                app.setMode(native::AppMode::PauseMenu);
            }
            if (act.assignSkillSlot >= 0 && act.selectedLearnedSkill >= 0 &&
                act.selectedLearnedSkill < 8 && partyState.learnedSkills[act.selectedLearnedSkill].learned) {
                uint16_t actId = partyState.learnedSkills[act.selectedLearnedSkill].actId;
                app.assignSkillToShortcut(actId, act.assignSkillSlot);
                showToast("Skill assigned to slot " + std::to_string(act.assignSkillSlot + 1));
            }
            if (act.openMenu) {
                app.setMode(app.mode() == native::AppMode::PauseMenu ? native::AppMode::Gameplay : native::AppMode::PauseMenu);
            }
            if (act.safeBack) {
                if (hudBottom.overlayView() != BottomOverlayView::None) hudBottom.closeOverlay();
                else app.closeActiveOverlayMode();
                hudMutated = true;
            }
            if (act.togglePage) app.toggleShortcutPage();
            if (act.toggleFastForward) {
                ffSpeed = (ffSpeed >= 3) ? 1 : (ffSpeed + 1);
                app.setGameSpeed(ffSpeed);
                showToast("Speed " + std::to_string(ffSpeed) + "x");
            }
            if (act.selectSaveSlot >= 0) activeSaveSlot = act.selectSaveSlot;
            if (act.quickSave) {
                bool ok = app.saveSlot(activeSaveSlot);
                refreshSaveSlots(app, slotExists);
                showToast(ok ? ("Saved Slot " + std::to_string(activeSaveSlot + 1)) : "Save failed");
            }
            if (act.quickLoad) {
                bool ok = app.loadSlot(activeSaveSlot);
                showToast(ok ? ("Loaded Slot " + std::to_string(activeSaveSlot + 1)) : "No save in slot");
            }
            if (act.deleteSave) {
                bool ok = app.deleteSlot(activeSaveSlot);
                refreshSaveSlots(app, slotExists);
                showToast(ok ? ("Deleted Slot " + std::to_string(activeSaveSlot + 1)) : "Delete failed");
            }
            if (act.advanceDialog) app.advanceCutsceneDialog();
            if (act.skipCutscene) app.skipCutscene();
            if (act.setGraphicsScale >= 0) {
                screen.setGraphicsScaleMode(static_cast<GraphicsScaleMode>(act.setGraphicsScale));
                saveDisplayScale(displayCfgPath, act.setGraphicsScale);
                showToast(std::string("Display: ") + kScaleLabels[std::clamp(act.setGraphicsScale, 0, 3)]);
            }
            if (act.swapScreens) {
                screen.setSwapped(!screen.isSwapped());
            }
            if (act.cycleLanguage) {
                int nextLang = (app.languageId() + 1) % 2;
                app.setLanguage(nextLang);
                showToast(nextLang == 0 ? "Language: English" : "Language: Francais");
            }
        }

        const float simDt = std::min(0.1f, dt * static_cast<float>(ffSpeed));
        app.tick(simDt, in);
        if (in.attack || in.back || in.menu || in.pageToggle || in.prevTab ||
            in.autoBattleToggle || in.cycleParty || st.btnXPressed || st.btnYPressed || st.btnR2Pressed ||
            app.mode() != modeBeforeTick || app.worldMap().mapId() != mapIdBeforeTick) {
            hudMutated = true;
        }
        if (app.consumeHelpRequest()) {
            hudBottom.openHelpGuide();
        }
        if (app.consumeDisplayCycleRequest()) {
            int next = (static_cast<int>(screen.graphicsScaleMode()) + 1) % 4;
            screen.setGraphicsScaleMode(static_cast<GraphicsScaleMode>(next));
            saveDisplayScale(displayCfgPath, next);
            showToast(std::string("Display: ") + kScaleLabels[next]);
        }

        // Render top gameplay screen via ARM64 NEON DRM/KMS with Single-Source-of-Truth hover overlay
        topFb.clear({20, 17, 15, 255});
        app.render(topFb);
        auto fo = app.getTopCursorOverlay();
        TopCursorOverlay cursorOv{fo.active, fo.cx, fo.cy, fo.w, fo.h};
        screen.presentTop(topFb.rgbaData(), fo.active ? &cursorOv : nullptr);

        // Event-driven dirty redraw for 2nd screen (single build per frame unless throttled refresh)
        const uint32_t sinceBotDraw = frameStart - lastBotDrawMs;
        const bool botThrottleReady = firstBotDraw || sinceBotDraw >= 200u;
        if (hudMutated || botThrottleReady) {
            buildNativeHudState(app, partyState, uiSnap);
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

        const bool visualTick = hudBottom.tickVisualState(frameStart, partyState);
        const uint64_t curHash = computeBottomHudHash(
            app.mode(), app.selectedClassId(), partyState, uiSnap, bindings, botMode, ffSpeed,
            activeSaveSlot, slotExists, statusToast, hudBottom.isBindMode(), hudBottom.bindTarget(),
            hudBottom.selectedSkillIdx(), inPause, screen.isSwapped(), hudBottom.pressedId(),
            hudBottom.deleteConfirmSlot(), hudBottom.critBlinkOn(),
            static_cast<int>(hudBottom.overlayView()), static_cast<int>(screen.graphicsScaleMode()),
            hudBottom.selectedQuestIdx(), hudBottom.questScrollLine(), hudBottom.questListScroll(),
            hudBottom.selectedMapMarker(), hudBottom.mapListScroll(), app.pauseTab(),
            hudBottom.selectedEquipSlot(), app.languageId(),
            hudBottom.skillPane(), hudBottom.worldListScroll(), hudBottom.mercSwapTargetSlot());

        if ((firstBotDraw || curHash != lastBotHash || visualTick) && screen.canPresentBottom()) {
            SDL_Renderer* br = screen.bottomRenderer();
            if (br) {
                hudBottom.render(br, minimap, app.worldMap().data(), partyState, uiSnap, bindings,
                                 botMode, ffSpeed, screen.isDualWindow(), statusToast, &uiAssets,
                                 activeSaveSlot, slotExists, app.pauseTab() == 2, inPause,
                                 screen.isSwapped(), static_cast<int>(screen.graphicsScaleMode()),
                                 app.languageId());
            }
            screen.presentBottom();
            lastBotHash = curHash;
            lastBotDrawMs = frameStart;
            firstBotDraw = false;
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
