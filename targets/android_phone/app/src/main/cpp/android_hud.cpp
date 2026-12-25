#include "android_hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace inotia3::android {

namespace {

// Carnia Forged-Iron palette (from DESIGN.md, WCAG AA verified)
constexpr Color4 kBg      {20,  17,  15,  240}; // #14110F
constexpr Color4 kSurface {33,  28,  24,  240}; // #211C18
constexpr Color4 kElevated{45,  38,  32,  244}; // #2D2620
constexpr Color4 kText    {245, 236, 216, 255}; // #F5ECD8
constexpr Color4 kMuted   {196, 181, 155, 255}; // #C4B59B
constexpr Color4 kAccent  {229, 169, 60,  255}; // #E5A93C
constexpr Color4 kOnAccent{20,  17,  15,  255}; // #14110F
constexpr Color4 kBorder  {148, 131, 107, 255}; // #94836B
constexpr Color4 kDanger  {255, 138, 122, 255}; // #FF8A7A
constexpr Color4 kHpRed   {198, 56,  48,  255};
constexpr Color4 kMpBlue  {58,  126, 206, 255};
constexpr Color4 kExpGold {229, 169, 60,  255};

inline int uiScaleFor(int screenH) {
    if (screenH >= 1000) return 3;
    if (screenH >= 600) return 2;
    return 1;
}

} // namespace

uint8_t AndroidHud::hudAlpha(uint8_t base) const {
    float f = static_cast<float>(std::clamp(opacityPct_, 60, 100)) / 100.0f;
    if (gamepadActive_) f *= 0.35f;
    return static_cast<uint8_t>(std::clamp(base * f, 28.0f, 255.0f));
}

void AndroidHud::setOpacityPercent(int pct) {
    if (pct <= 65) opacityPct_ = 60;
    else if (pct <= 85) opacityPct_ = 80;
    else opacityPct_ = 100;
}

void AndroidHud::resetPointers() {
    joyPointerId_ = -1;
    joyX_ = 0.0f;
    joyY_ = 0.0f;
    gameTouchPointerId_ = -1;
}

void AndroidHud::setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, int viewportMode, float density) {
    screenW_ = std::max(1, w);
    screenH_ = std::max(1, h);
    safeL_ = std::max(0, safeL);
    safeT_ = std::max(0, safeT);
    safeR_ = std::max(0, safeR);
    safeB_ = std::max(0, safeB);
    density_ = std::clamp(density, 1.0f, 5.0f);
    recomputeLayout(viewportMode);
}

void AndroidHud::recomputeLayout(int viewportMode) {
    const float fw = static_cast<float>(screenW_);
    const float fh = static_cast<float>(screenH_);
    const float dp = std::min(std::clamp(density_, 1.5f, 4.5f), fh / 360.0f);
    const float minTap = 48.0f * dp;
    const float gap = 8.0f * dp;

    const float sl = static_cast<float>(safeL_) + 12.0f * dp;
    const float st = static_cast<float>(safeT_) + 10.0f * dp;
    const float sr = fw - static_cast<float>(safeR_) - 12.0f * dp;
    const float sb = fh - static_cast<float>(safeB_) - 10.0f * dp;

    if (viewportMode == 1) { // Classic 3:2 Fit
        logicalW_ = 480;
        logicalH_ = 320;
        const float s = std::min(fw / 480.0f, fh / 320.0f);
        vp_.w = static_cast<int>(std::round(480.0f * s));
        vp_.h = static_cast<int>(std::round(320.0f * s));
        vp_.x = (screenW_ - vp_.w) / 2;
        vp_.y = (screenH_ - vp_.h) / 2;
    } else { // Dynamic Widescreen Fill (zero black bars)
        logicalH_ = 320;
        logicalW_ = std::max(480, static_cast<int>(std::lround(320.0 * fw / std::max(1.0f, fh))));
        vp_ = {0, 0, screenW_, screenH_};
    }

    // Floating Digital Analog Joystick (bottom-left, zero D-Pad arrows)
    joyRadius_ = std::clamp(58.0f * dp, 64.0f, fh * 0.22f);
    joyRestCx_ = sl + joyRadius_ + 14.0f * dp;
    joyRestCy_ = sb - joyRadius_ - 10.0f * dp;
    if (joyPointerId_ < 0) {
        joyBaseCx_ = joyRestCx_;
        joyBaseCy_ = joyRestCy_;
    }

    // 3-member Party Cards (top-left)
    const float cardW = std::clamp(132.0f * dp, 168.0f, fw * 0.22f);
    const float cardH = std::max(minTap * 0.88f, 42.0f * dp);
    for (int i = 0; i < 3; ++i) {
        partyRects_[static_cast<size_t>(i)] = {sl, st + static_cast<float>(i) * (cardH + gap * 0.65f), cardW, cardH};
    }

    // Minimap & quick buttons (top-right)
    const float mmW = std::clamp(112.0f * dp, 132.0f, fw * 0.17f);
    const float mmH = mmW * 0.66f;
    minimapRect_ = {sr - mmW, st, mmW, mmH};

    const float qbW = std::max(44.0f * dp, 64.0f);
    const float qbH = std::max(38.0f * dp, 44.0f);
    const float qbY = st + mmH + gap;
    btnSys_   = {sr - qbW, qbY, qbW, qbH};
    btnSpeed_ = {sr - qbW * 2.0f - gap, qbY, qbW, qbH};
    btnAuto_  = {sr - qbW * 3.0f - gap * 2.0f, qbY, qbW, qbH};
    btnMenu_  = {sr - qbW, qbY + qbH + gap, qbW, qbH};
    btnQuest_ = {sr - qbW * 2.0f - gap, qbY + qbH + gap, qbW, qbH};

    // Discreet corner SYS trigger only on Title
    btnMenuSys_ = {sl, st, qbW + 6.0f * dp, qbH};

    // Right-bottom: original Inotia 3 circular ATK (74dp) + 2 concentric skill arcs (48dp)
    const float atkSize = std::max(minTap * 1.35f, 74.0f * dp);
    btnAtk_ = {sr - atkSize, sb - atkSize, atkSize, atkSize};
    btnBack_ = {0, 0, 0, 0}; // Removed from Gameplay to prevent mis-clicks

    const float atkCx = btnAtk_.cx();
    const float atkCy = btnAtk_.cy();
    const float slotSz = std::max(minTap, 48.0f * dp);
    const float arcR1 = 78.0f * dp;
    const float arcR2 = 134.0f * dp;
    static constexpr float kAngles1[3] = {182.0f, 136.0f, 90.0f};
    static constexpr float kAngles2[3] = {175.0f, 148.0f, 121.0f};
    for (int i = 0; i < 3; ++i) {
        const float r1 = kAngles1[i] * 3.14159265f / 180.0f;
        const float cx1 = atkCx + std::cos(r1) * arcR1;
        const float cy1 = atkCy - std::sin(r1) * arcR1;
        slotRects_[static_cast<size_t>(i)] = {cx1 - slotSz * 0.5f, cy1 - slotSz * 0.5f, slotSz, slotSz};

        const float r2 = kAngles2[i] * 3.14159265f / 180.0f;
        const float cx2 = atkCx + std::cos(r2) * arcR2;
        const float cy2 = atkCy - std::sin(r2) * arcR2;
        slotRects_[static_cast<size_t>(i + 3)] = {cx2 - slotSz * 0.5f, cy2 - slotSz * 0.5f, slotSz, slotSz};
    }
    btnPage_ = {slotRects_[3].x - slotSz - gap * 0.5f, sb - qbH, std::max(48.0f * dp, 64.0f), qbH};

    // Cutscene controls
    const float cw = std::clamp(112.0f * dp, 124.0f, 210.0f);
    const float ch = std::max(minTap, 46.0f * dp);
    btnNext_ = {sl, st, cw, ch};
    btnSkip_ = {sr - cw, st, cw, ch * 0.9f};
}

void AndroidHud::screenToLogical(float px, float py, float& lx, float& ly) const {
    const float rx = (px - static_cast<float>(vp_.x)) / static_cast<float>(std::max(1, vp_.w));
    const float ry = (py - static_cast<float>(vp_.y)) / static_cast<float>(std::max(1, vp_.h));
    lx = std::clamp(rx * static_cast<float>(logicalW_), 0.0f, static_cast<float>(logicalW_ - 1));
    ly = std::clamp(ry * static_cast<float>(logicalH_), 0.0f, static_cast<float>(logicalH_ - 1));
}

AndroidHudAction AndroidHud::handleTouch(int pointerId, int action, float px, float py,
                                         const native::HudSnapshot& snap,
                                         int activeSlot, const std::array<bool, 4>& slotExists) {
    AndroidHudAction out;
    gamepadActive_ = false;
    activeSlot_ = activeSlot;

    const bool inField = (snap.mode == native::AppMode::Gameplay);
    const bool inCutscene = (snap.mode == native::AppMode::Cutscene);

    // 1. Active modal intercepts touches
    if (modal_ != AndroidModal::None) {
        if (action == 0) {
            const float fw = static_cast<float>(screenW_);
            const float fh = static_cast<float>(screenH_);
            const float mw = std::min(fw * 0.86f, 940.0f);
            const float mh = std::min(fh * 0.84f, 580.0f);
            const float mx = (fw - mw) * 0.5f;
            const float my = (fh - mh) * 0.5f;
            const RectF closeBtn{mx + mw - 122.0f, my + 12.0f, 108.0f, 48.0f};
            if (closeBtn.contains(px, py) || !RectF{mx, my, mw, mh}.contains(px, py)) {
                closeModal();
                return out;
            }
            const int previousDelete = deleteConfirmSlot_;
            cancelDelete();
            if (modal_ == AndroidModal::System) {
                float y = my + 78.0f;
                const float btnW = (mw - 64.0f) * 0.25f;
                for (int i = 0; i < 4; ++i) {
                    if (RectF{mx + 20.0f + static_cast<float>(i) * (btnW + 8.0f), y, btnW, 50.0f}.contains(px, py)) {
                        activeSlot_ = i;
                        out.selectSlot = i;
                        deleteConfirmSlot_ = -1;
                        return out;
                    }
                }
                y += 60.0f;
                const float actW = (mw - 56.0f) / 3.0f;
                if (RectF{mx + 20.0f, y, actW, 50.0f}.contains(px, py)) { out.saveSlot = activeSlot_; deleteConfirmSlot_ = -1; return out; }
                if (RectF{mx + 28.0f + actW, y, actW, 50.0f}.contains(px, py)) { out.loadSlot = activeSlot_; deleteConfirmSlot_ = -1; return out; }
                if (RectF{mx + 36.0f + actW * 2.0f, y, actW, 50.0f}.contains(px, py)) {
                    if (slotExists[static_cast<size_t>(activeSlot_)]) {
                        if (previousDelete == activeSlot_) out.deleteSlot = activeSlot_;
                        else {
                            deleteConfirmSlot_ = activeSlot_;
                            deleteDeadlineMs_ = inputTimeMs_ + 3000.0;
                        }
                    }
                    return out;
                }
                y += 68.0f;
                const float vpW = (mw - 48.0f) * 0.5f;
                if (RectF{mx + 20.0f, y, vpW, 50.0f}.contains(px, py)) { out.setViewportMode = 0; return out; }
                if (RectF{mx + 28.0f + vpW, y, vpW, 50.0f}.contains(px, py)) { out.setViewportMode = 1; return out; }
                y += 62.0f;
                if (RectF{mx + 20.0f, y, actW, 50.0f}.contains(px, py)) { out.cycleSpeed = true; return out; }
                if (RectF{mx + 28.0f + actW, y, actW, 50.0f}.contains(px, py)) { out.cycleLanguage = true; return out; }
                if (RectF{mx + 36.0f + actW * 2.0f, y, actW, 50.0f}.contains(px, py)) {
                    const int next = (opacityPct_ == 60) ? 80 : ((opacityPct_ == 80) ? 100 : 60);
                    setOpacityPercent(next);
                    out.setOpacityPct = opacityPct_;
                    return out;
                }
                y += 64.0f;
                if (RectF{mx + 20.0f, y, mw - 40.0f, 50.0f}.contains(px, py)) {
                    out.reimportAssets = true;
                    return out;
                }
            } else if (modal_ == AndroidModal::Quest) {
                const int listCount = static_cast<int>(snap.quests.size());
                for (int i = 0; i < listCount && i < 8; ++i) {
                    if (RectF{mx + 18.0f, my + 74.0f + static_cast<float>(i) * 52.0f, mw * 0.36f, 46.0f}.contains(px, py)) {
                        selectedQuestIdx_ = i;
                        return out;
                    }
                }
            } else if (modal_ == AndroidModal::Map) {
                if (RectF{mx + mw - 196.0f, my + mh - 64.0f, 176.0f, 50.0f}.contains(px, py)) {
                    out.openWorldMap = true;
                    closeModal();
                    return out;
                }
            }
        }
        return out;
    }

    // 2. Floating Digital Analog Joystick (14% deadzone ramp, lower-left quadrant)
    if (inField) {
        if (action == 0 && joyPointerId_ < 0) {
            if (px <= screenW_ * 0.45f && py >= screenH_ * 0.38f) {
                joyPointerId_ = pointerId;
                joyBaseCx_ = std::clamp(px, safeL_ + joyRadius_ + 8.0f, screenW_ * 0.42f);
                joyBaseCy_ = std::clamp(py, screenH_ * 0.42f, screenH_ - safeB_ - joyRadius_ - 8.0f);
                joyX_ = joyY_ = 0.0f;
                return out;
            }
        } else if (pointerId == joyPointerId_) {
            if (action == 1) {
                const float dx = px - joyBaseCx_;
                const float dy = py - joyBaseCy_;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float maxR = joyRadius_ * 0.85f;
                const float norm = std::min(dist / std::max(1.0f, maxR), 1.0f);
                constexpr float kDeadzone = 0.14f;
                if (norm > kDeadzone) {
                    const float s = (norm - kDeadzone) / (1.0f - kDeadzone);
                    joyX_ = (dx / dist) * s;
                    joyY_ = (dy / dist) * s;
                } else {
                    joyX_ = joyY_ = 0.0f;
                }
            } else {
                joyPointerId_ = -1;
                joyBaseCx_ = joyRestCx_;
                joyBaseCy_ = joyRestCy_;
                joyX_ = joyY_ = 0.0f;
            }
            return out;
        }
    } else if (joyPointerId_ >= 0 && pointerId == joyPointerId_ && action >= 2) {
        joyPointerId_ = -1;
        joyBaseCx_ = joyRestCx_;
        joyBaseCy_ = joyRestCy_;
        joyX_ = joyY_ = 0.0f;
    }

    // 3. Discreet corner controls
    if (action == 0) {
        if (inField) {
            if (btnSys_.contains(px, py)) { modal_ = AndroidModal::System; deleteConfirmSlot_ = -1; return out; }
            if (btnAuto_.contains(px, py)) { out.toggleAutoBattle = true; return out; }
            if (minimapRect_.contains(px, py)) { modal_ = AndroidModal::Map; return out; }
            if (btnQuest_.contains(px, py)) { modal_ = AndroidModal::Quest; return out; }
            if (btnMenu_.contains(px, py)) { out.menuPressed = true; return out; }
            if (btnSpeed_.contains(px, py)) { out.cycleSpeed = true; return out; }
            if (btnAtk_.contains(px, py)) { out.attackPressed = true; return out; }
            if (btnPage_.contains(px, py)) { out.togglePage = true; return out; }
            for (int i = 0; i < 6; ++i) {
                if (slotRects_[static_cast<size_t>(i)].contains(px, py)) { out.castSlot = i; return out; }
            }
            for (int i = 0; i < 3; ++i) {
                if (partyRects_[static_cast<size_t>(i)].contains(px, py) && snap.party[static_cast<size_t>(i)].present) {
                    out.switchParty = i;
                    return out;
                }
            }
        } else {
            // Only show discreet SYS on Title and SKIP on skippable Cutscene; pass all other touches straight through.
            if (snap.mode == native::AppMode::Title && btnMenuSys_.contains(px, py)) {
                modal_ = AndroidModal::System;
                deleteConfirmSlot_ = -1;
                return out;
            }
            if (inCutscene && snap.choices.empty()) {
                if (!snap.dialogText.empty() && btnNext_.contains(px, py)) { out.advanceDialog = true; return out; }
                if (btnSkip_.contains(px, py)) {
                    out.skipCutscene = snap.cutsceneSkippable;
                    return out;
                }
            }
        }
    }

    // 4. Route touches outside discreet buttons directly to GameApp::handleScreenTouch()
    if (!inField && (action == 0 || pointerId == gameTouchPointerId_)) {
        if (action == 0) gameTouchPointerId_ = pointerId;
        float lx = 0.0f, ly = 0.0f;
        screenToLogical(px, py, lx, ly);
        out.passTouchToGame = true;
        out.gameTouchAction = action;
        out.gameLogicalX = lx;
        out.gameLogicalY = ly;
        if (action >= 2) gameTouchPointerId_ = -1;
    }

    return out;
}

void AndroidHud::render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                        const native::HudSnapshot& snap,
                        const std::array<native::SaveSlotSummary, 4>& saveSummaries,
                        int ffSpeed, int viewportMode,
                        int activeSlot, const std::array<bool, 4>& slotExists,
                        const std::string& toast) {
    const int ts = uiScaleFor(screenH_);
    const int tsSm = std::max(1, ts - 1);
    const uint8_t alpha = hudAlpha(224);
    const bool inField = (snap.mode == native::AppMode::Gameplay);
    const bool inCutscene = (snap.mode == native::AppMode::Cutscene);

    auto drawBtn = [&](const RectF& rc, const std::string& label, bool accent = false) {
        Color4 bg = accent ? kAccent : kElevated;
        bg.a = alpha;
        Color4 bd = accent ? kText : kBorder;
        bd.a = alpha;
        r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, bd, 1.5f);
        r.drawTextCentered(rc.cx(), rc.cy() - 4.0f * static_cast<float>(tsSm), tsSm, label,
                           accent ? kOnAccent : kText);
    };

    if (inField) {
        // 3-Member Interactive Party Strip
        int lastPresent = -1;
        for (int i = 0; i < 3; ++i) {
            const auto& m = snap.party[static_cast<size_t>(i)];
            if (!m.present) continue;
            lastPresent = i;
            const RectF& rc = partyRects_[static_cast<size_t>(i)];
            const bool critical = (m.maxHp > 0 && m.hp * 4 < m.maxHp);
            Color4 border = m.active ? kAccent : (critical ? kDanger : kBorder);
            border.a = alpha;
            Color4 bg = kSurface;
            bg.a = static_cast<uint8_t>(std::min(238, alpha + 10));
            r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, border, m.active ? 2.5f : 1.5f);

            const float pSz = rc.h - 10.0f;
            assets.drawMiniPortrait(r, m.portraitIdx, m.active, rc.x + 5.0f, rc.y + 5.0f, pSz, pSz);
            const float tx = rc.x + pSz + 10.0f;
            const float bw = rc.w - pSz - 16.0f;

            char title[48];
            std::snprintf(title, sizeof(title), "Lv%d %s", m.level, m.name.substr(0, 10).c_str());
            r.drawText(tx, rc.y + 5.0f, tsSm, title, kText);

            const float hpFrac = m.maxHp > 0 ? std::clamp(static_cast<float>(m.hp) / m.maxHp, 0.0f, 1.0f) : 0.0f;
            const float mpFrac = m.maxMp > 0 ? std::clamp(static_cast<float>(m.mp) / m.maxMp, 0.0f, 1.0f) : 0.0f;
            const float barY = rc.y + rc.h * 0.44f;
            r.drawRect(tx, barY, bw, 8.0f, kBg);
            r.drawRect(tx, barY, bw * hpFrac, 8.0f, kHpRed);
            r.drawRect(tx, barY + 11.0f, bw, 6.0f, kBg);
            r.drawRect(tx, barY + 11.0f, bw * mpFrac, 6.0f, kMpBlue);
            if (m.nextExp > 0) {
                const float expFrac = std::clamp(static_cast<float>(m.exp) / static_cast<float>(m.nextExp), 0.0f, 1.0f);
                r.drawRect(tx, barY + 20.0f, bw, 4.0f, kBg);
                r.drawRect(tx, barY + 20.0f, bw * expFrac, 4.0f, kExpGold);
            }
        }

        // Active Timed Buff/Debuff Chips (hidden when empty)
        if (!snap.activeBuffs.empty() && lastPresent >= 0) {
            const float startY = partyRects_[static_cast<size_t>(lastPresent)].y +
                                 partyRects_[static_cast<size_t>(lastPresent)].h + 8.0f;
            float cx = partyRects_[0].x;
            float cy = startY;
            const int maxChips = std::min(6, static_cast<int>(snap.activeBuffs.size()));
            for (int i = 0; i < maxChips; ++i) {
                const auto& ef = snap.activeBuffs[static_cast<size_t>(i)];
                const float chipW = partyRects_[0].w * 0.48f;
                const float chipH = 26.0f;
                Color4 bd = ef.isDebuff ? kDanger : kAccent; bd.a = alpha;
                Color4 bg = kSurface; bg.a = alpha;
                r.drawBevelPanel(cx, cy, chipW, chipH, bg, bd, 1.5f);
                char txt[32];
                std::snprintf(txt, sizeof(txt), "%.8s %ds", ef.name.c_str(), ef.remainingSec);
                r.drawText(cx + 4.0f, cy + 6.0f, 1, txt, ef.isDebuff ? kDanger : kText);
                const float f = std::clamp(ef.ratio, 0.0f, 1.0f);
                r.drawRect(cx + 2.0f, cy + chipH - 4.0f, (chipW - 4.0f) * f, 2.5f, ef.isDebuff ? kDanger : kAccent);
                if ((i & 1) == 0) cx += chipW + 6.0f;
                else { cx = partyRects_[0].x; cy += chipH + 4.0f; }
            }
        }

        // Live Minimap
        r.drawBevelPanel(minimapRect_.x - 2, minimapRect_.y - 2, minimapRect_.w + 4, minimapRect_.h + 4,
                         kSurface, kBorder, 2.0f);
        assets.drawMinimapTerrain(r, map, minimapRect_.x, minimapRect_.y, minimapRect_.w, minimapRect_.h);
        if (map.width > 0 && map.height > 0) {
            const int actIdx = std::clamp(snap.activePartyIdx, 0, 2);
            const float heroTileX = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldX) / 16.0f;
            const float heroTileY = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldY) / 16.0f;
            const float hx = minimapRect_.x + (heroTileX / map.width) * minimapRect_.w;
            const float hy = minimapRect_.y + (heroTileY / map.height) * minimapRect_.h;
            r.drawCircle(hx, hy, 4.5f, kAccent, 12);
        }

        // Top-right quick buttons
        char spdBuf[16];
        std::snprintf(spdBuf, sizeof(spdBuf), "%dx", ffSpeed);
        drawBtn(btnAuto_, "AUTO", snap.autoBattle);
        drawBtn(btnSpeed_, spdBuf, ffSpeed > 1);
        drawBtn(btnSys_, "SYS");
        drawBtn(btnQuest_, "QUEST");
        drawBtn(btnMenu_, "MENU");

        // Virtual Joystick
        Color4 ringC = kBorder; ringC.a = hudAlpha(165);
        Color4 fillC = kBg; fillC.a = hudAlpha(115);
        Color4 knobC = (joyPointerId_ >= 0) ? kAccent : kElevated; knobC.a = hudAlpha(215);
        r.drawCircle(joyBaseCx_, joyBaseCy_, joyRadius_, fillC, 28);
        r.drawRing(joyBaseCx_, joyBaseCy_, joyRadius_ - 4.0f, joyRadius_, ringC, 28);
        r.drawCircle(joyBaseCx_ + joyX_ * joyRadius_ * 0.55f,
                     joyBaseCy_ + joyY_ * joyRadius_ * 0.55f,
                     joyRadius_ * 0.36f, knobC, 22);

        // ATK & B buttons
        Color4 atkBg = kAccent; atkBg.a = hudAlpha(215);
        Color4 backBg = kElevated; backBg.a = hudAlpha(205);
        r.drawCircle(btnAtk_.cx(), btnAtk_.cy(), btnAtk_.w * 0.5f, atkBg, 28);
        r.drawRing(btnAtk_.cx(), btnAtk_.cy(), btnAtk_.w * 0.5f - 3.0f, btnAtk_.w * 0.5f, kText, 28);
        r.drawTextCentered(btnAtk_.cx(), btnAtk_.cy() - 4.0f * static_cast<float>(ts), ts, "ATK", kOnAccent);

        r.drawCircle(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f, backBg, 24);
        r.drawRing(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f - 2.5f, btnBack_.w * 0.5f, kBorder, 24);
        r.drawTextCentered(btnBack_.cx(), btnBack_.cy() - 4.0f * static_cast<float>(tsSm), tsSm, "B", kText);

        // Page toggle & 3x2 Quick-Slots
        drawBtn(btnPage_, snap.shortcutPage == 0 ? "PG A" : "PG B");
        for (int i = 0; i < 6; ++i) {
            const RectF& rc = slotRects_[static_cast<size_t>(i)];
            const auto& s = snap.slots[static_cast<size_t>(i)];
            Color4 bg = kSurface; bg.a = alpha;
            Color4 bd = s.occupied ? kAccent : kBorder; bd.a = alpha;
            r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, bd, 2.0f);
            if (!s.occupied) continue;
            const bool dimmed = s.lowMp || (s.kind == 2 && s.itemCount == 0);
            if (s.kind == 1) assets.drawSkillIcon(r, s.iconAtlasIdx, rc.x + 4, rc.y + 4, rc.w - 8, rc.h - 8, dimmed);
            else if (s.kind == 2) assets.drawItemIcon(r, s.iconAtlasIdx, rc.x + 4, rc.y + 4, rc.w - 8, rc.h - 8, dimmed);
            if (s.cooldownRatio > 0.01f) {
                const float ch = (rc.h - 4) * std::clamp(s.cooldownRatio, 0.0f, 1.0f);
                r.drawRect(rc.x + 2, rc.y + rc.h - 2 - ch, rc.w - 4, ch, {0, 0, 0, 175});
                char cd[16];
                std::snprintf(cd, sizeof(cd), "%.0f", std::ceil(s.cooldownSec));
                r.drawTextCenteredShadowed(rc.cx(), rc.cy() - 4.0f * static_cast<float>(ts), ts, cd, kText);
            }
            if (s.kind == 2 && s.itemCount >= 0) {
                char cnt[16];
                if (s.itemCount > 999) std::snprintf(cnt, sizeof(cnt), "999+");
                else std::snprintf(cnt, sizeof(cnt), "x%d", s.itemCount);
                r.drawTextShadowed(rc.x + 4, rc.y + rc.h - 9.0f * static_cast<float>(tsSm),
                                   tsSm, cnt, s.itemCount == 0 ? kDanger : kText);
            }
        }
    } else {
        // Non-gameplay screens: discreet non-overlapping corner triggers
        if (snap.mode == native::AppMode::Title) drawBtn(btnMenuSys_, "SYS");
        if (inCutscene && snap.choices.empty()) {
            if (!snap.dialogText.empty()) drawBtn(btnNext_, "NEXT", true);
            r.drawBevelPanel(btnSkip_.x, btnSkip_.y, btnSkip_.w, btnSkip_.h,
                             snap.cutsceneSkippable ? kElevated : kSurface,
                             snap.cutsceneSkippable ? kBorder : kMuted, 1.5f);
            r.drawTextCentered(btnSkip_.cx(), btnSkip_.cy() - 4.0f * static_cast<float>(tsSm), tsSm,
                               snap.cutsceneSkippable ? "SKIP" : "LOCKED",
                               snap.cutsceneSkippable ? kText : kMuted);
        }
    }

    if (modal_ == AndroidModal::Help) {
        const float mw = std::min(screenW_ * 0.86f, 940.0f);
        const float mh = std::min(screenH_ * 0.84f, 580.0f);
        const float mx = (screenW_ - mw) * 0.5f, my = (screenH_ - mh) * 0.5f;
        r.drawRect(0, 0, screenW_, screenH_, {0, 0, 0, 165});
        r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 2.5f);
        r.drawText(mx + 20, my + 24, tsSm, "PAUSE HELP", kAccent);
        r.drawBevelPanel(mx + mw - 122, my + 12, 108, 48, kElevated, kBorder, 1.5f);
        r.drawTextCentered(mx + mw - 68, my + 28, tsSm, "CLOSE", kText);
        const char* lines[] = {
            "Tap a portrait to inspect a hero.",
            "Status: tap + to spend one point.",
            "Equip: select an item, then USE / EQ.",
            "Drop: choose a quantity, then confirm.",
            "Skills: select a skill to learn or upgrade.",
            "Tap a learned leader skill to set a slot.",
            "Party: tap a living member to lead.",
            "System: use the arrows to pick a save slot."
        };
        const float step = (mh - 76) / 8;
        int size = ts;
        for (const auto* line : lines)
            while (size > 1 && (r.measureText(line, size) > mw - 32 || size * 10 > step)) --size;
        for (int i = 0; i < 8; ++i)
            r.drawText(mx + 16, my + 68 + i * step, size, lines[i], kText);
    } else if (modal_ == AndroidModal::System) {
        renderSystemModal(r, ffSpeed, viewportMode, snap.languageId, activeSlot, slotExists, saveSummaries);
    } else if (modal_ == AndroidModal::Quest) {
        renderQuestModal(r, snap);
    } else if (modal_ == AndroidModal::Map) {
        renderMapModal(r, assets, map, snap);
    }

    if (!toast.empty()) {
        const float tw = static_cast<float>(r.measureText(toast, ts) + 32);
        const float tx = (static_cast<float>(screenW_) - tw) * 0.5f;
        r.drawBevelPanel(tx, static_cast<float>(safeT_) + 14.0f, tw, 40.0f, kSurface, kAccent, 2.0f);
        r.drawTextCentered(static_cast<float>(screenW_) * 0.5f, static_cast<float>(safeT_) + 26.0f, ts, toast, kText);
    }
}

void AndroidHud::renderSystemModal(Gpu2dRenderer& r, int ffSpeed, int viewportMode, int languageId,
                                   int activeSlot, const std::array<bool, 4>& slotExists,
                                   const std::array<native::SaveSlotSummary, 4>& saveSummaries) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.86f, 940.0f), mh = std::min(fh * 0.84f, 580.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = uiScaleFor(screenH_);
    const int tsSm = std::max(1, ts - 1);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 165});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 2.5f);
    r.drawText(mx + 22.0f, my + 22.0f, ts, "SYSTEM & SAVE STATES", kAccent);
    r.drawBevelPanel(mx + mw - 122.0f, my + 12.0f, 108.0f, 48.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 68.0f, my + 28.0f, tsSm, "CLOSE", kText);

    float y = my + 78.0f;
    const float btnW = (mw - 64.0f) * 0.25f;
    for (int i = 0; i < 4; ++i) {
        const bool sel = (i == activeSlot);
        const auto& sm = saveSummaries[static_cast<size_t>(i)];
        const bool ex = sm.exists || slotExists[static_cast<size_t>(i)];
        const float sx = mx + 20.0f + static_cast<float>(i) * (btnW + 8.0f);
        r.drawBevelPanel(sx, y, btnW, 50.0f, sel ? kAccent : kElevated, kBorder, 1.5f);
        char lbl[32];
        if (sm.exists) std::snprintf(lbl, sizeof(lbl), "S%d Lv.%d", i + 1, sm.heroLevel);
        else std::snprintf(lbl, sizeof(lbl), "S%d%s", i + 1, ex ? "*" : " Empty");
        r.drawTextCentered(sx + btnW * 0.5f, y + 17.0f, tsSm, lbl, sel ? kOnAccent : kText);
    }

    y += 60.0f;
    const float actW = (mw - 56.0f) / 3.0f;
    r.drawBevelPanel(mx + 20.0f, y, actW, 50.0f, kElevated, kAccent, 1.5f);
    r.drawTextCentered(mx + 20.0f + actW * 0.5f, y + 17.0f, tsSm, "SAVE", kText);
    r.drawBevelPanel(mx + 28.0f + actW, y, actW, 50.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 28.0f + actW * 1.5f, y + 17.0f, tsSm, "LOAD", kText);
    r.drawBevelPanel(mx + 36.0f + actW * 2.0f, y, actW, 50.0f,
                     deleteConfirmSlot_ == activeSlot ? kDanger : kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 36.0f + actW * 2.5f, y + 17.0f, tsSm,
                       deleteConfirmSlot_ == activeSlot ? "CONFIRM" : "DELETE",
                       deleteConfirmSlot_ == activeSlot ? kOnAccent : kDanger);

    y += 68.0f;
    const float vpW = (mw - 48.0f) * 0.5f;
    r.drawBevelPanel(mx + 20.0f, y, vpW, 50.0f, viewportMode == 0 ? kAccent : kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 20.0f + vpW * 0.5f, y + 17.0f, tsSm, "VIEW: WIDE FILL",
                       viewportMode == 0 ? kOnAccent : kText);
    r.drawBevelPanel(mx + 28.0f + vpW, y, vpW, 50.0f, viewportMode == 1 ? kAccent : kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 28.0f + vpW * 1.5f, y + 17.0f, tsSm, "VIEW: 3:2 FIT",
                       viewportMode == 1 ? kOnAccent : kText);

    y += 62.0f;
    char spd[24], opa[24];
    std::snprintf(spd, sizeof(spd), "SPEED %dx", ffSpeed);
    std::snprintf(opa, sizeof(opa), "HUD %d%%", opacityPct_);
    r.drawBevelPanel(mx + 20.0f, y, actW, 50.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 20.0f + actW * 0.5f, y + 17.0f, tsSm, spd, kText);
    r.drawBevelPanel(mx + 28.0f + actW, y, actW, 50.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 28.0f + actW * 1.5f, y + 17.0f, tsSm,
                       languageId == 1 ? "LANG: FR" : "LANG: EN", kText);
    r.drawBevelPanel(mx + 36.0f + actW * 2.0f, y, actW, 50.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 36.0f + actW * 2.5f, y + 17.0f, tsSm, opa, kText);

    y += 64.0f;
    r.drawBevelPanel(mx + 20.0f, y, mw - 40.0f, 50.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw * 0.5f, y + 17.0f, tsSm, "RE-IMPORT APK / ASSETS", kMuted);
}

void AndroidHud::renderQuestModal(Gpu2dRenderer& r, const native::HudSnapshot& snap) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.86f, 940.0f), mh = std::min(fh * 0.84f, 580.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = std::max(1, uiScaleFor(screenH_) - 1);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 165});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 2.5f);
    r.drawText(mx + 22.0f, my + 22.0f, ts + 1, "QUEST JOURNAL", kAccent);
    r.drawBevelPanel(mx + mw - 122.0f, my + 12.0f, 108.0f, 48.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 68.0f, my + 28.0f, ts, "CLOSE", kText);

    if (snap.quests.empty()) {
        r.drawTextCentered(mx + mw * 0.5f, my + mh * 0.5f - 10.0f, ts + 1, "No active quests.", kText);
        r.drawTextCentered(mx + mw * 0.5f, my + mh * 0.5f + 22.0f, ts, "Speak with villagers to begin.", kMuted);
        return;
    }
    const int idx = std::clamp(selectedQuestIdx_, 0, static_cast<int>(snap.quests.size()) - 1);
    const float lw = mw * 0.36f;
    for (int i = 0; i < static_cast<int>(snap.quests.size()) && i < 8; ++i) {
        const bool sel = (i == idx);
        r.drawBevelPanel(mx + 18.0f, my + 74.0f + static_cast<float>(i) * 52.0f, lw, 46.0f,
                         sel ? kAccent : kElevated, kBorder, 1.5f);
        r.drawText(mx + 28.0f, my + 90.0f + static_cast<float>(i) * 52.0f, ts,
                   snap.quests[static_cast<size_t>(i)].title.substr(0, 22), sel ? kOnAccent : kText);
    }

    const auto& q = snap.quests[static_cast<size_t>(idx)];
    const float dx = mx + lw + 36.0f;
    float dy = my + 78.0f;
    r.drawText(dx, dy, ts + 1, q.title, kAccent); dy += 30.0f;
    if (!q.area.empty()) { r.drawText(dx, dy, ts, "Area: " + q.area, kMuted); dy += 24.0f; }
    if (!q.npc.empty()) { r.drawText(dx, dy, ts, "NPC: " + q.npc, kMuted); dy += 28.0f; }
    char line[128];
    std::snprintf(line, sizeof(line), "%s (%d/%d)%s", q.objective.c_str(), q.current, q.required,
                  q.complete ? " [DONE]" : "");
    r.drawText(dx, dy, ts, line, q.complete ? kAccent : kText);
    dy += 26.0f;
    if (!q.dropSource.empty()) {
        r.drawText(dx, dy, ts, "Drop: " + q.dropSource, kMuted);
        dy += 26.0f;
    }
    if (!q.summary.empty()) {
        r.drawText(dx, dy, ts, q.summary.substr(0, 56), kText);
    }
}

void AndroidHud::renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                                const native::HudSnapshot& snap) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.86f, 940.0f), mh = std::min(fh * 0.84f, 580.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = std::max(1, uiScaleFor(screenH_) - 1);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 165});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 2.5f);
    r.drawText(mx + 22.0f, my + 22.0f, ts + 1, "MAP OVERVIEW", kAccent);
    r.drawBevelPanel(mx + mw - 122.0f, my + 12.0f, 108.0f, 48.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 68.0f, my + 28.0f, ts, "CLOSE", kText);

    const float mapX = mx + 20.0f, mapY = my + 72.0f;
    const float mapW = mw - 40.0f, mapH = mh - 150.0f;
    r.drawBevelPanel(mapX - 2, mapY - 2, mapW + 4, mapH + 4, kBg, kBorder, 2.0f);
    assets.drawMinimapTerrain(r, map, mapX, mapY, mapW, mapH);
    if (map.width > 0 && map.height > 0) {
        for (const auto& mk : snap.markers) {
            const float px = mapX + (static_cast<float>(mk.tileX) / map.width) * mapW;
            const float py = mapY + (static_cast<float>(mk.tileY) / map.height) * mapH;
            const Color4 mc = (mk.kind == 0) ? Color4{80, 210, 235, 255}
                            : (mk.kind == 3 ? Color4{95, 225, 115, 255} : kAccent);
            r.drawCircle(px, py, 6.0f, mc, 14);
        }
        const int actIdx = std::clamp(snap.activePartyIdx, 0, 2);
        const float heroTileX = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldX) / 16.0f;
        const float heroTileY = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldY) / 16.0f;
        const float hx = mapX + (heroTileX / map.width) * mapW;
        const float hy = mapY + (heroTileY / map.height) * mapH;
        r.drawCircle(hx, hy, 7.0f, {255, 255, 255, 255}, 14);
        r.drawCircle(hx, hy, 4.5f, kHpRed, 14);
    }

    r.drawBevelPanel(mx + mw - 196.0f, my + mh - 64.0f, 176.0f, 50.0f, kAccent, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 108.0f, my + mh - 46.0f, ts, "WORLD MAP", kOnAccent);
}

} // namespace inotia3::android
