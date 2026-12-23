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

void fillRect(SDL_Renderer* r, int x, int y, int w, int h, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca = 255) {
    SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
    SDL_Rect rc{x, y, w, h};
    SDL_RenderFillRect(r, &rc);
}

void drawBox(SDL_Renderer* r, int x, int y, int w, int h,
             uint8_t br, uint8_t bg, uint8_t bb,
             uint8_t fr, uint8_t fg, uint8_t fb) {
    fillRect(r, x, y, w, h, br, bg, bb);
    SDL_SetRenderDrawColor(r, fr, fg, fb, 255);
    SDL_Rect rc{x, y, w, h};
    SDL_RenderDrawRect(r, &rc);
}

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
                              int languageId) {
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
    mix(critBlinkOn ? 1ULL : 0ULL);
    mix(static_cast<uint64_t>(b.slotForX | (b.slotForY << 4) | (b.slotForR2 << 8)));
    for (bool ex : slotExists) mix(ex ? 1ULL : 0ULL);
    for (unsigned char c : toast) mix(c);
    if (appMode == inotia3::native::AppMode::Title || appMode == inotia3::native::AppMode::ClassSelect) {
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
        if (app.mode() == native::AppMode::Cutscene) botMode = BottomScreenMode::CutsceneDeck;
        else if (inPause) botMode = BottomScreenMode::MenuDeck;

        // Handle 2nd-screen touch
        if (app.mode() == native::AppMode::Title && st.touchJustPressed) {
            int tx = st.touchX, ty = st.touchY;
            if (tx >= 262 && tx <= 762 && ty >= 220 && ty <= 330) {
                app.setMode(native::AppMode::ClassSelect);
            } else if (ty >= 380 && ty <= 500 && tx >= 40 && tx <= 984) {
                int sIdx = std::clamp((tx - 40) / 236, 0, 3);
                if (app.slotExists(sIdx) && app.loadSlot(sIdx)) {
                    showToast("Loaded Slot " + std::to_string(sIdx + 1));
                }
            } else if (tx >= 262 && tx <= 762 && ty >= 560 && ty <= 640) {
                int next = (static_cast<int>(screen.graphicsScaleMode()) + 1) % 4;
                screen.setGraphicsScaleMode(static_cast<GraphicsScaleMode>(next));
                saveDisplayScale(displayCfgPath, next);
            }
        } else if (app.mode() == native::AppMode::ClassSelect && st.touchJustPressed) {
            int tx = st.touchX, ty = st.touchY;
            if (ty >= 100 && ty <= 510 && tx >= 40 && tx <= 988) {
                int col = std::clamp((tx - 40) / 316, 0, 2);
                int row = std::clamp((ty - 100) / 210, 0, 1);
                app.selectClass(row * 3 + col);
            } else if (ty >= 560 && ty <= 660) {
                if (tx < 512) app.setMode(native::AppMode::Title);
                else app.startNewGame(app.selectedClassId());
            }
        } else if (app.mode() != native::AppMode::Title && app.mode() != native::AppMode::ClassSelect) {
            BottomHudAction act = hudBottom.handleTouch(
                st, app.worldMap().data(), botMode,
                app.mode() == native::AppMode::Gameplay, inPause,
                activeSaveSlot, slotExists, &partyState, app.pauseTab());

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
                else if (app.mode() == native::AppMode::PauseMenu) app.setMode(native::AppMode::Gameplay);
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
        botMode = (app.mode() == native::AppMode::Cutscene) ? BottomScreenMode::CutsceneDeck
                : (inPause ? BottomScreenMode::MenuDeck : BottomScreenMode::CommandDeck);

        const bool visualTick = hudBottom.tickVisualState(frameStart, partyState);
        const uint64_t curHash = computeBottomHudHash(
            app.mode(), app.selectedClassId(), partyState, uiSnap, bindings, botMode, ffSpeed,
            activeSaveSlot, slotExists, statusToast, hudBottom.isBindMode(), hudBottom.bindTarget(),
            hudBottom.selectedSkillIdx(), inPause, screen.isSwapped(), hudBottom.pressedId(),
            hudBottom.deleteConfirmSlot(), hudBottom.critBlinkOn(),
            static_cast<int>(hudBottom.overlayView()), static_cast<int>(screen.graphicsScaleMode()),
            hudBottom.selectedQuestIdx(), hudBottom.questScrollLine(), hudBottom.questListScroll(),
            hudBottom.selectedMapMarker(), hudBottom.mapListScroll(), app.pauseTab(),
            hudBottom.selectedEquipSlot(), app.languageId());

        if ((firstBotDraw || curHash != lastBotHash || visualTick) && screen.canPresentBottom()) {
            SDL_Renderer* br = screen.bottomRenderer();
            if (br) {
                if (app.mode() == native::AppMode::Title) {
                    fillRect(br, 0, 0, 1024, 768, 20, 17, 15);
                    drawBox(br, 24, 24, 976, 720, 26, 22, 19, 148, 131, 107);
                    BitmapText::drawCentered(br, 512, 86, 4, "INOTIA 3", 229, 169, 60);
                    BitmapText::drawCentered(br, 512, 134, 2, "Children of Carnia", 245, 236, 216);
                    drawBox(br, 262, 220, 500, 110, 229, 169, 60, 245, 236, 216);
                    BitmapText::drawCentered(br, 512, 260, 3, "NEW GAME", 20, 17, 15);
                    for (int i = 0; i < 4; ++i) {
                        bool exists = slotExists[static_cast<size_t>(i)];
                        int bx = 40 + i * 236;
                        drawBox(br, bx, 380, 224, 120, exists ? 45 : 30, exists ? 38 : 26, exists ? 32 : 22,
                                exists ? 229 : 110, exists ? 169 : 98, exists ? 60 : 84);
                        char sbuf[32];
                        std::snprintf(sbuf, sizeof(sbuf), "Slot %d", i + 1);
                        BitmapText::drawCentered(br, bx + 112, 412, 2, sbuf, 245, 236, 216);
                        BitmapText::drawCentered(br, bx + 112, 452, 2, exists ? "Load" : "Empty",
                                                 exists ? 110 : 140, exists ? 230 : 130, exists ? 130 : 120);
                    }
                    int scIdx = std::clamp(static_cast<int>(screen.graphicsScaleMode()), 0, 3);
                    drawBox(br, 262, 560, 500, 80, 45, 38, 32, 148, 131, 107);
                    BitmapText::drawCentered(br, 512, 590, 2, std::string("Display: ") + kScaleLabels[scIdx], 245, 236, 216);
                } else if (app.mode() == native::AppMode::ClassSelect) {
                    fillRect(br, 0, 0, 1024, 768, 20, 17, 15);
                    BitmapText::drawCentered(br, 512, 34, 3, "Choose Your Class", 229, 169, 60);
                    for (int i = 0; i < 6; ++i) {
                        int col = i % 3, row = i / 3;
                        int bx = 40 + col * 316, by = 100 + row * 210;
                        bool sel = (i == app.selectedClassId());
                        auto ci = app.database().classStarterInfo(i);
                        drawBox(br, bx, by, 300, 192, sel ? 62 : 33, sel ? 48 : 28, sel ? 34 : 24,
                                sel ? 229 : 148, sel ? 169 : 131, sel ? 60 : 107);
                        uiAssets.drawMiniPortrait(br, ci.portraitIdx, true, SDL_Rect{bx + 12, by + 26, 96, 112});
                        BitmapText::draw(br, bx + 118, by + 22, 2, ci.name.substr(0, 11), sel ? 229 : 245, sel ? 169 : 236, sel ? 60 : 216);
                        char sbuf[48];
                        std::snprintf(sbuf, sizeof(sbuf), "STR:%d DEX:%d", ci.str, ci.dex);
                        BitmapText::draw(br, bx + 118, by + 58, 1, sbuf, 220, 210, 195);
                        std::snprintf(sbuf, sizeof(sbuf), "VIT:%d INT:%d", ci.vit, ci.intel);
                        BitmapText::draw(br, bx + 118, by + 76, 1, sbuf, 220, 210, 195);
                        std::snprintf(sbuf, sizeof(sbuf), "MEN:%d", ci.men);
                        BitmapText::draw(br, bx + 118, by + 94, 1, sbuf, 220, 210, 195);
                        BitmapText::draw(br, bx + 14, by + 156, 1, app.database().actName(ci.starterActId).substr(0, 22), 110, 210, 235);
                    }
                    drawBox(br, 40, 560, 440, 100, 45, 38, 32, 148, 131, 107);
                    BitmapText::drawCentered(br, 260, 598, 3, "Back (B)", 245, 236, 216);
                    drawBox(br, 544, 560, 440, 100, 229, 169, 60, 245, 236, 216);
                    BitmapText::drawCentered(br, 764, 598, 3, "Start Story (A)", 20, 17, 15);
                } else {
                    hudBottom.render(br, minimap, app.worldMap().data(), partyState, uiSnap, bindings,
                                     botMode, ffSpeed, screen.isDualWindow(), statusToast, &uiAssets,
                                     activeSaveSlot, slotExists, app.pauseTab() == 2, inPause,
                                     screen.isSwapped(), static_cast<int>(screen.graphicsScaleMode()),
                                     app.languageId());
                }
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
