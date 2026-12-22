#include "android_hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace inotia3::android {

namespace {

// Carnia Forged-Iron palette (from DESIGN.md)
constexpr Color4 kBg      {20,  17,  15,  240}; // #14110F
constexpr Color4 kSurface {33,  28,  24,  238}; // #211C18
constexpr Color4 kElevated{45,  38,  32,  242}; // #2D2620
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
    float f = static_cast<float>(std::clamp(opacityPct_, 40, 100)) / 100.0f;
    if (gamepadActive_) f *= 0.35f;
    return static_cast<uint8_t>(std::clamp(base * f, 20.0f, 255.0f));
}

void AndroidHud::setOpacityPercent(int pct) {
    if (pct <= 65) opacityPct_ = 60;
    else if (pct <= 85) opacityPct_ = 80;
    else opacityPct_ = 100;
}

void AndroidHud::setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, int scaleMode) {
    screenW_ = std::max(1, w);
    screenH_ = std::max(1, h);
    safeL_ = std::max(0, safeL);
    safeT_ = std::max(0, safeT);
    safeR_ = std::max(0, safeR);
    safeB_ = std::max(0, safeB);
    recomputeLayout(scaleMode);
}

void AndroidHud::recomputeLayout(int scaleMode) {
    const float fw = static_cast<float>(screenW_);
    const float fh = static_cast<float>(screenH_);
    const float sl = static_cast<float>(safeL_) + 12.0f;
    const float st = static_cast<float>(safeT_) + 12.0f;
    const float sr = fw - static_cast<float>(safeR_) - 12.0f;
    const float sb = fh - static_cast<float>(safeB_) - 12.0f;

    // 480x320 game viewport
    if (scaleMode == 3) { // Full stretch
        vp_ = {0, 0, screenW_, screenH_};
    } else if (scaleMode == 1) { // Integer
        int k = std::max(1, std::min(screenW_ / 480, screenH_ / 320));
        vp_.w = 480 * k;
        vp_.h = 320 * k;
        vp_.x = (screenW_ - vp_.w) / 2;
        vp_.y = (screenH_ - vp_.h) / 2;
    } else { // CrispFit / SmoothFit (3:2)
        float sx = fw / 480.0f;
        float sy = fh / 320.0f;
        float s = std::min(sx, sy);
        vp_.w = static_cast<int>(std::round(480.0f * s));
        vp_.h = static_cast<int>(std::round(320.0f * s));
        vp_.x = (screenW_ - vp_.w) / 2;
        vp_.y = (screenH_ - vp_.h) / 2;
    }

    // Joystick (bottom-left)
    joyRadius_ = std::clamp(fh * 0.145f, 64.0f, 130.0f);
    joyBaseCx_ = sl + joyRadius_ + 18.0f;
    joyBaseCy_ = sb - joyRadius_ - 14.0f;

    // Party cards (top-left)
    float cardW = std::clamp(fw * 0.155f, 150.0f, 250.0f);
    float cardH = std::clamp(fh * 0.082f, 46.0f, 76.0f);
    for (int i = 0; i < 3; ++i) {
        partyRects_[i] = {sl, st + i * (cardH + 6.0f), cardW, cardH};
    }

    // Minimap & top-right quick buttons
    float mmW = std::clamp(fw * 0.125f, 118.0f, 200.0f);
    float mmH = mmW * 0.68f;
    minimapRect_ = {sr - mmW, st, mmW, mmH};

    float qbW = std::clamp(fw * 0.062f, 62.0f, 108.0f);
    float qbH = std::clamp(fh * 0.056f, 34.0f, 52.0f);
    float qbY = st + mmH + 8.0f;
    btnSys_   = {sr - qbW, qbY, qbW, qbH};
    btnSpeed_ = {sr - qbW * 2 - 6.0f, qbY, qbW, qbH};
    btnMenu_  = {sr - qbW, qbY + qbH + 6.0f, qbW, qbH};
    btnQuest_ = {sr - qbW * 2 - 6.0f, qbY + qbH + 6.0f, qbW, qbH};

    // Right-bottom: Attack + Back + 3x2 skill grid
    float atkSize = std::clamp(fh * 0.15f, 74.0f, 132.0f);
    btnAtk_ = {sr - atkSize, sb - atkSize, atkSize, atkSize};
    float backSize = atkSize * 0.58f;
    btnBack_ = {sr - backSize, btnAtk_.y - backSize - 10.0f, backSize, backSize};

    float slotSz = std::clamp(fh * 0.105f, 52.0f, 92.0f);
    float slotGap = 8.0f;
    float gridRight = btnAtk_.x - 14.0f;
    for (int i = 0; i < 6; ++i) {
        int col = i % 3;
        int row = i / 3;
        float x = gridRight - (3 - col) * slotSz - (2 - col) * slotGap;
        float y = sb - (2 - row) * slotSz - (1 - row) * slotGap;
        slotRects_[i] = {x, y, slotSz, slotSz};
    }
    btnPage_ = {slotRects_[0].x, slotRects_[0].y - qbH - 6.0f, slotSz * 1.6f, qbH};

    // Cutscene controls
    float cw = std::clamp(fw * 0.12f, 120.0f, 200.0f);
    float ch = std::clamp(fh * 0.08f, 44.0f, 68.0f);
    btnNext_ = {sr - cw, sb - ch, cw, ch};
    btnSkip_ = {sr - cw, st, cw, ch * 0.85f};
}

void AndroidHud::screenToGame(float px, float py, int& gx, int& gy) const {
    float rx = (px - static_cast<float>(vp_.x)) / static_cast<float>(std::max(1, vp_.w));
    float ry = (py - static_cast<float>(vp_.y)) / static_cast<float>(std::max(1, vp_.h));
    gx = std::clamp(static_cast<int>(rx * 480.0f), 0, 479);
    gy = std::clamp(static_cast<int>(ry * 320.0f), 0, 319);
}

AndroidHudAction AndroidHud::handleTouch(int pointerId, int action, float px, float py,
                                         const GameUiSnapshot& uiSnap, bool inField, bool inCutscene,
                                         int activeSlot, const std::array<bool, 4>& slotExists,
                                         const LivePartyState& party) {
    AndroidHudAction out;
    gamepadActive_ = false;
    activeSlot_ = activeSlot;

    // 1. Handle active modal first
    if (modal_ != AndroidModal::None) {
        if (action == 0) {
            const float fw = static_cast<float>(screenW_);
            const float fh = static_cast<float>(screenH_);
            const float mw = std::min(fw * 0.84f, 920.0f);
            const float mh = std::min(fh * 0.82f, 560.0f);
            const float mx = (fw - mw) * 0.5f;
            const float my = (fh - mh) * 0.5f;
            RectF closeBtn{mx + mw - 110.0f, my + 12.0f, 96.0f, 42.0f};
            if (closeBtn.contains(px, py) || !RectF{mx, my, mw, mh}.contains(px, py)) {
                closeModal();
                return out;
            }
            if (modal_ == AndroidModal::System) {
                float y = my + 74.0f;
                float btnW = (mw - 60.0f) * 0.25f;
                for (int i = 0; i < 4; ++i) {
                    RectF sr{mx + 20.0f + i * (btnW + 6.0f), y, btnW, 44.0f};
                    if (sr.contains(px, py)) { activeSlot_ = i; out.selectSlot = i; deleteConfirmSlot_ = -1; return out; }
                }
                y += 54.0f;
                float actW = (mw - 56.0f) / 3.0f;
                if (RectF{mx + 20.0f, y, actW, 46.0f}.contains(px, py)) { out.saveSlot = activeSlot_; deleteConfirmSlot_ = -1; return out; }
                if (RectF{mx + 28.0f + actW, y, actW, 46.0f}.contains(px, py)) { out.loadSlot = activeSlot_; deleteConfirmSlot_ = -1; return out; }
                if (RectF{mx + 36.0f + actW * 2, y, actW, 46.0f}.contains(px, py)) {
                    if (slotExists[activeSlot_]) {
                        if (deleteConfirmSlot_ == activeSlot_) { out.deleteSlot = activeSlot_; deleteConfirmSlot_ = -1; }
                        else deleteConfirmSlot_ = activeSlot_;
                    }
                    return out;
                }
                y += 66.0f;
                for (int i = 0; i < 4; ++i) {
                    RectF mr{mx + 20.0f + i * (btnW + 6.0f), y, btnW, 44.0f};
                    if (mr.contains(px, py)) { out.setScaleMode = i; return out; }
                }
                y += 58.0f;
                float oW = (mw - 56.0f) / 3.0f;
                if (RectF{mx + 20.0f, y, oW, 44.0f}.contains(px, py)) { out.cycleSpeed = true; return out; }
                if (RectF{mx + 28.0f + oW, y, oW, 44.0f}.contains(px, py)) { out.cycleLanguage = true; return out; }
                if (RectF{mx + 36.0f + oW * 2, y, oW, 44.0f}.contains(px, py)) {
                    int next = (opacityPct_ == 60) ? 80 : ((opacityPct_ == 80) ? 100 : 60);
                    setOpacityPercent(next);
                    out.setOpacityPct = opacityPct_;
                    return out;
                }
                y += 60.0f;
                if (RectF{mx + 20.0f, y, mw - 40.0f, 46.0f}.contains(px, py)) {
                    out.reimportAssets = true;
                    return out;
                }
            } else if (modal_ == AndroidModal::Quest) {
                int listCount = static_cast<int>(party.quests.size());
                float rowH = 44.0f;
                for (int i = 0; i < listCount && i < 8; ++i) {
                    if (RectF{mx + 18.0f, my + 70.0f + i * (rowH + 4.0f), mw * 0.36f, rowH}.contains(px, py)) {
                        selectedQuestIdx_ = i;
                        return out;
                    }
                }
            } else if (modal_ == AndroidModal::Map) {
                if (RectF{mx + mw - 180.0f, my + mh - 62.0f, 160.0f, 46.0f}.contains(px, py)) {
                    out.openWorldMap = true;
                    closeModal();
                    return out;
                }
            }
        }
        return out;
    }

    // 2. Joystick tracking (field only)
    if (inField) {
        if (action == 0 && joyPointerId_ < 0) {
            float dx = px - joyBaseCx_;
            float dy = py - joyBaseCy_;
            if (dx * dx + dy * dy <= (joyRadius_ * 1.45f) * (joyRadius_ * 1.45f)) {
                joyPointerId_ = pointerId;
                float dist = std::sqrt(dx * dx + dy * dy);
                float maxR = joyRadius_ * 0.85f;
                if (dist > 8.0f) {
                    float s = std::min(dist, maxR) / maxR;
                    joyX_ = (dx / dist) * s;
                    joyY_ = (dy / dist) * s;
                } else {
                    joyX_ = joyY_ = 0.0f;
                }
                return out;
            }
        } else if (pointerId == joyPointerId_) {
            if (action == 1) {
                float dx = px - joyBaseCx_;
                float dy = py - joyBaseCy_;
                float dist = std::sqrt(dx * dx + dy * dy);
                float maxR = joyRadius_ * 0.85f;
                if (dist > 8.0f) {
                    float s = std::min(dist, maxR) / maxR;
                    joyX_ = (dx / dist) * s;
                    joyY_ = (dy / dist) * s;
                } else {
                    joyX_ = joyY_ = 0.0f;
                }
            } else {
                joyPointerId_ = -1;
                joyX_ = joyY_ = 0.0f;
            }
            return out;
        }
    } else if (joyPointerId_ >= 0 && pointerId == joyPointerId_ && action >= 2) {
        joyPointerId_ = -1;
        joyX_ = joyY_ = 0.0f;
    }

    // 3. Common corner buttons
    if (action == 0) {
        if (btnSys_.contains(px, py)) { modal_ = AndroidModal::System; deleteConfirmSlot_ = -1; return out; }
        if (inCutscene) {
            if (btnNext_.contains(px, py)) { out.advanceDialog = true; return out; }
            if (btnSkip_.contains(px, py)) { out.skipCutscene = true; return out; }
        }
        if (inField) {
            if (minimapRect_.contains(px, py)) { modal_ = AndroidModal::Map; return out; }
            if (btnQuest_.contains(px, py)) { modal_ = AndroidModal::Quest; return out; }
            if (btnMenu_.contains(px, py)) { out.menuPressed = true; return out; }
            if (btnSpeed_.contains(px, py)) { out.cycleSpeed = true; return out; }
            if (btnAtk_.contains(px, py)) { out.attackPressed = true; return out; }
            if (btnBack_.contains(px, py)) { out.backPressed = true; return out; }
            if (btnPage_.contains(px, py)) { out.togglePage = true; return out; }
            for (int i = 0; i < 6; ++i) {
                if (slotRects_[i].contains(px, py)) { out.castSlot = i; return out; }
            }
            for (int i = 0; i < 3; ++i) {
                if (partyRects_[i].contains(px, py) && i < static_cast<int>(party.members.size()) && party.members[i].present) {
                    out.switchParty = i;
                    return out;
                }
            }
        } else {
            if (btnBack_.contains(px, py)) { out.backPressed = true; return out; }
        }
    }

    // 4. Direct touch passthrough to libgame.so in menus/shops/dialogs/cutscenes
    if (!inField && (action == 0 || pointerId == gameTouchPointerId_)) {
        if (action == 0) gameTouchPointerId_ = pointerId;
        int gx = 0, gy = 0;
        screenToGame(px, py, gx, gy);
        out.passTouchToGame = true;
        out.gameTouchAction = action;
        out.gameTouchX = gx;
        out.gameTouchY = gy;
        if (action >= 2) gameTouchPointerId_ = -1;
    }

    (void)uiSnap;
    return out;
}

void AndroidHud::render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                        const LivePartyState& party, const GameUiSnapshot& uiSnap,
                        bool inField, bool inCutscene, bool skippable,
                        int ffSpeed, int scaleMode, int languageId,
                        int activeSlot, const std::array<bool, 4>& slotExists,
                        const std::string& toast) {
    const int ts = uiScaleFor(screenH_);
    const uint8_t alpha = hudAlpha(220);

    if (inField) {
        // Party Cards
        for (int i = 0; i < 3 && i < static_cast<int>(party.members.size()); ++i) {
            const auto& m = party.members[i];
            if (!m.present) continue;
            const RectF& rc = partyRects_[i];
            Color4 border = m.active ? kAccent : kBorder;
            border.a = alpha;
            Color4 bg = kSurface; bg.a = static_cast<uint8_t>(std::min(230, alpha + 10));
            r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, border, m.active ? 2.5f : 1.5f);

            float pSz = rc.h - 10.0f;
            assets.drawMiniPortrait(r, m.portraitIdx, m.active, rc.x + 5.0f, rc.y + 5.0f, pSz, pSz);
            float tx = rc.x + pSz + 10.0f;
            float bw = rc.w - pSz - 16.0f;

            char title[48];
            std::snprintf(title, sizeof(title), "Lv%d %s", m.level, m.name.c_str());
            r.drawText(tx, rc.y + 6.0f, std::max(1, ts - 1), title, kText);

            float hpFrac = m.maxHp > 0 ? std::clamp(static_cast<float>(m.hp) / m.maxHp, 0.0f, 1.0f) : 0.0f;
            float mpFrac = m.maxMp > 0 ? std::clamp(static_cast<float>(m.mp) / m.maxMp, 0.0f, 1.0f) : 0.0f;
            float barY = rc.y + rc.h * 0.44f;
            r.drawRect(tx, barY, bw, 8.0f, kBg);
            r.drawRect(tx, barY, bw * hpFrac, 8.0f, kHpRed);
            r.drawRect(tx, barY + 11.0f, bw, 6.0f, kBg);
            r.drawRect(tx, barY + 11.0f, bw * mpFrac, 6.0f, kMpBlue);
            if (m.nextExp > 0) {
                float expFrac = std::clamp(static_cast<float>(m.exp) / static_cast<float>(m.nextExp), 0.0f, 1.0f);
                r.drawRect(tx, barY + 20.0f, bw, 4.0f, kBg);
                r.drawRect(tx, barY + 20.0f, bw * expFrac, 4.0f, kExpGold);
            }
        }

        // Active Timed Buff/Debuff Chips (hidden when none active)
        if (!party.activeEffects.empty()) {
            const float chipStartY = partyRects_[2].y + partyRects_[2].h + 8.0f;
            float cx = partyRects_[0].x;
            float cy = chipStartY;
            const int maxChips = std::min(6, static_cast<int>(party.activeEffects.size()));
            for (int i = 0; i < maxChips; ++i) {
                const auto& ef = party.activeEffects[i];
                const float chipW = partyRects_[0].w * 0.48f;
                const float chipH = 24.0f;
                Color4 bd = ef.isDebuff ? kDanger : kAccent; bd.a = alpha;
                Color4 bg = kSurface; bg.a = alpha;
                r.drawBevelPanel(cx, cy, chipW, chipH, bg, bd, 1.5f);
                char txt[32];
                if (ef.hasTimer) std::snprintf(txt, sizeof(txt), "%.10s %ds", ef.name.c_str(), ef.remainingSec);
                else std::snprintf(txt, sizeof(txt), "%.12s", ef.name.c_str());
                r.drawText(cx + 4.0f, cy + 5.0f, 1, txt, ef.isDebuff ? kDanger : kText);
                if (ef.hasTimer) {
                    float f = std::clamp(ef.durationRatio, 0.0f, 1.0f);
                    r.drawRect(cx + 2.0f, cy + chipH - 4.0f, (chipW - 4.0f) * f, 2.5f, ef.isDebuff ? kDanger : kAccent);
                }
                if ((i & 1) == 0) cx += chipW + 6.0f;
                else { cx = partyRects_[0].x; cy += chipH + 4.0f; }
            }
        }

        // Minimap
        r.drawBevelPanel(minimapRect_.x - 2, minimapRect_.y - 2, minimapRect_.w + 4, minimapRect_.h + 4,
                         kSurface, kBorder, 2.0f);
        assets.drawMinimapTerrain(r, map, minimapRect_.x, minimapRect_.y, minimapRect_.w, minimapRect_.h);
        if (map.width > 0 && map.height > 0) {
            int actIdx = std::clamp(party.activeIndex, 0, 2);
            float heroTileX = static_cast<float>(party.members[actIdx].worldX) / 16.0f;
            float heroTileY = static_cast<float>(party.members[actIdx].worldY) / 16.0f;
            float hx = minimapRect_.x + (heroTileX / map.width) * minimapRect_.w;
            float hy = minimapRect_.y + (heroTileY / map.height) * minimapRect_.h;
            r.drawCircle(hx, hy, 4.0f, kAccent, 12);
        }

        // Top-right quick buttons
        auto drawSmallBtn = [&](const RectF& rc, const std::string& label, bool accent = false) {
            Color4 bg = accent ? kAccent : kElevated; bg.a = alpha;
            Color4 bd = kBorder; bd.a = alpha;
            r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, bd, 1.5f);
            r.drawTextCentered(rc.cx(), rc.cy() - 4.0f * std::max(1, ts - 1), std::max(1, ts - 1), label,
                               accent ? kOnAccent : kText);
        };
        char spdBuf[16];
        std::snprintf(spdBuf, sizeof(spdBuf), "%dx", ffSpeed);
        drawSmallBtn(btnSys_, "SYS");
        drawSmallBtn(btnSpeed_, spdBuf, ffSpeed > 1);
        drawSmallBtn(btnMenu_, "MENU");
        drawSmallBtn(btnQuest_, "QUEST");

        // Virtual Joystick
        Color4 ringC = kBorder; ringC.a = hudAlpha(155);
        Color4 fillC = kBg; fillC.a = hudAlpha(110);
        Color4 knobC = (joyPointerId_ >= 0) ? kAccent : kElevated; knobC.a = hudAlpha(210);
        r.drawCircle(joyBaseCx_, joyBaseCy_, joyRadius_, fillC, 28);
        r.drawRing(joyBaseCx_, joyBaseCy_, joyRadius_ - 4.0f, joyRadius_, ringC, 28);
        r.drawCircle(joyBaseCx_ + joyX_ * joyRadius_ * 0.55f,
                     joyBaseCy_ + joyY_ * joyRadius_ * 0.55f,
                     joyRadius_ * 0.36f, knobC, 22);

        // Attack & Back Buttons
        Color4 atkBg = kAccent; atkBg.a = hudAlpha(210);
        Color4 backBg = kElevated; backBg.a = hudAlpha(200);
        r.drawCircle(btnAtk_.cx(), btnAtk_.cy(), btnAtk_.w * 0.5f, atkBg, 28);
        r.drawRing(btnAtk_.cx(), btnAtk_.cy(), btnAtk_.w * 0.5f - 3.0f, btnAtk_.w * 0.5f, kText, 28);
        r.drawTextCentered(btnAtk_.cx(), btnAtk_.cy() - 4.0f * ts, ts, "ATK", kOnAccent);

        r.drawCircle(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f, backBg, 24);
        r.drawRing(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f - 2.5f, btnBack_.w * 0.5f, kBorder, 24);
        r.drawTextCentered(btnBack_.cx(), btnBack_.cy() - 4.0f * std::max(1, ts - 1), std::max(1, ts - 1), "B", kText);

        // Page toggle
        drawSmallBtn(btnPage_, party.shortcutPage == 0 ? "PG A" : "PG B");

        // 3x2 Skill/Item Quick-Slots
        for (int i = 0; i < 6; ++i) {
            const RectF& rc = slotRects_[i];
            const LiveShortcutSlot& s = party.slots[i];
            Color4 bg = kSurface; bg.a = alpha;
            Color4 bd = s.occupied ? kAccent : kBorder; bd.a = alpha;
            r.drawBevelPanel(rc.x, rc.y, rc.w, rc.h, bg, bd, 2.0f);
            if (!s.occupied) continue;
            bool dimmed = s.disabled || s.lowMp || (s.kind == 2 && s.itemCount == 0);
            if (s.kind == 1) assets.drawSkillIcon(r, s.iconAtlasIdx, rc.x + 4, rc.y + 4, rc.w - 8, rc.h - 8, dimmed);
            else if (s.kind == 2) assets.drawItemIcon(r, s.iconAtlasIdx, rc.x + 4, rc.y + 4, rc.w - 8, rc.h - 8, dimmed);
            if (s.cooldownRatio > 0.01f) {
                float ch = (rc.h - 4) * std::clamp(s.cooldownRatio, 0.0f, 1.0f);
                r.drawRect(rc.x + 2, rc.y + rc.h - 2 - ch, rc.w - 4, ch, {0, 0, 0, 175});
                char cd[16];
                std::snprintf(cd, sizeof(cd), "%.0f", std::ceil(s.cooldownRemainingSec));
                r.drawTextCenteredShadowed(rc.cx(), rc.cy() - 4.0f * ts, ts, cd, kText);
            }
            if (s.kind == 2 && s.itemCount >= 0) {
                char cnt[16];
                if (s.itemCount > 999) std::snprintf(cnt, sizeof(cnt), "999+");
                else std::snprintf(cnt, sizeof(cnt), "x%d", s.itemCount);
                r.drawTextShadowed(rc.x + 4, rc.y + rc.h - 9.0f * std::max(1, ts - 1),
                                   std::max(1, ts - 1), cnt, s.itemCount == 0 ? kDanger : kText);
            }
        }
    } else {
        // Menus / Dialogs / Cutscenes: discreet SYS + BACK
        r.drawBevelPanel(btnSys_.x, btnSys_.y, btnSys_.w, btnSys_.h, kElevated, kBorder, 1.5f);
        r.drawTextCentered(btnSys_.cx(), btnSys_.cy() - 4.0f * std::max(1, ts - 1), std::max(1, ts - 1), "SYS", kText);
        if (inCutscene) {
            r.drawBevelPanel(btnNext_.x, btnNext_.y, btnNext_.w, btnNext_.h, kAccent, kBorder, 2.0f);
            r.drawTextCentered(btnNext_.cx(), btnNext_.cy() - 4.0f * ts, ts, "NEXT", kOnAccent);
            r.drawBevelPanel(btnSkip_.x, btnSkip_.y, btnSkip_.w, btnSkip_.h,
                             skippable ? kElevated : kSurface, skippable ? kBorder : kMuted, 1.5f);
            r.drawTextCentered(btnSkip_.cx(), btnSkip_.cy() - 4.0f * std::max(1, ts - 1), std::max(1, ts - 1),
                               skippable ? "SKIP" : "LOCKED", skippable ? kText : kMuted);
        } else {
            r.drawCircle(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f, kElevated, 24);
            r.drawRing(btnBack_.cx(), btnBack_.cy(), btnBack_.w * 0.5f - 2.0f, btnBack_.w * 0.5f, kBorder, 24);
            r.drawTextCentered(btnBack_.cx(), btnBack_.cy() - 4.0f * std::max(1, ts - 1), std::max(1, ts - 1), "B", kText);
        }
    }

    if (modal_ == AndroidModal::System) renderSystemModal(r, ffSpeed, scaleMode, languageId, activeSlot, slotExists);
    else if (modal_ == AndroidModal::Quest) renderQuestModal(r, party);
    else if (modal_ == AndroidModal::Map) renderMapModal(r, assets, map, party);

    if (!toast.empty()) {
        int tw = r.measureText(toast, ts) + 28;
        float tx = (static_cast<float>(screenW_) - tw) * 0.5f;
        r.drawBevelPanel(tx, static_cast<float>(safeT_) + 14.0f, static_cast<float>(tw), 36.0f, kSurface, kAccent, 2.0f);
        r.drawTextCentered(static_cast<float>(screenW_) * 0.5f, static_cast<float>(safeT_) + 24.0f, ts, toast, kText);
    }
    (void)uiSnap;
}

void AndroidHud::renderSystemModal(Gpu2dRenderer& r, int ffSpeed, int scaleMode, int languageId,
                                   int activeSlot, const std::array<bool, 4>& slotExists) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.84f, 920.0f), mh = std::min(fh * 0.82f, 560.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = uiScaleFor(screenH_);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 155});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 3.0f);
    r.drawText(mx + 22.0f, my + 20.0f, ts, "SYSTEM & SAVE STATES", kAccent);
    r.drawBevelPanel(mx + mw - 110.0f, my + 12.0f, 96.0f, 42.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 62.0f, my + 25.0f, std::max(1, ts - 1), "CLOSE", kText);

    float y = my + 74.0f;
    float btnW = (mw - 60.0f) * 0.25f;
    for (int i = 0; i < 4; ++i) {
        bool sel = (i == activeSlot);
        r.drawBevelPanel(mx + 20.0f + i * (btnW + 6.0f), y, btnW, 44.0f, sel ? kAccent : kElevated, kBorder, 1.5f);
        char lbl[24];
        std::snprintf(lbl, sizeof(lbl), "S%d%s", i + 1, slotExists[i] ? "*" : "");
        r.drawTextCentered(mx + 20.0f + i * (btnW + 6.0f) + btnW * 0.5f, y + 14.0f, std::max(1, ts - 1), lbl,
                           sel ? kOnAccent : kText);
    }
    y += 54.0f;
    float actW = (mw - 56.0f) / 3.0f;
    r.drawBevelPanel(mx + 20.0f, y, actW, 46.0f, kElevated, kAccent, 1.5f);
    r.drawTextCentered(mx + 20.0f + actW * 0.5f, y + 15.0f, std::max(1, ts - 1), "SAVE", kText);
    r.drawBevelPanel(mx + 28.0f + actW, y, actW, 46.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 28.0f + actW * 1.5f, y + 15.0f, std::max(1, ts - 1), "LOAD", kText);
    r.drawBevelPanel(mx + 36.0f + actW * 2, y, actW, 46.0f,
                     deleteConfirmSlot_ == activeSlot ? kDanger : kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 36.0f + actW * 2.5f, y + 15.0f, std::max(1, ts - 1),
                       deleteConfirmSlot_ == activeSlot ? "CONFIRM" : "DELETE",
                       deleteConfirmSlot_ == activeSlot ? kOnAccent : kDanger);

    y += 66.0f;
    static const char* kScales[4] = {"CRISP FIT", "INTEGER", "SMOOTH", "FULL"};
    for (int i = 0; i < 4; ++i) {
        bool sel = (scaleMode == i);
        r.drawBevelPanel(mx + 20.0f + i * (btnW + 6.0f), y, btnW, 44.0f, sel ? kAccent : kElevated, kBorder, 1.5f);
        r.drawTextCentered(mx + 20.0f + i * (btnW + 6.0f) + btnW * 0.5f, y + 14.0f, std::max(1, ts - 1),
                           kScales[i], sel ? kOnAccent : kText);
    }

    y += 58.0f;
    char spd[24], opa[24];
    std::snprintf(spd, sizeof(spd), "SPEED %dx", ffSpeed);
    std::snprintf(opa, sizeof(opa), "HUD %d%%", opacityPct_);
    r.drawBevelPanel(mx + 20.0f, y, actW, 44.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 20.0f + actW * 0.5f, y + 14.0f, std::max(1, ts - 1), spd, kText);
    r.drawBevelPanel(mx + 28.0f + actW, y, actW, 44.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 28.0f + actW * 1.5f, y + 14.0f, std::max(1, ts - 1),
                       languageId == 1 ? "LANG: FR" : "LANG: EN", kText);
    r.drawBevelPanel(mx + 36.0f + actW * 2, y, actW, 44.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + 36.0f + actW * 2.5f, y + 14.0f, std::max(1, ts - 1), opa, kText);

    y += 60.0f;
    r.drawBevelPanel(mx + 20.0f, y, mw - 40.0f, 46.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw * 0.5f, y + 15.0f, std::max(1, ts - 1), "RE-IMPORT APK / ASSETS", kMuted);
}

void AndroidHud::renderQuestModal(Gpu2dRenderer& r, const LivePartyState& party) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.86f, 960.0f), mh = std::min(fh * 0.82f, 580.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = std::max(1, uiScaleFor(screenH_) - 1);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 155});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 3.0f);
    r.drawText(mx + 22.0f, my + 20.0f, ts + 1, "QUEST JOURNAL", kAccent);
    r.drawBevelPanel(mx + mw - 110.0f, my + 12.0f, 96.0f, 42.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 62.0f, my + 25.0f, ts, "CLOSE", kText);

    if (party.quests.empty()) {
        r.drawTextCentered(mx + mw * 0.5f, my + mh * 0.5f, ts + 1, "No active quests.", kMuted);
        return;
    }
    int idx = std::clamp(selectedQuestIdx_, 0, static_cast<int>(party.quests.size()) - 1);
    float lw = mw * 0.36f;
    for (int i = 0; i < static_cast<int>(party.quests.size()) && i < 8; ++i) {
        bool sel = (i == idx);
        r.drawBevelPanel(mx + 18.0f, my + 70.0f + i * 48.0f, lw, 44.0f, sel ? kAccent : kElevated, kBorder, 1.5f);
        r.drawText(mx + 28.0f, my + 84.0f + i * 48.0f, ts, party.quests[i].title.substr(0, 22),
                   sel ? kOnAccent : kText);
    }

    const LiveQuestEntry& q = party.quests[idx];
    float dx = mx + lw + 34.0f;
    float dy = my + 74.0f;
    r.drawText(dx, dy, ts + 1, q.title, kAccent); dy += 28.0f;
    if (!q.targetMapName.empty()) { r.drawText(dx, dy, ts, "Area: " + q.targetMapName, kMuted); dy += 22.0f; }
    if (!q.turnInNpc.empty()) { r.drawText(dx, dy, ts, "NPC: " + q.turnInNpc, kMuted); dy += 26.0f; }
    for (const auto& obj : q.objectives) {
        char line[128];
        std::snprintf(line, sizeof(line), "%s (%d/%d)", obj.label.c_str(), obj.current, obj.required);
        r.drawText(dx, dy, ts, line, obj.done ? kAccent : kText);
        dy += 22.0f;
        if (!obj.dropSource.empty()) {
            r.drawText(dx + 12.0f, dy, ts, "Drop: " + obj.dropSource, kMuted);
            dy += 20.0f;
        }
    }
    dy += 12.0f;
    if (!q.summary.empty()) {
        r.drawText(dx, dy, ts, q.summary.substr(0, 52), kText);
    }
}

void AndroidHud::renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map, const LivePartyState& party) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const float mw = std::min(fw * 0.86f, 960.0f), mh = std::min(fh * 0.84f, 600.0f);
    const float mx = (fw - mw) * 0.5f, my = (fh - mh) * 0.5f;
    const int ts = std::max(1, uiScaleFor(screenH_) - 1);

    r.drawRect(0, 0, fw, fh, {0, 0, 0, 155});
    r.drawBevelPanel(mx, my, mw, mh, kSurface, kAccent, 3.0f);
    r.drawText(mx + 22.0f, my + 20.0f, ts + 1, "MAP OVERVIEW", kAccent);
    r.drawBevelPanel(mx + mw - 110.0f, my + 12.0f, 96.0f, 42.0f, kElevated, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 62.0f, my + 25.0f, ts, "CLOSE", kText);

    float mapX = mx + 20.0f, mapY = my + 68.0f;
    float mapW = mw - 40.0f, mapH = mh - 144.0f;
    r.drawBevelPanel(mapX - 2, mapY - 2, mapW + 4, mapH + 4, kBg, kBorder, 2.0f);
    assets.drawMinimapTerrain(r, map, mapX, mapY, mapW, mapH);
    if (map.width > 0 && map.height > 0) {
        for (const auto& mk : party.mapMarkers) {
            float px = mapX + (static_cast<float>(mk.tileX) / map.width) * mapW;
            float py = mapY + (static_cast<float>(mk.tileY) / map.height) * mapH;
            Color4 mc = (mk.kind == MapMarkerKind::Portal) ? Color4{80, 210, 235, 255}
                      : (mk.kind == MapMarkerKind::QuestNpcTurnIn) ? Color4{95, 225, 115, 255}
                      : kAccent;
            r.drawCircle(px, py, 6.0f, mc, 14);
        }
        int actIdx = std::clamp(party.activeIndex, 0, 2);
        float heroTileX = static_cast<float>(party.members[actIdx].worldX) / 16.0f;
        float heroTileY = static_cast<float>(party.members[actIdx].worldY) / 16.0f;
        float hx = mapX + (heroTileX / map.width) * mapW;
        float hy = mapY + (heroTileY / map.height) * mapH;
        r.drawCircle(hx, hy, 7.0f, {255, 255, 255, 255}, 14);
        r.drawCircle(hx, hy, 4.5f, kHpRed, 14);
    }

    r.drawBevelPanel(mx + mw - 180.0f, my + mh - 62.0f, 160.0f, 46.0f, kAccent, kBorder, 1.5f);
    r.drawTextCentered(mx + mw - 100.0f, my + mh - 46.0f, ts, "WORLD MAP", kOnAccent);
}

} // namespace inotia3::android
