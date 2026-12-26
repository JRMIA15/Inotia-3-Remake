#include "hud_bottom.hpp"
#include "bitmap_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace inotia3 {

namespace {

struct RgbaColor {
    uint8_t r, g, b, a;
};

constexpr RgbaColor kColBg{24, 18, 13, 255};          // #18120D warm walnut grimoire base
constexpr RgbaColor kColHudHdr{44, 30, 21, 255};      // #2C1E15 crimson-oak header strip
constexpr RgbaColor kColSurface{42, 32, 24, 255};     // #2A2018 aged leather/oak panel
constexpr RgbaColor kColElevated{56, 43, 31, 255};    // #382B1F raised carved plaque
constexpr RgbaColor kColHover{78, 58, 38, 255};       // #4E3A26 illuminated bronze
constexpr RgbaColor kMenuFocus{31, 61, 64, 255};     // Deep teal against the gold focus rim
constexpr RgbaColor kColPressed{104, 76, 44, 255};    // #684C2C burnished gold press
constexpr RgbaColor kColSocket{18, 13, 10, 255};      // #120D0A deep iron icon well
constexpr RgbaColor kColText{245, 236, 216, 255};     // #F5ECD8 warm parchment ink
constexpr RgbaColor kColMuted{202, 184, 152, 255};    // #CAB898 secondary label
constexpr RgbaColor kColDimText{166, 150, 128, 255};   // empty slot ink (WCAG AA >= 4.67:1)
constexpr RgbaColor kColGold{214, 162, 62, 255};      // #D6A23E Carnia burnished gold
constexpr RgbaColor kColGoldHi{255, 228, 136, 255};   // bright gold accent
constexpr RgbaColor kColBrass{158, 132, 96, 255};     // #9E8460 carved bronze edge
constexpr RgbaColor kColDanger{236, 92, 82, 255};     // critical HP pulse

constexpr int kPressIdMenuOk = 100;
constexpr int kPressIdMenuResume = 101;
constexpr int kPressIdMenuBack = 102;
constexpr int kPressIdMenuPage = 103;
constexpr int kPressIdMenuSave = 104;
constexpr int kPressIdMenuLoad = 105;
constexpr int kPressIdMenuDel = 106;
constexpr int kPressIdMenuTabBase = 140;
constexpr int kPressIdLearnedBase = 160;
constexpr int kPressIdMenuSlotBase = 180;
constexpr int kPressIdMenuCharBase = 190;

constexpr int kPressIdCutNext = 120;
constexpr int kPressIdCutSkip = 121;
constexpr int kPressIdCutSpeed = 122;
constexpr int kPressIdQuickSave = 124;
constexpr int kPressIdQuickLoad = 125;
constexpr int kPressIdQuickDel = 126;

constexpr int kPressIdMap = 10;
constexpr int kPressIdMenu = 11;
constexpr int kPressIdBind = 12;
constexpr int kPressIdSpeed = 13;
constexpr int kPressIdDisplay = 14;
constexpr int kPressIdSaveMode = 15;
constexpr int kPressIdOverlayBack = 16;
constexpr int kPressIdPage = 17;
constexpr int kPressIdQuestMode = 18;
constexpr int kPressIdMapZoom = 19;
constexpr int kPressIdBindBase = 20;
constexpr int kPressIdPartyBase = 30;
constexpr int kPressIdSlotBase = 40;
constexpr int kPressIdSave = 47;
constexpr int kPressIdLoad = 48;
constexpr int kPressIdDel = 49;
constexpr int kPressIdSaveSlotBase = 60;
constexpr int kPressIdGfxBase = 200;
constexpr int kPressIdWorldMap = 220;
constexpr int kPressIdQuestUp = 230;
constexpr int kPressIdQuestDown = 231;
constexpr int kPressIdQuestListUp = 232;
constexpr int kPressIdQuestListDown = 233;
constexpr int kPressIdQuestRowBase = 240;
constexpr int kPressIdMapListUp = 260;
constexpr int kPressIdMapListDown = 261;
constexpr int kPressIdMapRowBase = 270;
constexpr int kPressIdEquipSlotBase = 290;
constexpr int kPressIdSysSpeed = 300;
constexpr int kPressIdSysSwap = 301;
constexpr int kPressIdSysHelp = 302;
constexpr int kPressIdSysLang = 303;
constexpr int kPressIdSysGfxBase = 310;
constexpr int kPressIdSysSaveSlotBase = 320;
constexpr int kPressIdPartyRowBase = 330;

// Bounds are local to the 1024x768 touch panel. Only rendering adds oy.
SDL_Rect newGameRect(int oy) { return {30,oy+148,964,104}; }
SDL_Rect tomeRect(int i, int oy) { return {30+244*i,oy+308,232,232}; }
SDL_Rect preferenceRect(int i, int oy) { return {30+490*i,oy+678,474,64}; }
SDL_Rect classCardRect(int i, int oy) { return {28+492*(i%2),oy+106+191*(i/2),476,177}; }
SDL_Rect classBackRect(int oy) { return {28,oy+682,220,64}; }
SDL_Rect classStartRect(int oy) { return {264,oy+682,732,64}; }
SDL_Rect nextRect(int oy) { return {30,oy+584,568,80}; }
SDL_Rect skipRect(int oy) { return {614,oy+584,380,80}; }
SDL_Rect speedRect(int oy) { return {202,oy+684,368,56}; }

SDL_Rect pauseDockSlotRect(int idx, int oy) {
    return {268 + idx * 64, oy + 689, 58, 70};
}

SDL_Rect menuTabRect(int idx, int oy) {
    return {24 + idx * 136, oy + 16, 128, 58};
}

SDL_Rect gearRow(int i,int oy) { return {36,oy+156+i*62,456,56}; }
SDL_Rect bagTab(int i,int oy) { return {530+i*93,oy+602,88,54}; }
SDL_Rect partyCard(int i,int oy) { return {24+i*328,oy+88,320,166}; }
SDL_Rect partyAiBox(int i,int oy) { return {36+i*328,oy+207,90,36}; }
SDL_Rect reservePageBox(int oy) { return {616,oy+279,140,46}; }
SDL_Rect reserveTargetBox(int oy) { return {768,oy+279,210,46}; }
SDL_Rect reserveCard(int i,int oy) { return {46+236*(i%4),oy+345+143*(i/4),224,132}; }
SDL_Rect journalTabBox(int i,int oy) { return {82+i*229,oy+89,220,58}; }
SDL_Rect journalStep(int i,int oy) { return {734+i*135,oy+89,128,58}; }
SDL_Rect journalArrow(int i,int oy) { return {890,oy+454+i*60,66,52}; }
SDL_Rect journalButton(bool detail,int oy) { return {detail?24:232,oy+688,detail?976:768,66}; }
SDL_Rect journalBack(int oy) { return {24,oy+688,196,66}; }
SDL_Rect shopAction(int i,int oy) { return {28+324*i,oy+648,i==2?320:308,92}; }
SDL_Rect shopTabRect(int t,int oy,bool storage) {
    const int w=storage?476:312;
    return {28+t*(w+16),oy+108,w,64};
}
SDL_Rect gearAction(int i,int oy) { return {24+330*i,oy+690,316,64}; }

SDL_Rect statRowRect(int index, int oy) {
    return {44, oy + 362 + index * 52, 440, 44};
}

SDL_Rect statPlusRect(int index, int oy) {
    const auto row = statRowRect(index, oy);
    return {row.x + row.w - 44, row.y, 44, row.h};
}

SDL_Rect menuPartySwitchRect(int idx, int oy) {
    return {36 + idx * 172, oy + 96, 164, 44};
}

SDL_Rect learnedSkillRect(int idx, int oy) {
    return {28+488*(idx%2),oy+248+72*(idx/2),480,68};
}
SDL_Rect skillUpgradeRect(int idx,int oy) {
    const auto b=learnedSkillRect(idx,oy);
    return {b.x+334,b.y+6,140,56};
}
SDL_Rect menuSkillSlotRect(int idx,int oy) { return {30+162*idx,oy+554,154,114}; }
SDL_Rect skillGroupRect(int pane,int oy) { return {560+150*pane,oy+96,142,38}; }
SDL_Rect skillPageRect(int oy) { return {872,oy+96,116,36}; }

void drawWrappedLabelCentered(SDL_Renderer* ren, int cx, int y, size_t maxCharsPerLine,
                              const std::string& text, uint8_t r, uint8_t g, uint8_t b, int scale = 1) {
    if (text.size() <= maxCharsPerLine) {
        BitmapText::drawCenteredShadowed(ren, cx, y, scale, text, r, g, b);
        return;
    }
    size_t split = text.rfind(' ', maxCharsPerLine);
    std::string line1, line2;
    if (split != std::string::npos && split > 0) {
        line1 = text.substr(0, split);
        line2 = text.substr(split + 1);
    } else {
        line1 = text.substr(0, maxCharsPerLine);
        line2 = text.substr(maxCharsPerLine);
    }
    auto trimRight = [](std::string& s) {
        while (!s.empty() && s.back() == ' ') s.pop_back();
    };
    trimRight(line1);
    trimRight(line2);
    if (line2.size() > maxCharsPerLine && maxCharsPerLine >= 3) {
        line2 = line2.substr(0, maxCharsPerLine - 2) + "..";
    }
    BitmapText::drawCenteredShadowed(ren, cx, y, scale, line1, r, g, b);
    if (!line2.empty()) {
        BitmapText::drawCenteredShadowed(ren, cx, y + 10 * scale, scale, line2, r, g, b);
    }
}

SDL_Rect menuQuickSlotRect(int idx, int oy) {
    return {520 + idx * 116, oy + 392, 108, 44};
}

void drawItemCountBadge(SDL_Renderer* ren, const SDL_Rect& socket, int itemCount) {
    if (itemCount < 0) return;
    char cntTxt[16];
    if (itemCount > 999) {
        std::snprintf(cntTxt, sizeof(cntTxt), "999+");
    } else {
        std::snprintf(cntTxt, sizeof(cntTxt), "x%d", itemCount);
    }
    const int scale = (std::strlen(cntTxt) <= 3) ? 2 : 1;
    const int tw = BitmapText::measureWidth(cntTxt, scale);
    const int th = 8 * scale;
    const int padX = (scale == 2) ? 5 : 4;
    const int padY = (scale == 2) ? 3 : 2;
    const int bw = tw + padX * 2;
    const int bh = th + padY * 2;
    SDL_Rect pill{socket.x + socket.w - bw + 4, socket.y + socket.h - bh + 4, bw, bh};

    const bool depleted = (itemCount == 0);
    SDL_SetRenderDrawColor(ren, 10, 8, 6, 255);
    SDL_Rect shadow{pill.x - 1, pill.y - 1, pill.w + 2, pill.h + 2};
    SDL_RenderDrawRect(ren, &shadow);

    SDL_SetRenderDrawColor(ren, depleted ? 62 : 18, depleted ? 20 : 14, depleted ? 20 : 11, 255);
    SDL_RenderFillRect(ren, &pill);
    SDL_SetRenderDrawColor(ren, depleted ? 236 : 156, depleted ? 92 : 206, depleted ? 82 : 134, 255);
    SDL_RenderDrawRect(ren, &pill);

    BitmapText::drawShadowed(ren, pill.x + padX, pill.y + padY, scale, cntTxt,
                             depleted ? 255 : 250,
                             depleted ? 168 : 244,
                             depleted ? 156 : 226);
}

void drawSlotPill(SDL_Renderer* ren, const SDL_Rect& r, int idx, bool selected,
                  bool exists, bool pressed) {
    RgbaColor fill = pressed ? kColPressed : (selected ? kColHover : kColElevated);
    SDL_SetRenderDrawColor(ren, 10, 8, 6, 255);
    SDL_Rect sh{r.x - 1, r.y - 1, r.w + 2, r.h + 2};
    SDL_RenderDrawRect(ren, &sh);
    SDL_SetRenderDrawColor(ren, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRect(ren, &r);
    SDL_SetRenderDrawColor(ren, selected ? kColGoldHi.r : 108,
                           selected ? kColGoldHi.g : 92,
                           selected ? kColGoldHi.b : 74, 255);
    SDL_RenderDrawRect(ren, &r);
    char tag[16];
    if (idx == 3) std::snprintf(tag, sizeof(tag), "AUTO");
    else std::snprintf(tag, sizeof(tag), "S%d", std::clamp(idx, 0, 99) + 1);
    BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + std::max(4, (r.h - 16) / 2 - 3),
                                     2, tag,
                                     selected ? kColGoldHi.r : kColText.r,
                                     selected ? kColGoldHi.g : kColText.g,
                                     selected ? kColGoldHi.b : kColText.b);
    SDL_Rect pip{r.x + (r.w - 18) / 2, r.y + r.h - 9, 18, 4};
    SDL_SetRenderDrawColor(ren, exists ? 92 : 46, exists ? 210 : 40, exists ? 132 : 36, 255);
    SDL_RenderFillRect(ren, &pip);
}

void drawCooldownOverlay(SDL_Renderer* ren, const SDL_Rect& iconDst, const LiveShortcutSlot& slot, int scale) {
    if (!slot.occupied) return;
    if (slot.cooldownRatio > 0.0f) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        int fillH = std::clamp(static_cast<int>(std::lround(slot.cooldownRatio * static_cast<float>(iconDst.h))),
                               2, iconDst.h);
        SDL_Rect cur{iconDst.x, iconDst.y + iconDst.h - fillH, iconDst.w, fillH};
        SDL_SetRenderDrawColor(ren, 8, 10, 16, 198);
        SDL_RenderFillRect(ren, &cur);
        SDL_Rect line{iconDst.x, cur.y, iconDst.w, std::max(2, scale)};
        SDL_SetRenderDrawColor(ren, 235, 178, 72, 235);
        SDL_RenderFillRect(ren, &line);

        char cdTxt[16];
        if (slot.cooldownRemainingSec < 3.0f) {
            std::snprintf(cdTxt, sizeof(cdTxt), "%.1fs", std::max(0.1f, slot.cooldownRemainingSec));
        } else {
            std::snprintf(cdTxt, sizeof(cdTxt), "%ds", std::max(1, static_cast<int>(std::ceil(slot.cooldownRemainingSec))));
        }
        BitmapText::drawCenteredShadowed(ren, iconDst.x + iconDst.w / 2,
                                         iconDst.y + (iconDst.h - 8 * scale) / 2,
                                         scale, cdTxt, 255, 226, 132);
    } else if (slot.lowMp) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, 22, 50, 118, 140);
        SDL_RenderFillRect(ren, &iconDst);
        int bw = 18 * scale / 2 + 12;
        SDL_Rect badge{iconDst.x + iconDst.w - bw, iconDst.y + iconDst.h - (8 * scale + 4), bw, 8 * scale + 4};
        SDL_SetRenderDrawColor(ren, 24, 48, 96, 230);
        SDL_RenderFillRect(ren, &badge);
        SDL_SetRenderDrawColor(ren, 110, 175, 250, 230);
        SDL_RenderDrawRect(ren, &badge);
        BitmapText::drawCenteredShadowed(ren, badge.x + badge.w / 2, badge.y + (badge.h - 8) / 2, 1, "MP", 170, 218, 255);
    }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

bool hitRect(int x, int y, const SDL_Rect& r) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

SDL_Rect partyCardRect(int idx, int oy) {
    return {448, oy + 44 + idx * 104, 552, 98};
}

SDL_Rect bindPillRect(int btnIdx, int oy) {
    return {24 + btnIdx * 138, oy + 616, 130, 52};
}

SDL_Rect skillBtnRect(int idx, int oy) {
    int col = idx % 3;
    int row = idx / 3;
    return {448 + col * 188, oy + 414 + row * 170, 176, 158};
}

SDL_Rect cmdMapRect(int oy)      { return {24, oy + 340, 130, 54}; }
SDL_Rect cmdMenuRect(int oy)     { return {163, oy + 340, 130, 54}; }
SDL_Rect cmdSpeedRect(int oy)    { return {302, oy + 340, 130, 54}; }
SDL_Rect cmdBindRect(int oy)      { return {24, oy + 404, 198, 54}; }
SDL_Rect cmdDisplayRect(int oy)   { return {234, oy + 404, 198, 54}; }
SDL_Rect cmdQuestModeRect(int oy) { return {24, oy + 472, 198, 114}; }
SDL_Rect cmdSaveModeRect(int oy)  { return {234, oy + 472, 198, 114}; }
SDL_Rect cmdMapZoomRect(int oy)   { return {344, oy + 21, 82, 28}; }
SDL_Rect cmdPageRect(int oy)      { return {836, oy + 364, 164, 42}; }
SDL_Rect mapWorldBtnRect(int oy)  { return {646, oy + 26, 160, 56}; }

SDL_Rect overlayBackRect(int oy) { return {818, oy + 26, 172, 56}; }
SDL_Rect saveSlotCardRect(int s, int oy) {
    int col = s % 2;
    int row = s / 2;
    return {24 + col * 496, oy + 112 + row * 196, 480, 180};
}
SDL_Rect saveActionSaveRect(int oy) { return {24, oy + 520, 314, 92}; }
SDL_Rect saveActionLoadRect(int oy) { return {355, oy + 520, 314, 92}; }
SDL_Rect saveActionDelRect(int oy)  { return {686, oy + 520, 314, 92}; }
int computeMinimapScale(const MapData& map) {
    if (map.width <= 0 || map.height <= 0) return 1;
    return std::clamp(std::min(392 / static_cast<int>(map.width), 232 / static_cast<int>(map.height)), 1, 8);
}

void computeMinimapOrigin(const MapData& map, int oy, int& outX, int& outY, int& outScale) {
    outScale = computeMinimapScale(map);
    int mw = std::max(1, static_cast<int>(map.width) * outScale);
    int mh = std::max(1, static_cast<int>(map.height) * outScale);
    outX = 28 + (400 - mw) / 2;
    outY = oy + 53 + (232 - mh) / 2;
}

void computeMapPanelOrigin(const MapData& map, int oy, int& outX, int& outY, int& outScale) {
    if (map.width <= 0 || map.height <= 0) {
        outX = 34; outY = oy + 114; outScale = 1; return;
    }
    outScale = std::clamp(std::min(596 / static_cast<int>(map.width), 536 / static_cast<int>(map.height)), 2, 14);
    int mw = static_cast<int>(map.width) * outScale;
    int mh = static_cast<int>(map.height) * outScale;
    outX = 24 + (620 - mw) / 2;
    outY = oy + 104 + (560 - mh) / 2;
}

std::vector<std::string> wrapLinesPixel(const std::string& text, int maxPixelW, int scale, size_t maxLines = 8) {
    std::vector<std::string> lines;
    if (maxPixelW <= 0 || text.empty() || maxLines == 0) return lines;
    size_t pos = 0;
    const size_t n = text.size();
    while (pos < n && lines.size() < maxLines) {
        while (pos < n && text[pos] == ' ') ++pos;
        if (pos >= n) break;
        size_t nl = text.find('\n', pos);
        size_t endLimit = (nl == std::string::npos) ? n : nl;
        std::string cur;
        size_t i = pos;
        while (i < endLimit) {
            while (i < endLimit && text[i] == ' ') ++i;
            if (i >= endLimit) break;
            size_t ws = i;
            while (i < endLimit && text[i] != ' ') ++i;
            std::string word = text.substr(ws, i - ws);
            std::string cand = cur.empty() ? word : (cur + " " + word);
            if (BitmapText::measureWidth(cand, scale) <= maxPixelW) {
                cur = std::move(cand);
                continue;
            }
            if (!cur.empty()) {
                lines.push_back(std::move(cur));
                cur.clear();
                if (lines.size() >= maxLines) return lines;
            }
            while (!word.empty() && BitmapText::measureWidth(word, scale) > maxPixelW) {
                size_t cut = word.size();
                while (cut > 1 && BitmapText::measureWidth(word.substr(0, cut), scale) > maxPixelW) {
                    --cut;
                }
                lines.push_back(word.substr(0, cut));
                word.erase(0, cut);
                if (lines.size() >= maxLines) return lines;
            }
            cur = std::move(word);
        }
        if (!cur.empty() && lines.size() < maxLines) {
            lines.push_back(std::move(cur));
        }
        pos = (nl == std::string::npos) ? n : (nl + 1);
    }
    return lines;
}

std::vector<std::string> wrapLines(const std::string& text, size_t maxChars, size_t maxLines = 64) {
    std::vector<std::string> lines;
    if (maxChars == 0 || text.empty()) return lines;
    size_t pos = 0;
    const size_t n = text.size();
    while (pos < n && lines.size() < maxLines) {
        size_t nl = text.find('\n', pos);
        size_t segEnd = (nl == std::string::npos) ? n : nl;
        size_t cur = pos;
        while (cur < segEnd && lines.size() < maxLines) {
            while (cur < segEnd && text[cur] == ' ') ++cur;
            if (cur >= segEnd) break;
            if (segEnd - cur <= maxChars) {
                lines.push_back(text.substr(cur, segEnd - cur));
                cur = segEnd;
                break;
            }
            size_t split = text.rfind(' ', cur + maxChars);
            if (split != std::string::npos && split > cur) {
                lines.push_back(text.substr(cur, split - cur));
                cur = split + 1;
            } else {
                lines.push_back(text.substr(cur, maxChars));
                cur += maxChars;
            }
        }
        if (nl == std::string::npos) break;
        if (cur == pos && lines.size() < maxLines) lines.emplace_back();
        pos = nl + 1;
    }
    return lines;
}

void drawSingleMapMarker(SDL_Renderer* ren, const LiveMapMarker& m, bool isSelected,
                         int mmX, int mmY, int mmScale, bool largeMode) {
    const int baseSz = largeMode ? std::max(14, mmScale + 4) : std::max(8, mmScale + 2);
    int cx = mmX + m.tileX * mmScale + mmScale / 2;
    int cy = mmY + m.tileY * mmScale + mmScale / 2;
    int half = baseSz / 2;
    SDL_Rect box{cx - half, cy - half, baseSz, baseSz};

    RgbaColor rim{14, 18, 22, 255};
    RgbaColor fill{92, 225, 255, 255};
    if (m.kind == MapMarkerKind::Portal) {
        rim = m.questLinked ? kColGoldHi : RgbaColor{14, 36, 46, 255};
        fill = {92, 225, 255, 255};
    } else if (m.kind == MapMarkerKind::QuestObjective) {
        rim = {36, 22, 6, 255};
        fill = {255, 210, 74, 255};
    } else if (m.kind == MapMarkerKind::QuestNpcAvailable) {
        rim = {40, 26, 6, 255};
        fill = {255, 224, 82, 255};
    } else if (m.kind == MapMarkerKind::QuestNpcTurnIn) {
        rim = {10, 36, 20, 255};
        fill = {92, 230, 138, 255};
    } else {
        rim = {28, 22, 16, 255};
        fill = {202, 184, 152, 255};
    }

    SDL_Rect outer{box.x - 1, box.y - 1, box.w + 2, box.h + 2};
    SDL_SetRenderDrawColor(ren, rim.r, rim.g, rim.b, 255);
    SDL_RenderFillRect(ren, &outer);
    SDL_SetRenderDrawColor(ren, fill.r, fill.g, fill.b, 255);
    SDL_RenderFillRect(ren, &box);
    if (m.kind == MapMarkerKind::Portal && !m.questLinked) {
        SDL_Rect core{box.x + 2, box.y + 2, std::max(2, box.w - 4), std::max(2, box.h - 4)};
        SDL_SetRenderDrawColor(ren, 220, 250, 255, 255);
        SDL_RenderFillRect(ren, &core);
    } else if (m.kind == MapMarkerKind::Portal && m.questLinked) {
        SDL_Rect ring{box.x - 2, box.y - 2, box.w + 4, box.h + 4};
        SDL_SetRenderDrawColor(ren, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b, 255);
        SDL_RenderDrawRect(ren, &ring);
    }

    if (isSelected) {
        SDL_Rect sel{box.x - 4, box.y - 4, box.w + 8, box.h + 8};
        SDL_SetRenderDrawColor(ren, 255, 248, 210, 255);
        SDL_RenderDrawRect(ren, &sel);
        SDL_Rect sel2{box.x - 3, box.y - 3, box.w + 6, box.h + 6};
        SDL_SetRenderDrawColor(ren, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b, 255);
        SDL_RenderDrawRect(ren, &sel2);
    }
}

void drawMapMarkers(SDL_Renderer* ren, const LivePartyState& party,
                    int mmX, int mmY, int mmScale, int selectedMarkerIdx, bool largeMode) {
    auto passRank = [](const LiveMapMarker& m) -> int {
        if (m.kind == MapMarkerKind::Portal && !m.questLinked) return 0;
        if (m.kind == MapMarkerKind::QuestNpcActive) return 1;
        if (m.kind == MapMarkerKind::QuestNpcAvailable) return 2;
        if (m.kind == MapMarkerKind::Portal && m.questLinked) return 3;
        if (m.kind == MapMarkerKind::QuestObjective) return 4;
        return 5; // QuestNpcTurnIn
    };
    for (int rank = 0; rank <= 5; ++rank) {
        for (size_t i = 0; i < party.mapMarkers.size(); ++i) {
            if (static_cast<int>(i) == selectedMarkerIdx) continue;
            if (passRank(party.mapMarkers[i]) == rank) {
                drawSingleMapMarker(ren, party.mapMarkers[i], false, mmX, mmY, mmScale, largeMode);
            }
        }
    }
    if (selectedMarkerIdx >= 0 && selectedMarkerIdx < static_cast<int>(party.mapMarkers.size())) {
        drawSingleMapMarker(ren, party.mapMarkers[static_cast<size_t>(selectedMarkerIdx)],
                            true, mmX, mmY, mmScale, largeMode);
    }
}

void drawHeroAndAllies(SDL_Renderer* ren, const LivePartyState& party,
                       int mmX, int mmY, int mmScale, bool largeMode) {
    for (int i = 0; i < 3; ++i) {
        if (i == party.activeIndex || !party.members[static_cast<size_t>(i)].present) continue;
        int mx = mmX + (party.members[static_cast<size_t>(i)].worldX / 16) * mmScale;
        int my = mmY + (party.members[static_cast<size_t>(i)].worldY / 16) * mmScale;
        int msz = largeMode ? std::max(8, mmScale) : std::max(5, mmScale);
        SDL_Rect mRim{mx - 1, my - 1, msz + 2, msz + 2};
        SDL_SetRenderDrawColor(ren, 12, 24, 16, 255);
        SDL_RenderFillRect(ren, &mRim);
        SDL_Rect pr{mx, my, msz, msz};
        SDL_SetRenderDrawColor(ren, 128, 232, 152, 255);
        SDL_RenderFillRect(ren, &pr);
    }
    const auto& leader = party.members[static_cast<size_t>(std::clamp(party.activeIndex, 0, 2))];
    if (leader.present) {
        int hx = mmX + (leader.worldX / 16) * mmScale + mmScale / 2;
        int hy = mmY + (leader.worldY / 16) * mmScale + mmScale / 2;
        int hsz = largeMode ? std::max(12, mmScale + 2) : std::max(8, mmScale + 2);
        int hh = hsz / 2;
        SDL_Rect outR{hx - hh - 2, hy - hh - 2, hsz + 4, hsz + 4};
        SDL_SetRenderDrawColor(ren, 255, 248, 226, 255);
        SDL_RenderFillRect(ren, &outR);
        SDL_Rect rimR{hx - hh - 1, hy - hh - 1, hsz + 2, hsz + 2};
        SDL_SetRenderDrawColor(ren, 28, 12, 10, 255);
        SDL_RenderFillRect(ren, &rimR);
        SDL_Rect core{hx - hh, hy - hh, hsz, hsz};
        SDL_SetRenderDrawColor(ren, 236, 58, 58, 255);
        SDL_RenderFillRect(ren, &core);
    }
}

int pickNearestMapMarker(const LivePartyState& party, int mmX, int mmY, int mmScale,
                         int tx, int ty, int maxDistPx) {
    int best = -1;
    int bestD2 = maxDistPx * maxDistPx;
    for (size_t i = 0; i < party.mapMarkers.size(); ++i) {
        const auto& m = party.mapMarkers[i];
        int cx = mmX + m.tileX * mmScale + mmScale / 2;
        int cy = mmY + m.tileY * mmScale + mmScale / 2;
        int dx = tx - cx;
        int dy = ty - cy;
        int d2 = dx * dx + dy * dy;
        if (d2 <= bestD2) {
            bestD2 = d2;
            best = static_cast<int>(i);
        }
    }
    return best;
}

const char* markerBadgeText(const LiveMapMarker& m) {
    switch (m.kind) {
        case MapMarkerKind::Portal:            return m.questLinked ? "Quest Exit" : "Exit";
        case MapMarkerKind::QuestObjective:    return "Target";
        case MapMarkerKind::QuestNpcAvailable: return "New Quest";
        case MapMarkerKind::QuestNpcTurnIn:    return "Turn In";
        case MapMarkerKind::QuestNpcActive:    return "Quest";
    }
    return "Marker";
}

RgbaColor markerColor(const LiveMapMarker& m) {
    switch (m.kind) {
        case MapMarkerKind::Portal:            return m.questLinked ? kColGoldHi : RgbaColor{92, 225, 255, 255};
        case MapMarkerKind::QuestObjective:    return {255, 210, 74, 255};
        case MapMarkerKind::QuestNpcAvailable: return {255, 224, 82, 255};
        case MapMarkerKind::QuestNpcTurnIn:    return {92, 230, 138, 255};
        case MapMarkerKind::QuestNpcActive:    return {202, 184, 152, 255};
    }
    return kColText;
}


void drawBevelFrame(SDL_Renderer* ren, const SDL_Rect& r, RgbaColor fill,
                    bool activeRim, bool pressed, bool withRivets = false) {
    if (r.w < 4 || r.h < 4) return;
    SDL_Rect shadow{r.x - 1, r.y - 1, r.w + 2, r.h + 2};
    SDL_SetRenderDrawColor(ren, 10, 8, 6, 255);
    SDL_RenderDrawRect(ren, &shadow);

    SDL_SetRenderDrawColor(ren, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRect(ren, &r);
    if (r.h >= 18 && !pressed) {
        SDL_Rect sheen{r.x + 2, r.y + 2, r.w - 4, std::max(4, r.h / 4)};
        SDL_SetRenderDrawColor(ren,
                               static_cast<uint8_t>(std::min(255, fill.r + 12)),
                               static_cast<uint8_t>(std::min(255, fill.g + 10)),
                               static_cast<uint8_t>(std::min(255, fill.b + 8)), 255);
        SDL_RenderFillRect(ren, &sheen);
    }

    if (pressed) {
        SDL_SetRenderDrawColor(ren, 16, 12, 10, 255);
        SDL_RenderDrawLine(ren, r.x, r.y, r.x + r.w - 1, r.y);
        SDL_RenderDrawLine(ren, r.x, r.y, r.x, r.y + r.h - 1);
        SDL_SetRenderDrawColor(ren, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b, 255);
        SDL_RenderDrawLine(ren, r.x, r.y + r.h - 1, r.x + r.w - 1, r.y + r.h - 1);
        SDL_RenderDrawLine(ren, r.x + r.w - 1, r.y, r.x + r.w - 1, r.y + r.h - 1);
    } else if (activeRim) {
        SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
        SDL_RenderDrawRect(ren, &r);
        SDL_Rect inner{r.x + 1, r.y + 1, r.w - 2, r.h - 2};
        SDL_SetRenderDrawColor(ren, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b, 255);
        SDL_RenderDrawRect(ren, &inner);
    } else {
        SDL_SetRenderDrawColor(ren, 114, 94, 70, 255);
        SDL_RenderDrawRect(ren, &r);
        SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
        SDL_RenderDrawLine(ren, r.x, r.y, r.x + r.w - 1, r.y);
        SDL_RenderDrawLine(ren, r.x, r.y, r.x, r.y + r.h - 1);
    }

    if (activeRim && !pressed && fill.r == kMenuFocus.r && fill.g == kMenuFocus.g && fill.b == kMenuFocus.b && r.w >= 60 && r.h >= 36) {
        SDL_SetRenderDrawColor(ren, 255, 220, 134, 255);
        for (int edge : {r.y + 3, r.y + r.h - 4}) {
            SDL_RenderDrawLine(ren, r.x + 3, edge, r.x + 14, edge);
            SDL_RenderDrawLine(ren, r.x + r.w - 15, edge, r.x + r.w - 4, edge);
        }
    }
    if (withRivets && r.w >= 32 && r.h >= 32) {
        const int rx[2] = {r.x + 4, r.x + r.w - 8};
        const int ry[2] = {r.y + 4, r.y + r.h - 8};
        for (int yy : ry) {
            for (int xx : rx) {
                SDL_Rect rv{xx, yy, 4, 4};
                SDL_SetRenderDrawColor(ren, activeRim ? kColGoldHi.r : kColBrass.r,
                                       activeRim ? kColGoldHi.g : kColBrass.g,
                                       activeRim ? kColGoldHi.b : kColBrass.b, 255);
                SDL_RenderFillRect(ren, &rv);
                SDL_Rect core{xx + 1, yy + 1, 2, 2};
                SDL_SetRenderDrawColor(ren, 34, 24, 16, 255);
                SDL_RenderFillRect(ren, &core);
            }
        }
    }
}

void drawGrimoireButton(SDL_Renderer* ren, int pressedId, int id, const SDL_Rect& r,
                        const char* lbl, RgbaColor baseFill, bool active = false, int scale = 2) {
    bool pressed = (pressedId == id);
    RgbaColor fill = pressed ? kColPressed : baseFill;
    drawBevelFrame(ren, r, fill, active, pressed, false);
    RgbaColor ink = (pressed || active) ? kColGoldHi : kColText;
    BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + (r.h - 8 * scale) / 2, scale,
                                     lbl, ink.r, ink.g, ink.b);
}

void drawKeycapTag(SDL_Renderer* ren, int rightX, int y, const char* tag) {
    int tw = BitmapText::measureWidth(tag, 2);
    int w = tw + 12;
    SDL_Rect cap{rightX - w, y, w, 24};
    SDL_SetRenderDrawColor(ren, 48, 36, 20, 255);
    SDL_RenderFillRect(ren, &cap);
    SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
    SDL_RenderDrawRect(ren, &cap);
    BitmapText::drawShadowed(ren, cap.x + 6, cap.y + 5, 2, tag, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
}

namespace deck {
constexpr RgbaColor bg{18,14,11,255}, rail{26,20,16,255}, channel{20,16,13,255};
constexpr RgbaColor brass{141,117,86,255}, gold{242,194,88,255}, accent{229,169,60,255};
constexpr RgbaColor muted{203,185,155,255}, focus{45,212,191,255}, onGold{20,17,15,255};
constexpr RgbaColor paper{239,225,196,255}, bronze{92,52,16,255};
constexpr RgbaColor edge{122,99,71,255};

SDL_Rect inner(SDL_Rect b, int n) { return {b.x+n,b.y+n,b.w-2*n,b.h-2*n}; }

struct Paint {
    SDL_Renderer* ren;
    const UiAssets* assets;
    std::string& buffer;

    void fill(SDL_Rect b, RgbaColor c) const {
        SDL_SetRenderDrawColor(ren,c.r,c.g,c.b,c.a);
        SDL_RenderFillRect(ren,&b);
    }
    void rim(SDL_Rect b, RgbaColor c, int width = 1) const {
        SDL_SetRenderDrawColor(ren,c.r,c.g,c.b,c.a);
        for (int i = 0; i < width; ++i) {
            const SDL_Rect line = inner(b,i);
            SDL_RenderDrawRect(ren,&line);
        }
    }
    void label(SDL_Rect b, std::string_view text, int size, RgbaColor c, bool centered = false) const {
        if (text.empty()) return;
        while (size > 1 && text.size()*6*size > size_t(b.w)) --size;
        const size_t count = std::min(text.size(),size_t(std::max(0,b.w)/(6*size)));
        buffer.assign(text.data(),count);
        if (count < text.size() && count >= 3) buffer.replace(count-3,3,"...");
        const int x = b.x + (centered ? (b.w-BitmapText::measureWidth(buffer,size))/2 : 0);
        BitmapText::draw(ren,x,b.y+(b.h-8*size)/2,size,buffer,c.r,c.g,c.b);
    }
    void paragraph(SDL_Rect b, std::string_view text, int size, RgbaColor c, bool centered,
                   size_t shown = std::string_view::npos) const {
        if (text.empty() || size <= 0 || b.w < 6 || b.h < 11) return;
        std::array<std::string_view,32> lines{};
        int n = 0, step = 0;
        do {
            n = 0;
            step = 11*size;
            const size_t cols = size_t(std::max(1,b.w/(6*size)));
            auto rest = text;
            while (!rest.empty() && n < int(lines.size())) {
                size_t end = std::min({cols,rest.size(),rest.find('\n')});
                if (end < rest.size() && rest[end] != '\n') {
                    const auto sp = rest.rfind(' ',end);
                    if (sp && sp != std::string_view::npos) end = sp;
                }
                lines[n++] = rest.substr(0,end);
                rest.remove_prefix(end);
                while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\n')) rest.remove_prefix(1);
            }
            if (step*n <= b.h || size == 1) break;
            --size;
        } while (size > 0);
        const int y = b.y+std::max(0,(b.h-step*n)/2);
        for (int i = 0; i < n && (i+1)*step <= b.h; ++i) {
            const auto offset = size_t(lines[i].data()-text.data());
            if (offset >= shown) break;
            const int x = centered ? b.x+(b.w-int(lines[i].size())*6*size)/2 : b.x;
            label({x,y+i*step,b.w,step},lines[i].substr(0,shown-offset),size,c);
        }
    }
    void gradient(SDL_Rect b, RgbaColor start, RgbaColor end) const {
        constexpr int steps = 12;
        for (int i = 0; i < steps; ++i) {
            auto lerp = [i](int a,int z) { return uint8_t(a+(z-a)*i/(steps-1)); };
            const int top = b.h*i/steps;
            fill({b.x,b.y+top,b.w,b.h*(i+1)/steps-top},
                 {lerp(start.r,end.r),lerp(start.g,end.g),lerp(start.b,end.b),255});
        }
    }
    void iron(SDL_Rect b, bool active = false, bool rivets = false) const {
        const int middle = b.h*52/100;
        gradient({b.x,b.y,b.w,middle},{39,32,26,255},{28,22,18,255});
        gradient({b.x,b.y+middle,b.w,b.h-middle},{28,22,18,255},{21,17,14,255});
        rim(b,active ? focus : brass,2);
        rim(inner(b,2),channel,2);
        rim(inner(b,4),{62,51,40,255});
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        fill({b.x+3,b.y+2,b.w-6,1},{248,226,176,70});
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
        if (rivets) for (int x : {b.x+10,b.x+b.w-10}) for (int y : {b.y+10,b.y+b.h-10}) {
            fill({x-3,y-3,6,6},{94,67,30,255});
            fill({x-2,y-2,4,4},gold);
        }
    }
    void sprite(Ornament id, SDL_Rect b) const {
        if (assets) assets->drawOrnament(ren,id,b);
    }
    void folio(SDL_Rect b, int /*side*/ = 34) const {
        iron(b, false, true);
    }
    void divider(int x, int y, int w) const {
        const int mid = x+w/2;
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        for (int i = 0; i < 16; ++i) {
            const int a = w*i/32, b = w*(i+1)/32;
            const RgbaColor color{accent.r,accent.g,accent.b,uint8_t(255-16*i)};
            fill({mid+a,y,b-a,1},color);
            fill({mid-b,y,b-a,1},color);
        }
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
        for (int dy = -6; dy <= 6; ++dy) {
            const int half = 6-std::abs(dy);
            fill({mid-half,y+dy,2*half+1,1},bronze);
            if (half) fill({mid-half+1,y+dy,2*half-1,1},gold);
        }
    }
    void seal(SDL_Rect b, std::string_view text) const {
        fill(b,{142,27,22,255});
        rim(b,{217,155,38,255});
        rim(inner(b,1),{168,65,55,255});
        label(inner(b,3),text,2,{255,249,236,255},true);
    }
    void key(SDL_Rect b, std::string_view text) const {
        gradient(b,{58,46,36,255},{32,25,20,255});
        rim(b,brass);
        label(b,text,2,gold,true);
    }
    void cta(SDL_Rect b, std::string_view text, bool down, int size = 3) const {
        gradient(b,down ? accent : gold,down ? gold : RgbaColor{197,135,24,255});
        rim(b,{248,226,176,255},2);
        label(inner(b,6),text,size,onGold,true);
    }
    void bust(SDL_Rect b, int portrait) const {
        fill(b,paper);
        if (assets) assets->drawBust(ren,portrait,inner(b,3));
        rim(b,edge,3);
    }
};
} // namespace deck
} // namespace

void HudBottom::shutdown() {
    if (bgCacheTex_) {
        SDL_DestroyTexture(bgCacheTex_);
        bgCacheTex_ = nullptr;
    }
    bgCacheRen_ = nullptr;
    bgCacheReady_ = false;
}

int HudBottom::resolvePauseTabIdx(const GameUiSnapshot& uiSnap, bool isSkillEquip, int fallbackTab) {
    if (isSkillEquip || uiSnap.inSkillEquip || uiSnap.uiViewState == 3 ||
        uiSnap.uiViewState == 9 || uiSnap.uiViewState == 12) {
        return 2; // Skill
    }
    if (uiSnap.uiViewState >= 1 && uiSnap.uiViewState <= 6) {
        return uiSnap.uiViewState - 1;
    }
    if (uiSnap.uiViewState == 7 || uiSnap.uiViewState == 8) {
        return 5; // System (Help/Settings)
    }
    if (uiSnap.gameState >= 4 && uiSnap.gameState <= 8) {
        return uiSnap.gameState - 3;
    }
    return std::clamp(fallbackTab, 0, 5);
}

bool HudBottom::tickVisualState(uint32_t nowMs, const LivePartyState& party) {
    bool changed = false;
    if (pressedId_ >= 0 && static_cast<int32_t>(nowMs - pressedUntilMs_) >= 0) {
        pressedId_ = -1;
        changed = true;
    }
    if (deleteConfirmSlot_ >= 0 && static_cast<int32_t>(nowMs - deleteConfirmUntilMs_) >= 0) {
        deleteConfirmSlot_ = -1;
        changed = true;
    }
    bool anyCritical = false;
    for (int i = 0; i < 3; ++i) {
        const auto& m = party.members[static_cast<size_t>(i)];
        if (m.present && m.maxHp > 0 && m.hp * 4 < m.maxHp) {
            anyCritical = true;
            break;
        }
    }
    bool nextBlink = anyCritical && (((nowMs / 450u) & 1u) != 0u);
    if (nextBlink != critBlinkOn_) {
        critBlinkOn_ = nextBlink;
        changed = true;
    }
    return changed;
}

BottomHudAction HudBottom::handleTouch(const InputState& input, const MapData& map,
                                       BottomScreenMode mode, bool inGameplayField,
                                       bool inPauseMenu,
                                       int activeSaveSlot,
                                       const std::array<bool, 4>& slotExists,
                                       const LivePartyState* party,
                                       int pauseTabIdx, bool confirmation, const GameUiSnapshot* ui) {
    BottomHudAction out;

    const int tx = input.touchX;
    const int ty = input.touchY;
    const int safeSlot = std::clamp(activeSaveSlot, 0, 3);
    const uint32_t nowMs = SDL_GetTicks();
    auto markPressed = [&](int id) {
        pressedId_ = id;
        pressedUntilMs_ = nowMs + 130u;
    };
    if (confirmation) {
        cancelDelete();
        if (input.touchJustPressed) {
            out.menuConfirm = hitRect(tx, ty, {16, 689, 118, 70});
            out.safeBack = hitRect(tx, ty, {142, 689, 118, 70});
        }
        return out;
    }
    auto handleDeleteTap = [&](int pressId) {
        markPressed(pressId);
        if (!slotExists[static_cast<size_t>(safeSlot)]) {
            deleteConfirmSlot_ = -1;
            return;
        }
        if (deleteConfirmSlot_ == safeSlot && static_cast<int32_t>(nowMs - deleteConfirmUntilMs_) < 0) {
            deleteConfirmSlot_ = -1;
            out.deleteSave = true;
        } else {
            deleteConfirmSlot_ = safeSlot;
            deleteConfirmUntilMs_ = nowMs + 3000u;
            out.deleteArmed = true;
        }
    };

    // Cutscenes own the whole deck, even if an old save overlay was open.
    if (mode == BottomScreenMode::CutsceneDeck) {
        bindMode_ = false;
        closeOverlay();
        if (!input.touchJustPressed || !ui || ui->awaitingChoice) return out;
        if (ui->canAdvanceDialog && hitRect(tx,ty,nextRect(0))) {
            markPressed(kPressIdCutNext);
            out.advanceDialog = true;
        } else if (ui->cutsceneSkipAvailable && hitRect(tx,ty,skipRect(0))) {
            markPressed(kPressIdCutSkip);
            out.skipCutscene = true;
        } else if (hitRect(tx,ty,speedRect(0))) {
            markPressed(kPressIdCutSpeed);
            out.toggleFastForward = true;
        }
        return out;
    }

    if (overlayView_ != BottomOverlayView::None) {
        if (!input.touchJustPressed) return out;
        if (hitRect(tx, ty, overlayBackRect(0))) {
            markPressed(kPressIdOverlayBack);
            overlayView_ = BottomOverlayView::None;
            deleteConfirmSlot_ = -1;
            out.overlayChanged = true;
            return out;
        }
        if (overlayView_ == BottomOverlayView::SaveStatePanel) {
            for (int s = 0; s < 4; ++s) {
                if (hitRect(tx, ty, saveSlotCardRect(s, 0))) {
                    markPressed(kPressIdSaveSlotBase + s);
                    deleteConfirmSlot_ = -1;
                    out.selectSaveSlot = s;
                    return out;
                }
            }
            if (hitRect(tx, ty, saveActionSaveRect(0))) {
                markPressed(kPressIdSave);
                deleteConfirmSlot_ = -1;
                out.quickSave = true;
                return out;
            }
            if (hitRect(tx, ty, saveActionLoadRect(0))) {
                markPressed(kPressIdLoad);
                deleteConfirmSlot_ = -1;
                out.quickLoad = true;
                return out;
            }
            if (hitRect(tx, ty, saveActionDelRect(0))) {
                handleDeleteTap(kPressIdDel);
                return out;
            }
        } else if (overlayView_ == BottomOverlayView::UpscalePanel) {
            for (int i = 0; i < 3; ++i) {
                SDL_Rect vr{24 + i * 330, 146, 316, 186};
                if (hitRect(tx, ty, vr)) {
                    markPressed(kPressIdGfxBase + i);
                    out.setGraphicsScale = i;
                    return out;
                }
            }
            if (hitRect(tx, ty, {24, 398, 232, 118})) {
                markPressed(kPressIdGfxBase + 10);
                out.setScaleFilter = 0;
                return out;
            }
            if (hitRect(tx, ty, {272, 398, 232, 118})) {
                markPressed(kPressIdGfxBase + 11);
                out.setScaleFilter = 1;
                return out;
            }
            if (hitRect(tx, ty, {520, 398, 232, 118})) {
                markPressed(kPressIdGfxBase + 12);
                out.swapScreens = true;
                return out;
            }
            if (hitRect(tx, ty, {768, 398, 232, 118})) {
                markPressed(kPressIdGfxBase + 13);
                out.toggleShowFps = true;
                return out;
            }
        } else if (overlayView_ == BottomOverlayView::QuestLogPanel) {
            if (handleQuestBodyTouch(tx, ty, 104, 646, party, nowMs)) {
                out.uiInteraction = true;
            }
            return out;
        } else if (overlayView_ == BottomOverlayView::MapPanel) {
            if (hitRect(tx, ty, mapWorldBtnRect(0))) {
                markPressed(kPressIdWorldMap);
                overlayView_ = BottomOverlayView::None;
                out.overlayChanged = true;
                out.openFullMap = true;
                return out;
            }
            if (party) {
                const SDL_Rect canvas{24, 104, 620, 560};
                if (hitRect(tx, ty, canvas) && map.width > 0 && map.height > 0) {
                    int mx = 0, my = 0, mScale = 1;
                    computeMapPanelOrigin(map, 0, mx, my, mScale);
                    int picked = pickNearestMapMarker(*party, mx, my, mScale, tx, ty, 28);
                    selectedMapMarker_ = picked;
                    out.uiInteraction = true;
                    return out;
                }
                const int total = static_cast<int>(party->mapMarkers.size());
                const int visible = 7;
                const int maxScroll = std::max(0, total - visible);
                mapListScroll_ = std::clamp(mapListScroll_, 0, maxScroll);
                for (int row = 0; row < visible; ++row) {
                    int idx = mapListScroll_ + row;
                    if (idx >= total) break;
                    SDL_Rect rr{672, 152 + row * 62, 316, 56};
                    if (hitRect(tx, ty, rr)) {
                        markPressed(kPressIdMapRowBase + row);
                        selectedMapMarker_ = idx;
                        out.uiInteraction = true;
                        return out;
                    }
                }
                if (maxScroll > 0) {
                    if (hitRect(tx, ty, {672, 600, 150, 48})) {
                        markPressed(kPressIdMapListUp);
                        mapListScroll_ = std::max(0, mapListScroll_ - 3);
                        out.uiInteraction = true;
                        return out;
                    }
                    if (hitRect(tx, ty, {838, 600, 150, 48})) {
                        markPressed(kPressIdMapListDown);
                        mapListScroll_ = std::min(maxScroll, mapListScroll_ + 3);
                        out.uiInteraction = true;
                        return out;
                    }
                }
            }
            return out;
        }
        return out;
    }

    if (mode == BottomScreenMode::TitleDeck) {
        if (!input.touchJustPressed) return out;
        if (hitRect(tx, ty, newGameRect(0))) { markPressed(400); out.titleNewGame = true; return out; }
        for (int i = 0; i < 4; ++i) {
            if (hitRect(tx, ty, tomeRect(i,0))) {
                markPressed(410 + i);
                if (slotExists[static_cast<size_t>(i)]) out.titleLoadSlot = i;
                return out;
            }
        }
        if (hitRect(tx, ty, preferenceRect(0,0))) {
            markPressed(420);
            overlayView_ = BottomOverlayView::UpscalePanel;
            out.overlayChanged = true;
            return out;
        }
        if (hitRect(tx, ty, preferenceRect(1,0))) {
            markPressed(421);
            out.cycleLanguage = true;
            return out;
        }
        return out;
    }

    if (mode == BottomScreenMode::ClassSelectDeck) {
        if (!input.touchJustPressed) return out;
        for (int i = 0; i < 6; ++i) {
            if (hitRect(tx, ty, classCardRect(i,0))) {
                markPressed(430 + i);
                out.selectClassId = i;
                return out;
            }
        }
        if (hitRect(tx, ty, classBackRect(0))) { markPressed(440); out.classSelectBack = true; return out; }
        if (hitRect(tx, ty, classStartRect(0))) { markPressed(441); out.confirmStartClass = true; return out; }
        return out;
    }

    if (mode == BottomScreenMode::ShopDeck) {
        if (!input.touchJustPressed || !party) return out;
        const auto& c = party->companion;
        int tabCount = c.shopIsStorage ? 2 : 3;

        for (int t = 0; t < tabCount; ++t) {
            if (hitRect(tx, ty, shopTabRect(t,0,c.shopIsStorage))) {
                markPressed(460 + t);
                out.setShopTab = t;
                return out;
            }
        }
        if (!c.shopIsStorage) {
            if (hitRect(tx, ty, shopAction(0,0))) { markPressed(470); out.shopConfirm = true; return out; }
            if (c.shopTab==2 && c.shopCanEnchant && c.shopCompareSlot>=0 && hitRect(tx, ty, shopAction(1,0))) { markPressed(471); out.shopEnchant = true; return out; }
            if (hitRect(tx, ty, shopAction(2,0))) { markPressed(472); out.safeBack = true; return out; }
        } else {
            if (hitRect(tx, ty, {28, 648, 476, 92})) { markPressed(470); out.shopConfirm = true; return out; }
            if (hitRect(tx, ty, {520, 648, 476, 92})) { markPressed(472); out.safeBack = true; return out; }
        }
        return out;
    }

    if (mode == BottomScreenMode::MixtureDeck) {
        if (!input.touchJustPressed) return out;
        if (hitRect(tx, ty, {844, 24, 152, 60})) { markPressed(480); out.safeBack = true; return out; }
        if (hitRect(tx, ty, {28, 648, 476, 92})) { markPressed(481); out.mixCraft = true; return out; }
        if (hitRect(tx, ty, {520, 648, 476, 92})) { markPressed(482); out.safeBack = true; return out; }
        return out;
    }

    if (mode == BottomScreenMode::WorldMapDeck) {
        if (!input.touchJustPressed || !party) return out;
        if (hitRect(tx, ty, {844, 24, 152, 60})) { markPressed(490); out.safeBack = true; return out; }
        const auto& regs = party->companion.worldRegions;
        const int visible = 7;
        const int maxScroll = std::max(0, static_cast<int>(regs.size()) - visible);
        worldListScroll_ = std::clamp(worldListScroll_, 0, maxScroll);
        for (int row = 0; row < visible; ++row) {
            int idx = worldListScroll_ + row;
            if (idx >= static_cast<int>(regs.size())) break;
            if (hitRect(tx, ty, {36, 128 + row * 68, 520, 58})) {
                markPressed(500 + row);
                out.selectWorldNode = regs[static_cast<size_t>(idx)].nodeId;
                return out;
            }
        }
        if (maxScroll > 0) {
            if (hitRect(tx, ty, {36, 614, 250, 54})) {
                worldListScroll_ = std::max(0, worldListScroll_ - 4);
                out.uiInteraction = true;
                return out;
            }
            if (hitRect(tx, ty, {306, 614, 250, 54})) {
                worldListScroll_ = std::min(maxScroll, worldListScroll_ + 4);
                out.uiInteraction = true;
                return out;
            }
        }
        if (hitRect(tx, ty, {592, 540, 396, 92})) { markPressed(510); out.worldWarp = true; return out; }
        if (hitRect(tx, ty, {592, 648, 396, 84})) { markPressed(511); out.safeBack = true; return out; }
        return out;
    }

    if (mode == BottomScreenMode::GameOverDeck) {
        if (!input.touchJustPressed) return out;
        if (hitRect(tx, ty, {64, 316, 896, 148})) { markPressed(520); out.gameOverResurrect = true; return out; }
        if (hitRect(tx, ty, {64, 500, 896, 148})) { markPressed(521); out.gameOverTitle = true; return out; }
        return out;
    }

    if (mode == BottomScreenMode::MenuDeck) {
        bindMode_ = false;
        if (input.touchJustPressed) {
            if (inPauseMenu) {
                for (int t = 0; t < 6; ++t) {
                    if (hitRect(tx, ty, menuTabRect(t, 0))) {
                        markPressed(kPressIdMenuTabBase + t);
                        out.selectMenuTab = t;
                        return out;
                    }
                }
                if (hitRect(tx, ty, {848, 16, 152, 58})) {
                    markPressed(kPressIdMenuResume);
                    out.openMenu = true;
                    return out;
                }
                if(pauseTabIdx==4 && party) {
                    const bool detail=party->journalDetail, completed=party->journalCompleted;
                    const int total=completed?party->completedCount:int(party->quests.size());
                    for(int i=0;i<2;++i) {
                        if(!detail && hitRect(tx,ty,journalTabBox(i,0))) {
                            out.journalTab=i;
                            out.uiInteraction=true;
                        }
                        const int next=party->journalIndex+(i?1:-1);
                        if(!detail && next>=0 && next<total && hitRect(tx,ty,journalStep(i,0))) {
                            out.journalTab=completed?1:0;
                            out.journalIndex=next;
                            out.uiInteraction=true;
                        }
                        if((i?journalScroll_<journalMax_:journalScroll_>0) && hitRect(tx,ty,journalArrow(i,0))) {
                            journalScroll_=std::clamp(journalScroll_+(i?4:-4),0,journalMax_);
                            out.uiInteraction=true;
                        }
                    }
                    if(!detail && hitRect(tx,ty,journalBack(0))) out.safeBack=true;
                    if(total && hitRect(tx,ty,journalButton(detail,0))) out.menuConfirm=true;
                    return out;
                }
                if (pauseTabIdx==2 && ty>=682) {
                    if (hitRect(tx,ty,gearAction(0,0))) { markPressed(kPressIdMenuBack); out.safeBack=true; return out; }
                    if (hitRect(tx,ty,gearAction(1,0))) { out.openSkillBind=true; return out; }
                    if (party && hitRect(tx,ty,gearAction(2,0))) {
                        const auto& arr = (skillPane_ == 0) ? party->learnedSkills : party->passiveSkills;
                        const auto& focus = arr[std::clamp(focusedSkillIdx_, 0, 7)];
                        if (focus.actId && focus.level < focus.maxLevel && focus.upgradeBlock.empty()) {
                            out.learnSkillActId = static_cast<int>(focus.actId);
                        } else {
                            out.openSkillBind = true;
                        }
                        return out;
                    }
                    return out;
                }
                if (pauseTabIdx==1 && ty>=682) {
                    if (hitRect(tx,ty,gearAction(0,0))) out.safeBack=true;
                    if (party && hitRect(tx,ty,gearAction(1,0)) && !party->menuEquip.selectedFromInventory &&
                        party->menuEquip.equipped[std::clamp(party->menuEquip.cursor,0,7)].present) out.menuConfirm=true;
                    if (party && party->menuEquip.selectedFromInventory && hitRect(tx,ty,gearAction(2,0))) out.menuConfirm=true;
                    return out;
                }
                if (hitRect(tx, ty, {16, 689, 118, 70})) { markPressed(kPressIdMenuOk); out.menuConfirm = true; return out; }
                if (hitRect(tx, ty, {142, 689, 118, 70})) { markPressed(kPressIdMenuBack); out.safeBack = true; return out; }
                for (int s = 0; s < 4; ++s) {
                    if (hitRect(tx, ty, pauseDockSlotRect(s, 0))) {
                        markPressed(kPressIdSaveSlotBase + s);
                        deleteConfirmSlot_ = -1;
                        out.selectSaveSlot = s;
                        return out;
                    }
                }
                if (hitRect(tx, ty, {532, 689, 154, 70})) { markPressed(kPressIdMenuSave); deleteConfirmSlot_ = -1; out.quickSave = true; return out; }
                if (hitRect(tx, ty, {694, 689, 154, 70})) { if (!slotExists[safeSlot]) return out; markPressed(kPressIdMenuLoad); deleteConfirmSlot_ = -1; out.quickLoad = true; return out; }
                if (hitRect(tx, ty, {856, 689, 152, 70})) { if (slotExists[safeSlot]) handleDeleteTap(kPressIdMenuDel); return out; }
                if (pauseTabIdx == 0) {
                    for (int i = 0; i < 5; ++i) {
                        if (!hitRect(tx, ty, statRowRect(i, 0))) continue;
                        out.selectStat = i;
                        out.spendStat = party && party->menuStats.statPoints > 0 &&
                                        hitRect(tx, ty, statPlusRect(i, 0));
                        out.uiInteraction = true;
                        return out;
                    }
                    for (int i = 0; i < 3; ++i) {
                        if (hitRect(tx, ty, menuPartySwitchRect(i, 0))) {
                            if (party && !party->members[static_cast<size_t>(i)].present) return out;
                            markPressed(kPressIdMenuCharBase + i);
                            out.selectMenuChar = i;
                            return out;
                        }
                    }
                    return out;
                }
                if (pauseTabIdx == 1) {
                    for(int i=0;i<5;++i) if(hitRect(tx,ty,bagTab(i,0))) {
                        out.selectBag=i;
                        return out;
                    }
                    for (int i = 0; i < 3; ++i) {
                        if (hitRect(tx, ty, menuPartySwitchRect(i, 0))) {
                            if (party && !party->members[static_cast<size_t>(i)].present) return out;
                            markPressed(kPressIdMenuCharBase + i);
                            out.selectMenuChar = i;
                            return out;
                        }
                    }
                    for (int s = 0; s < 8; ++s) {
                        const auto sr=gearRow(s,0);
                        if (hitRect(tx, ty, sr)) {
                            markPressed(kPressIdEquipSlotBase + s);
                            out.selectEquipSlot = s;
                            out.uiInteraction = true;
                            return out;
                        }
                    }
                    return out;
                }
                if (pauseTabIdx == 3) {
                    for (int i = 0; i < 3; ++i) {
                        const auto pr=partyCard(i,0);
                        if (hitRect(tx, ty, pr)) {
                            if (reserveFocus_ >= 0) return out; // Leader changes are blocked in the reserve picker.
                            if (party && !party->members[static_cast<size_t>(i)].present) return out;
                            if(hitRect(tx,ty,partyAiBox(i,0))) {
                                out.cycleAi=i;
                                out.uiInteraction=true;
                                return out;
                            }
                            markPressed(kPressIdPartyRowBase + i);
                            out.switchPartyIndex = i;
                            out.selectMenuChar = i;
                            return out;
                        }
                    }
                    if (party && !party->reserveMercs.empty() && hitRect(tx, ty, reserveTargetBox(0))) {
                        out.toggleReserveTarget = true;
                        out.uiInteraction = true;
                        return out;
                    }
                    if (party) {
                        if (party->reserveMercs.size() <= 8) reservePage_ = 0;
                        else if (hitRect(tx, ty, reservePageBox(0))) {
                            reservePage_ = 1 - reservePage_;
                            if (reserveFocus_ >= 0) out.focusReserveRow = reservePage_ * 8;
                            out.uiInteraction = true;
                            return out;
                        }
                        int row = 0;
                        for (size_t index = reservePage_ * 8; index < party->reserveMercs.size(); ++index) {
                            const auto& mc = party->reserveMercs[index];
                            if (row >= 8) break;
                            const auto mr=reserveCard(row,0);
                            if (hitRect(tx, ty, mr)) {
                                markPressed(540 + row);
                                // In the grid, the first tap selects the row just like top-panel touch.
                                if (reserveFocus_ >= 0 && reserveFocus_ != static_cast<int>(index))
                                    out.focusReserveRow = static_cast<int>(index);
                                else out.swapReserveSlot = mc.slotIdx;
                                return out;
                            }
                            ++row;
                        }
                    }
                    return out;
                }
                if (pauseTabIdx == 5) {
                    for (int i = 0; i < 3; ++i) {
                        SDL_Rect gr{40 + i * 149, 136, 142, 86};
                        if (hitRect(tx, ty, gr)) {
                            markPressed(kPressIdSysGfxBase + i);
                            out.setGraphicsScale = i;
                            return out;
                        }
                    }
                    if (hitRect(tx, ty, {40, 236, 142, 72})) {
                        markPressed(kPressIdSysGfxBase + 10);
                        out.setScaleFilter = 0;
                        return out;
                    }
                    if (hitRect(tx, ty, {189, 236, 142, 72})) {
                        markPressed(kPressIdSysGfxBase + 11);
                        out.setScaleFilter = 1;
                        return out;
                    }
                    if (hitRect(tx, ty, {338, 236, 142, 72})) {
                        markPressed(kPressIdSysGfxBase + 12);
                        out.toggleShowFps = true;
                        return out;
                    }
                    if (hitRect(tx, ty, {40, 348, 214, 72})) {
                        markPressed(kPressIdSysSpeed);
                        out.toggleFastForward = true;
                        return out;
                    }
                    if (hitRect(tx, ty, {266, 348, 214, 72})) {
                        markPressed(kPressIdSysSwap);
                        out.swapScreens = true;
                        return out;
                    }
                    if (hitRect(tx, ty, {40, 432, 440, 104})) {
                        markPressed(kPressIdSysLang);
                        out.cycleLanguage = true;
                        return out;
                    }
                    if (hitRect(tx, ty, {40, 548, 440, 104})) {
                        markPressed(kPressIdSysHelp);
                        out.openHelpGuide = true;
                        return out;
                    }
                    for (int s = 0; s < 4; ++s) {
                        SDL_Rect sr{536, 140 + s * 116, 448, 104};
                        if (hitRect(tx, ty, sr)) {
                            markPressed(kPressIdSysSaveSlotBase + s);
                            deleteConfirmSlot_ = -1;
                            out.selectSaveSlot = s;
                            return out;
                        }
                    }
                    return out;
                }
                if (hitRect(tx, ty, skillPageRect(0))) {
                    markPressed(kPressIdMenuPage);
                    out.togglePage = true;
                    return out;
                }
                for (int i = 0; i < 3; ++i) {
                    if (hitRect(tx, ty, menuPartySwitchRect(i, 0))) {
                        if (party && !party->members[static_cast<size_t>(i)].present) {
                            return out;
                        }
                        markPressed(kPressIdMenuCharBase + i);
                        selectedSkillIdx_ = -1;
                        out.selectMenuChar = i;
                        return out;
                    }
                }
                if (hitRect(tx, ty, skillGroupRect(0,0))) {
                    skillPane_ = 0;
                    selectedSkillIdx_ = -1;
                    out.toggleSkillPane = 0;
                    return out;
                }
                if (hitRect(tx, ty, skillGroupRect(1,0))) {
                    skillPane_ = 1;
                    selectedSkillIdx_ = -1;
                    out.toggleSkillPane = 1;
                    return out;
                }
                for (int i = 0; i < 8; ++i) {
                    if (hitRect(tx, ty, learnedSkillRect(i, 0))) {
                        if (!party) return out;
                        const auto& arr = (skillPane_ == 0) ? party->learnedSkills : party->passiveSkills;
                        const auto& ls = arr[static_cast<size_t>(i)];
                        if (ls.actId == 0) return out;
                        markPressed(kPressIdLearnedBase + i);
                        out.selectedLearnedSkill = i;
                        out.toggleSkillPane = skillPane_;
                        selectedSkillIdx_ = skillPane_ == 0 && ls.learned && party->menuCharIndex == party->activeIndex ? i : -1;
                        if (hitRect(tx, ty, skillUpgradeRect(i, 0)) &&
                            ls.level < ls.maxLevel && ls.upgradeBlock.empty())
                            out.learnSkillActId = static_cast<int>(ls.actId);
                        return out;
                    }
                }
                for (int i = 0; i < 6; ++i) {
                    if (hitRect(tx, ty, menuSkillSlotRect(i, 0))) {
                        markPressed(kPressIdMenuSlotBase + i);
                        if (skillPane_ == 0 && selectedSkillIdx_ >= 0) {
                            out.selectedLearnedSkill = selectedSkillIdx_;
                            out.assignSkillSlot = i;
                            selectedSkillIdx_ = -1;
                        } else {
                            out.openSkillBind = true;
                        }
                        return out;
                    }
                }
            } else {
                if (hitRect(tx, ty, {48, 188, 444, 156})) { markPressed(kPressIdCutNext); out.advanceDialog = true; return out; }
                if (hitRect(tx, ty, {532, 188, 444, 156})) { markPressed(kPressIdMenuBack); out.safeBack = true; return out; }
                if (hitRect(tx, ty, {48, 392, 444, 108})) { markPressed(kPressIdCutSpeed); out.toggleFastForward = true; return out; }
                for (int s = 0; s < 4; ++s) {
                    if (hitRect(tx, ty, menuQuickSlotRect(s, 0))) {
                        markPressed(kPressIdSaveSlotBase + s);
                        deleteConfirmSlot_ = -1;
                        out.selectSaveSlot = s;
                        return out;
                    }
                }
                if (hitRect(tx, ty, {520, 444, 146, 56})) { markPressed(kPressIdQuickSave); deleteConfirmSlot_ = -1; out.quickSave = true; return out; }
                if (hitRect(tx, ty, {674, 444, 146, 56})) { markPressed(kPressIdQuickLoad); deleteConfirmSlot_ = -1; out.quickLoad = true; return out; }
                if (hitRect(tx, ty, {828, 444, 148, 56})) { handleDeleteTap(kPressIdQuickDel); return out; }
            }
        }
        return out;
    }

    if (!input.touchDown && !input.touchJustPressed) return out;

    if (input.touchJustPressed) {
        if (hitRect(tx, ty, cmdMapZoomRect(0))) {
            markPressed(kPressIdMapZoom);
            overlayView_ = BottomOverlayView::MapPanel;
            out.overlayChanged = true;
            return out;
        }
        if (hitRect(tx, ty, cmdMapRect(0))) { markPressed(kPressIdMap); out.openFullMap = true; return out; }
        if (hitRect(tx, ty, cmdMenuRect(0))) { markPressed(kPressIdMenu); out.openMenu = true; return out; }
        if (hitRect(tx, ty, cmdSpeedRect(0))) {
            markPressed(kPressIdSpeed);
            out.toggleFastForward = true;
            return out;
        }
        if (hitRect(tx, ty, cmdBindRect(0))) {
            markPressed(kPressIdBind);
            bindMode_ = !bindMode_;
            return out;
        }
        if (hitRect(tx, ty, cmdDisplayRect(0))) {
            markPressed(kPressIdDisplay);
            overlayView_ = BottomOverlayView::UpscalePanel;
            out.overlayChanged = true;
            return out;
        }
        if (hitRect(tx, ty, cmdQuestModeRect(0))) {
            markPressed(kPressIdQuestMode);
            overlayView_ = BottomOverlayView::QuestLogPanel;
            questScrollLine_ = 0;
            out.overlayChanged = true;
            return out;
        }
        if (hitRect(tx, ty, cmdSaveModeRect(0))) {
            markPressed(kPressIdSaveMode);
            overlayView_ = BottomOverlayView::SaveStatePanel;
            deleteConfirmSlot_ = -1;
            out.overlayChanged = true;
            return out;
        }
        if (hitRect(tx, ty, cmdPageRect(0))) {
            markPressed(kPressIdPage);
            out.togglePage = true;
            return out;
        }

        if (bindMode_) {
            for (int b = 0; b < 3; ++b) {
                if (hitRect(tx, ty, bindPillRect(b, 0))) {
                    markPressed(kPressIdBindBase + b);
                    bindTarget_ = b;
                    return out;
                }
            }
        }

        for (int i = 0; i < 3; ++i) {
            if (hitRect(tx, ty, partyCardRect(i, 0))) {
                if (party && !party->members[static_cast<size_t>(i)].present) {
                    return out;
                }
                markPressed(kPressIdPartyBase + i);
                out.switchPartyIndex = i;
                return out;
            }
        }

        for (int i = 0; i < 6; ++i) {
            if (hitRect(tx, ty, skillBtnRect(i, 0))) {
                if (!bindMode_ && party && !party->slots[static_cast<size_t>(i)].occupied) {
                    return out;
                }
                markPressed(kPressIdSlotBase + i);
                if (bindMode_) {
                    out.assignBindTarget = bindTarget_;
                    out.assignBindSlot = i;
                } else {
                    out.castSlotIndex = i;
                }
                return out;
            }
        }
    }

    // Minimap marker inspection only (tap-to-move removed)
    if (input.touchJustPressed && party && map.width > 0 && map.height > 0) {
        const SDL_Rect mmArea{28, 53, 400, 232};
        if (hitRect(tx, ty, mmArea)) {
            int mmX = 0, mmY = 0, scale = 1;
            computeMinimapOrigin(map, 0, mmX, mmY, scale);
            selectedMapMarker_ = pickNearestMapMarker(*party, mmX, mmY, scale, tx, ty, 24);
            out.uiInteraction = true;
        }
    }
    return out;
}

bool HudBottom::handleQuestBodyTouch(int tx, int ty, int topY, int bodyH,
                                     const LivePartyState* party, uint32_t nowMs) {
    if (!party) return false;
    auto markPressed = [&](int id) {
        pressedId_ = id;
        pressedUntilMs_ = nowMs + 130u;
    };
    const int total = static_cast<int>(party->quests.size());
    if (total <= 0) return false;
    const int listH = bodyH;
    const int rowH = 68;
    const int rowGap = 6;
    const int listStartY = topY + 46;
    const int visibleRows = std::max(1, (listH - 110) / (rowH + rowGap));
    const int maxListScroll = std::max(0, total - visibleRows);
    questListScroll_ = std::clamp(questListScroll_, 0, maxListScroll);

    for (int r = 0; r < visibleRows; ++r) {
        int idx = questListScroll_ + r;
        if (idx >= total) break;
        SDL_Rect rr{36, listStartY + r * (rowH + rowGap), 360, rowH};
        if (hitRect(tx, ty, rr)) {
            markPressed(kPressIdQuestRowBase + r);
            if (selectedQuestIdx_ != idx) {
                selectedQuestIdx_ = idx;
                questScrollLine_ = 0;
            }
            return true;
        }
    }
    if (maxListScroll > 0) {
        const int btnY = topY + listH - 56;
        if (hitRect(tx, ty, {36, btnY, 174, 46})) {
            markPressed(kPressIdQuestListUp);
            questListScroll_ = std::max(0, questListScroll_ - 3);
            return true;
        }
        if (hitRect(tx, ty, {222, btnY, 174, 46})) {
            markPressed(kPressIdQuestListDown);
            questListScroll_ = std::min(maxListScroll, questListScroll_ + 3);
            return true;
        }
    }

    const int detBtnY = topY + bodyH - 56;
    if (cachedQuestMaxScroll_ > 0) {
        if (hitRect(tx, ty, {440, detBtnY, 136, 46})) {
            markPressed(kPressIdQuestUp);
            questScrollLine_ = std::max(0, questScrollLine_ - 3);
            return true;
        }
        if (hitRect(tx, ty, {848, detBtnY, 136, 46})) {
            markPressed(kPressIdQuestDown);
            questScrollLine_ = std::min(cachedQuestMaxScroll_, questScrollLine_ + 3);
            return true;
        }
    }
    return false;
}

void HudBottom::renderJournal(SDL_Renderer* ren,const LivePartyState& state,int oy,const UiAssets* assets) const {
    const deck::Paint p{ren,assets,deckText_};
    const bool detail=state.journalDetail, completed=state.journalCompleted;
    const int total=completed?state.completedCount:int(state.quests.size());
    const int index=state.journalIndex;
    char text[100];
    if(assets) assets->drawOrnament(ren,Ornament::Signpost,{30,oy+98,39,39});
    if(detail) p.label({88,oy+90,560,52},"Quest Detail Open",3,deck::gold);
    else {
        for(int i=0;i<2;++i) {
            auto b=journalTabBox(i,oy);
            std::snprintf(text,sizeof(text),i?"Completed (%d)":"Active (%d)",i?state.completedCount:int(state.quests.size()));
            if(i==int(completed)) p.cta(b,text,false,2);
            else { p.iron(b); p.label(b,text,2,kColText,true); }
            if(i?index+1<total:index>0) {
                p.iron(journalStep(i,oy));
                p.label(journalStep(i,oy),i?"Next >":"< Prev",2,deck::gold,true);
            }
        }
        p.iron(journalBack(oy));
        p.label(journalBack(oy),"Back (B)",2,kColText,true);
    }
    SDL_Rect sheet{24,oy+159,976,505};
    p.folio(sheet);
    if(index<0 || index>=total) {
        journalKey_=-1;
        journalMax_=journalScroll_=0;
        p.label(sheet,completed?"No completed quests":"No active quests",3,deck::muted,true);
        return;
    }
    const auto& q=completed?state.completedEntry:state.quests[index];
    if(assets) assets->drawOrnament(ren,q.complete?Ornament::Question:Ornament::Exclamation,{q.complete?54:56,oy+183,q.complete?24:20,30});
    p.seal({90,oy+180,158,36},q.isMainQuest?"MAIN QUEST":"SIDE QUEST");
    p.label({260,oy+179,484,38},completed?"Completed":q.complete?"Ready to Turn In":"In Progress",2,deck::gold);
    std::snprintf(text,sizeof(text),"%d / %d",index+1,total);
    p.label({760,oy+180,190,34},text,2,deck::muted,true);
    p.label({56,oy+221,904,48},q.title,3,deck::gold);
    auto field=[&](int x,const char* label,const std::string& value) {
        p.fill({x,oy+274,451,69},deck::rail);
        p.rim({x,oy+274,451,69},deck::brass);
        p.label({x+10,oy+276,432,24},label,2,deck::muted);
        p.label({x+10,oy+302,432,34},value.empty()?"-":value,2,kColText);
    };
    field(54,"Area",q.targetMapName);
    field(519,"Turn In NPC",q.turnInNpc);
    p.label({56,oy+347,420,26},"Objective",2,deck::gold);
    if(q.objectives.empty()) p.label({56,oy+376,896,28},completed?"Completed":"See notes",2,kColText);
    for(size_t i=0;i<q.objectives.size() && i<4;++i) {
        const auto& obj=q.objectives[i];
        int x=56+int(i%2)*460,y=oy+375+int(i/2)*25;
        p.label({x,y,336,24},obj.label,2,kColText);
        std::snprintf(text,sizeof(text),"%d/%d",obj.current,obj.required);
        p.label({x+338,y,108,24},text,2,deck::gold,true);
    }
    p.fill({54,oy+429,916,147},deck::rail);
    p.rim({54,oy+429,916,147},deck::brass);
    p.label({67,oy+432,788,24},"Adventurer's Journal  /  Notes",2,deck::gold);
    const auto& notes=q.summary.empty() && q.complete?q.completeSummary:q.summary;
    int key=int(q.questId)*4+2*int(completed)+int(detail);
    if(journalKey_!=key || journalNotes_!=notes) {
        journalKey_=key;
        journalNotes_=notes;
        journalLines_=wrapLines(notes,67,notes.size()+1);
        for(const auto& obj:q.objectives) if(!obj.dropSource.empty()) {
            auto drops=wrapLines("Drop: "+obj.dropSource,67);
            for(auto& line:drops) journalLines_.push_back(std::move(line));
        }
        journalScroll_=0;
        journalMax_=std::max(0,int(journalLines_.size())-5);
    }
    for(int i=0;i<5 && journalScroll_+i<int(journalLines_.size());++i)
        p.label({67,oy+457+i*22,810,22},journalLines_[journalScroll_+i],2,kColText);
    for(int i=0;i<2;++i) if(i?journalScroll_<journalMax_:journalScroll_>0) {
        auto b=journalArrow(i,oy);
        p.iron(b);
        p.label(b,i?"Down":"Up",2,deck::gold,true);
    }
    p.iron({54,oy+583,916,57});
    p.label({74,oy+588,380,46},"Completion Rewards",2,deck::gold);
    if(assets) assets->drawOrnament(ren,detail?Ornament::Pile:Ornament::Coin,{472,oy+600,detail?34:24,23});
    p.label({520,oy+588,420,46},q.rewardLabel,2,deck::gold);
    p.cta(journalButton(detail,oy),detail?"Close Detail / OK (A / B)":"View Full Detail (A)",false,2);
}

void HudBottom::renderQuestBody(SDL_Renderer* ren, const LivePartyState& party,
                                int oy, int topY, int bodyH) const {
    SDL_Rect listPanel{24, oy + topY, 384, bodyH};
    drawBevelFrame(ren, listPanel, kColSurface, false, false, true);
    char qHdr[40];
    std::snprintf(qHdr, sizeof(qHdr), "Active Quests (%zu)", party.quests.size());
    BitmapText::drawShadowed(ren, 40, oy + topY + 14, 2, qHdr, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    SDL_Rect detPanel{424, oy + topY, 576, bodyH};
    drawBevelFrame(ren, detPanel, kColSurface, false, false, true);

    const int total = static_cast<int>(party.quests.size());
    if (total == 0) {
        cachedQuestMaxScroll_ = 0;
        BitmapText::drawCenteredShadowed(ren, listPanel.x + listPanel.w / 2, oy + topY + bodyH / 2 - 16, 2,
                                         "No active quests", kColMuted.r, kColMuted.g, kColMuted.b);
        BitmapText::drawCenteredShadowed(ren, detPanel.x + detPanel.w / 2, oy + topY + bodyH / 2 - 20, 2,
                                         "Talk to NPCs marked ! to accept a quest.",
                                         kColMuted.r, kColMuted.g, kColMuted.b);
        return;
    }

    const int safeIdx = std::clamp(selectedQuestIdx_, 0, total - 1);
    const int rowH = 68;
    const int rowGap = 6;
    const int listStartY = oy + topY + 46;
    const int visibleRows = std::max(1, (bodyH - 110) / (rowH + rowGap));
    const int maxListScroll = std::max(0, total - visibleRows);
    const int curListScroll = std::clamp(questListScroll_, 0, maxListScroll);

    for (int r = 0; r < visibleRows; ++r) {
        int idx = curListScroll + r;
        if (idx >= total) break;
        const LiveQuestEntry& q = party.quests[static_cast<size_t>(idx)];
        bool sel = (idx == safeIdx);
        bool pressed = (pressedId_ == kPressIdQuestRowBase + r);
        SDL_Rect rr{36, listStartY + r * (rowH + rowGap), 360, rowH};
        drawBevelFrame(ren, rr, pressed ? kColPressed : (sel ? kMenuFocus : kColElevated), sel, pressed, false);

        const char* tag = q.isMainQuest ? "MAIN" : "SIDE";
        const RgbaColor tagCol = q.isMainQuest ? kColGoldHi : kColBrass;
        BitmapText::drawShadowed(ren, rr.x + 12, rr.y + 6, 2, tag, tagCol.r, tagCol.g, tagCol.b);
        if (q.complete) {
            BitmapText::drawShadowed(ren, rr.x + rr.w - 56, rr.y + 6, 2, "DONE", 92, 230, 138);
        }
        std::string shortTitle = q.title.size() > 26 ? (q.title.substr(0, 24) + "..") : q.title;
        BitmapText::drawShadowed(ren, rr.x + 12, rr.y + 26, 2, shortTitle,
                                 sel ? kColGoldHi.r : kColText.r,
                                 sel ? kColGoldHi.g : kColText.g,
                                 sel ? kColGoldHi.b : kColText.b);
    }

    if (maxListScroll > 0) {
        const int btnY = oy + topY + bodyH - 56;
        SDL_Rect upR{36, btnY, 174, 46};
        SDL_Rect dnR{222, btnY, 174, 46};
        drawBevelFrame(ren, upR, curListScroll > 0 ? kColElevated : kColSocket, false, pressedId_ == kPressIdQuestListUp, false);
        drawBevelFrame(ren, dnR, curListScroll < maxListScroll ? kColElevated : kColSocket, false, pressedId_ == kPressIdQuestListDown, false);
        BitmapText::drawCenteredShadowed(ren, upR.x + upR.w / 2, upR.y + 15, 2, "List Up",
                                         curListScroll > 0 ? kColText.r : kColDimText.r,
                                         curListScroll > 0 ? kColText.g : kColDimText.g,
                                         curListScroll > 0 ? kColText.b : kColDimText.b);
        BitmapText::drawCenteredShadowed(ren, dnR.x + dnR.w / 2, dnR.y + 15, 2, "List Down",
                                         curListScroll < maxListScroll ? kColText.r : kColDimText.r,
                                         curListScroll < maxListScroll ? kColText.g : kColDimText.g,
                                         curListScroll < maxListScroll ? kColText.b : kColDimText.b);
    }

    const LiveQuestEntry& q = party.quests[static_cast<size_t>(safeIdx)];
    int cy = oy + topY + 16;
    std::string hdrTitle = q.title.size() > 42 ? (q.title.substr(0, 40) + "..") : q.title;
    BitmapText::drawShadowed(ren, 444, cy, 2, hdrTitle, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    cy += 24;

    const char* statusTxt = q.complete ? "Ready to Turn In" : "In Progress";
    RgbaColor stCol = q.complete ? RgbaColor{92, 230, 138, 255} : kColGold;
    BitmapText::drawShadowed(ren, 444, cy, 2, q.isMainQuest ? "Main Quest" : "Side Quest",
                             kColMuted.r, kColMuted.g, kColMuted.b);
    int stW = BitmapText::measureWidth(statusTxt, 2);
    BitmapText::drawShadowed(ren, 980 - stW, cy, 2, statusTxt, stCol.r, stCol.g, stCol.b);
    cy += 24;

    if (!q.targetMapName.empty() || !q.turnInNpc.empty()) {
        if (!q.targetMapName.empty()) {
            const bool here = (q.targetMapId == party.mapId);
            std::string areaLine = "Area: " + q.targetMapName;
            if (here) areaLine += " (Here)";
            if (areaLine.size() > 44) areaLine = areaLine.substr(0, 42) + "..";
            BitmapText::drawShadowed(ren, 444, cy, 2, areaLine,
                                     here ? 92 : 120,
                                     here ? 230 : 216,
                                     here ? 138 : 250);
            cy += 22;
        }
        if (!q.turnInNpc.empty()) {
            std::string npcLine = "NPC: " + q.turnInNpc;
            if (npcLine.size() > 44) npcLine = npcLine.substr(0, 42) + "..";
            BitmapText::drawShadowed(ren, 444, cy, 2, npcLine, kColText.r, kColText.g, kColText.b);
            cy += 22;
        }
    }

    // Structured "Next Step & Objectives" box
    const int detBtnY = oy + topY + bodyH - 56;
    const int maxObjSpace = std::max(64, (detBtnY - 92) - (cy + 4));
    int usedObjH = 38;
    size_t drawnObjCount = 0;
    for (const auto& obj : q.objectives) {
        int rowStep = obj.dropSource.empty() ? 26 : 42;
        if (drawnObjCount > 0 && usedObjH + rowStep > maxObjSpace) break;
        usedObjH += rowStep;
        ++drawnObjCount;
    }
    SDL_Rect objBox{440, cy + 4, 544, usedObjH};
    drawBevelFrame(ren, objBox, kColSocket, false, false, false);
    const bool repeatTitle = q.actionHint.empty() || q.actionHint == q.title;
    std::string nextLine = repeatTitle
        ? (q.complete ? "Ready to turn in" : (q.summary.empty() ? "Objectives" : "Next: See notes below"))
        : "Next: " + q.actionHint;
    if (BitmapText::measureWidth(nextLine, 2) > 520) {
        while (nextLine.size() > 3 && BitmapText::measureWidth(nextLine + "..", 2) > 520) {
            nextLine.pop_back();
        }
        nextLine += "..";
    }
    BitmapText::drawShadowed(ren, 452, objBox.y + 10, 2, nextLine,
                             q.complete ? 92 : kColGoldHi.r,
                             q.complete ? 230 : kColGoldHi.g,
                             q.complete ? 138 : kColGoldHi.b);
    int oyObj = objBox.y + 36;
    for (size_t oi = 0; oi < drawnObjCount; ++oi) {
        const auto& obj = q.objectives[oi];
        SDL_Rect chk{452, oyObj + 2, 12, 12};
        SDL_SetRenderDrawColor(ren, obj.done ? 92 : kColGold.r,
                               obj.done ? 230 : kColGold.g,
                               obj.done ? 138 : kColGold.b, 255);
        if (obj.done) SDL_RenderFillRect(ren, &chk);
        else SDL_RenderDrawRect(ren, &chk);

        char prog[24] = {};
        int pw = 0;
        if (obj.required > 0) {
            std::snprintf(prog, sizeof(prog), "%d/%d", obj.current, obj.required);
            pw = BitmapText::measureWidth(prog, 2);
            SDL_Rect track{892, oyObj+18, 80, 4};
            SDL_SetRenderDrawColor(ren, 91, 70, 51, 255);
            SDL_RenderFillRect(ren, &track);
            track.w = static_cast<int>(80.0f * std::clamp(float(obj.current)/obj.required, 0.0f, 1.0f));
            SDL_SetRenderDrawColor(ren, 111, 211, 177, 255);
            if (track.w) SDL_RenderFillRect(ren, &track);
            BitmapText::drawShadowed(ren, 972 - pw, oyObj, 2, prog,
                                     obj.done ? 92 : kColGoldHi.r,
                                     obj.done ? 230 : kColGoldHi.g,
                                     obj.done ? 138 : kColGoldHi.b);
        }

        const int availW = (pw > 0 ? (960 - pw) : 972) - 472;
        std::string olbl = obj.label == q.title ? "Progress" : obj.label;
        if (BitmapText::measureWidth(olbl, 2) > availW) {
            while (olbl.size() > 3 && BitmapText::measureWidth(olbl + "..", 2) > availW) {
                olbl.pop_back();
            }
            olbl += "..";
        }
        BitmapText::drawShadowed(ren, 472, oyObj, 2, olbl,
                                 obj.done ? 92 : kColText.r,
                                 obj.done ? 230 : kColText.g,
                                 obj.done ? 138 : kColText.b);
        if (!obj.dropSource.empty()) {
            std::string dropLine = "Drop: " + obj.dropSource;
            if (dropLine.size() > 41) dropLine = dropLine.substr(0, 39) + "..";
            BitmapText::drawShadowed(ren, 472, oyObj + 20, 2, dropLine,
                                     kColMuted.r, kColMuted.g, kColMuted.b);
            oyObj += 42;
        } else {
            oyObj += 26;
        }
    }
    cy = objBox.y + usedObjH + 10;

    const int descH = std::max(72, (detBtnY - 10) - cy);
    SDL_Rect descBox{440, cy, 544, descH};
    drawBevelFrame(ren, descBox, kColSocket, false, false, false);
    BitmapText::drawShadowed(ren, descBox.x + 14, descBox.y + 5, 2, "NOTES",
                             kColMuted.r, kColMuted.g, kColMuted.b);

    BitmapText::drawShadowed(ren, descBox.x + 116, descBox.y + 5, 2, q.rewardLabel,
                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    std::string bodyText = q.summary;
    if (bodyText.empty() && q.complete) bodyText = q.completeSummary;
    if (bodyText.empty()) bodyText = "No description available for this quest.";
    const std::vector<std::string> lines = wrapLines(bodyText, 42, 64);
    const int lineH = 22;
    const int visibleLines = std::max(1, (descH - 30) / lineH);
    const int maxScroll = std::max(0, static_cast<int>(lines.size()) - visibleLines);
    cachedQuestMaxScroll_ = maxScroll;
    const int curScroll = std::clamp(questScrollLine_, 0, maxScroll);

    SDL_Rect clip{descBox.x + 4, descBox.y + 20, descBox.w - 8, descBox.h - 24};
    SDL_RenderSetClipRect(ren, &clip);
    int ly = descBox.y + 24;
    for (int i = 0; i < visibleLines; ++i) {
        int li = curScroll + i;
        if (li >= static_cast<int>(lines.size())) break;
        BitmapText::drawShadowed(ren, descBox.x + 14, ly, 2, lines[static_cast<size_t>(li)],
                                 kColText.r, kColText.g, kColText.b);
        ly += lineH;
    }
    SDL_RenderSetClipRect(ren, nullptr);

    SDL_Rect upB{440, detBtnY, 136, 46};
    SDL_Rect dnB{848, detBtnY, 136, 46};
    bool canUp = (curScroll > 0);
    bool canDn = (curScroll < maxScroll);
    drawBevelFrame(ren, upB, canUp ? kColElevated : kColSocket, false, pressedId_ == kPressIdQuestUp, false);
    drawBevelFrame(ren, dnB, canDn ? kColElevated : kColSocket, false, pressedId_ == kPressIdQuestDown, false);
    BitmapText::drawCenteredShadowed(ren, upB.x + upB.w / 2, upB.y + 15, 2, "Scroll Up",
                                     canUp ? kColText.r : kColDimText.r,
                                     canUp ? kColText.g : kColDimText.g,
                                     canUp ? kColText.b : kColDimText.b);
    BitmapText::drawCenteredShadowed(ren, dnB.x + dnB.w / 2, dnB.y + 15, 2, "Scroll Dn",
                                     canDn ? kColText.r : kColDimText.r,
                                     canDn ? kColText.g : kColDimText.g,
                                     canDn ? kColText.b : kColDimText.b);
    char pgTxt[32];
    if (lines.empty()) {
        std::snprintf(pgTxt, sizeof(pgTxt), "0 / 0");
    } else {
        int endLine = std::min(static_cast<int>(lines.size()), curScroll + visibleLines);
        std::snprintf(pgTxt, sizeof(pgTxt), "Lines %d-%d / %zu", curScroll + 1, endLine, lines.size());
    }
    BitmapText::drawCenteredShadowed(ren, 712, detBtnY + 15, 2, pgTxt, kColMuted.r, kColMuted.g, kColMuted.b);
}

void HudBottom::renderStaticChrome(SDL_Renderer* ren, int oy) const {
    SDL_Rect bg{0, oy, 1024, 768};
    SDL_SetRenderDrawColor(ren, kColBg.r, kColBg.g, kColBg.b, 255);
    SDL_RenderFillRect(ren, &bg);

    // Subtle forged-leather horizontal grain across backdrop
    SDL_SetRenderDrawColor(ren, kColBg.r + 3, kColBg.g + 2, kColBg.b + 2, 255);
    for (int y = oy + 12; y < oy + 756; y += 6) {
        SDL_RenderDrawLine(ren, 12, y, 1011, y);
    }

    SDL_Rect outerTrim{8, oy + 8, 1008, 752};
    SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
    SDL_RenderDrawRect(ren, &outerTrim);
    SDL_Rect innerTrim{10, oy + 10, 1004, 748};
    SDL_SetRenderDrawColor(ren, 74, 58, 40, 255);
    SDL_RenderDrawRect(ren, &innerTrim);

    // Ornate Carnia gold corner filigree clasps
    constexpr int kArm = 16;
    SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
    SDL_Rect c1{8, oy + 8, kArm, 2}; SDL_RenderFillRect(ren, &c1);
    SDL_Rect c2{8, oy + 8, 2, kArm}; SDL_RenderFillRect(ren, &c2);
    SDL_Rect c3{1016 - kArm, oy + 8, kArm, 2}; SDL_RenderFillRect(ren, &c3);
    SDL_Rect c4{1014, oy + 8, 2, kArm}; SDL_RenderFillRect(ren, &c4);
    SDL_Rect c5{8, oy + 758, kArm, 2}; SDL_RenderFillRect(ren, &c5);
    SDL_Rect c6{8, oy + 760 - kArm, 2, kArm}; SDL_RenderFillRect(ren, &c6);
    SDL_Rect c7{1016 - kArm, oy + 758, kArm, 2}; SDL_RenderFillRect(ren, &c7);
    SDL_Rect c8{1014, oy + 760 - kArm, 2, kArm}; SDL_RenderFillRect(ren, &c8);
    SDL_SetRenderDrawColor(ren, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b, 255);
    SDL_Rect s1{8, oy + 8, 2, 2}; SDL_RenderFillRect(ren, &s1);
    SDL_Rect s2{1014, oy + 8, 2, 2}; SDL_RenderFillRect(ren, &s2);
    SDL_Rect s3{8, oy + 758, 2, 2}; SDL_RenderFillRect(ren, &s3);
    SDL_Rect s4{1014, oy + 758, 2, 2}; SDL_RenderFillRect(ren, &s4);
}

bool HudBottom::ensureStaticChromeCache(SDL_Renderer* ren) const {
    if (bgCacheTex_ && bgCacheRen_ == ren && bgCacheReady_) {
        return true;
    }
    SDL_RendererInfo info{};
    if (SDL_GetRendererInfo(ren, &info) != 0 || (info.flags & SDL_RENDERER_TARGETTEXTURE) == 0) {
        return false;
    }
    if (bgCacheRen_ != ren && bgCacheTex_) {
        SDL_DestroyTexture(bgCacheTex_);
        bgCacheTex_ = nullptr;
    }
    if (!bgCacheTex_) {
        bgCacheTex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, 1024, 768);
        if (!bgCacheTex_) return false;
        bgCacheRen_ = ren;
    }
    SDL_Texture* prevTarget = SDL_GetRenderTarget(ren);
    if (SDL_SetRenderTarget(ren, bgCacheTex_) != 0) {
        return false;
    }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    renderStaticChrome(ren, 0);
    SDL_SetRenderTarget(ren, prevTarget);
    bgCacheReady_ = true;
    return true;
}

void HudBottom::render(SDL_Renderer* ren,
                       TileRenderer& tileRenderer, const MapData& map,
                       const LivePartyState& party, const GameUiSnapshot& uiSnap,
                       const ButtonSkillBindings& bindings,
                       BottomScreenMode mode, int ffSpeed, bool dualWindow,
                       const std::string& statusToast, const UiAssets* uiAssets,
                       int activeSaveSlot, const std::array<bool, 4>& slotExists,
                       bool isSkillEquip, bool inPauseMenu, bool screensSwapped,
                       int graphicsScaleMode, int languageId,
                       int scaleFilter, bool showFps) const {
    if (!ren) return;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    const int oy = dualWindow ? 0 : 768;
    const int safeSlot = std::clamp(activeSaveSlot, 0, 3);
    const bool delArmed = (deleteConfirmSlot_ == safeSlot);
    const char* delLabel = delArmed ? "Sure?" : "Del";
    const RgbaColor delFill = delArmed ? RgbaColor{128, 36, 36, 255} : RgbaColor{74, 34, 34, 255};

    const bool chronicle = mode == BottomScreenMode::CutsceneDeck;
    const bool front = chronicle || (overlayView_ == BottomOverlayView::None &&
        (mode == BottomScreenMode::TitleDeck || mode == BottomScreenMode::ClassSelectDeck));
    if (front) {
        deck::Paint{ren,uiAssets,deckText_}.fill({0,oy,1024,768},deck::bg);
    } else if (oy == 0 && ensureStaticChromeCache(ren)) {
        SDL_Rect dst{0, 0, 1024, 768};
        SDL_RenderCopy(ren, bgCacheTex_, nullptr, &dst);
    } else {
        renderStaticChrome(ren, oy);
    }

    auto drawSwappedPill = [&]() {
        if (!screensSwapped) return;
        if (front) {
            deck::Paint{ren,uiAssets,deckText_}.label({814,oy,186,20},"R2 Swap Back",2,deck::gold,true);
            return;
        }
        const SDL_Rect pill = inPauseMenu ? SDL_Rect{800, oy + 668, 200, 14}
                                         : SDL_Rect{818, oy + 12, 186, 28};
        drawBevelFrame(ren, pill, kColHover, true, false, false);
        BitmapText::drawCenteredShadowed(ren, pill.x + pill.w / 2, pill.y + (inPauseMenu ? 3 : 7), inPauseMenu ? 1 : 2,
                                         "R2: Swap Back", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    };

    if (chronicle) {
        renderChronicle(ren,oy,uiSnap,uiAssets,ffSpeed,statusToast);
        drawSwappedPill();
        return;
    }

    auto drawButton = [&](int id, const SDL_Rect& r, const char* lbl,
                          RgbaColor baseFill, bool active = false, int scale = 2) {
        drawGrimoireButton(ren, pressedId_, id, r, lbl, baseFill, active, scale);
    };

    if (overlayView_ == BottomOverlayView::SaveStatePanel) {
        SDL_Rect hdr{24, oy + 16, 976, 76};
        drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
        BitmapText::drawShadowed(ren, 44, oy + 32, 3, "Save States", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        BitmapText::drawShadowed(ren, 44, oy + 64, 2, "Pick a slot to save, load, or delete.",
                                 kColMuted.r, kColMuted.g, kColMuted.b);
        drawButton(kPressIdOverlayBack, overlayBackRect(oy), "Back", {56, 36, 34, 255}, false, 2);

        for (int s = 0; s < 4; ++s) {
            SDL_Rect r = saveSlotCardRect(s, oy);
            bool sel = (s == safeSlot);
            bool exists = slotExists[static_cast<size_t>(s)];
            bool pressed = (pressedId_ == kPressIdSaveSlotBase + s);
            drawBevelFrame(ren, r, pressed ? kColPressed : (sel ? kColHover : kColSurface), sel, pressed, true);

            char title[24];
            if (s == 3) std::snprintf(title, sizeof(title), "Auto-Save");
            else std::snprintf(title, sizeof(title), "Slot %d", s + 1);
            BitmapText::drawShadowed(ren, r.x + 24, r.y + 24, 3, title,
                                     sel ? kColGoldHi.r : kColText.r,
                                     sel ? kColGoldHi.g : kColText.g,
                                     sel ? kColGoldHi.b : kColText.b);
            if (sel) {
                SDL_Rect selPill{r.x + r.w - 132, r.y + 22, 108, 28};
                drawBevelFrame(ren, selPill, {58, 44, 22, 255}, true, false, false);
                BitmapText::drawCenteredShadowed(ren, selPill.x + selPill.w / 2, selPill.y + 6, 2,
                                                 "Selected", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
            }

            SDL_Rect statusBar{r.x + 24, r.y + 92, r.w - 48, 52};
            drawBevelFrame(ren, statusBar, kColSocket, false, false, false);
            SDL_Rect pip{statusBar.x + 14, statusBar.y + 16, 20, 20};
            SDL_SetRenderDrawColor(ren, exists ? 92 : 68, exists ? 210 : 54, exists ? 132 : 46, 255);
            SDL_RenderFillRect(ren, &pip);
            BitmapText::drawShadowed(ren, statusBar.x + 48, statusBar.y + 18, 2,
                                     exists ? "Saved" : "Empty",
                                     exists ? 168 : kColDimText.r,
                                     exists ? 232 : kColDimText.g,
                                     exists ? 188 : kColDimText.b);
        }

        char sLbl[24], lLbl[24], dLbl[24];
        if (safeSlot == 3) {
            std::snprintf(sLbl, sizeof(sLbl), "Auto Only");
            std::snprintf(lLbl, sizeof(lLbl), "Load AUTO");
            if (delArmed) std::snprintf(dLbl, sizeof(dLbl), "Confirm Delete");
            else std::snprintf(dLbl, sizeof(dLbl), "Delete AUTO");
            const deck::Paint disabled{ren, uiAssets, deckText_};
            SDL_Rect saveR = saveActionSaveRect(oy);
            disabled.iron(saveR);
            disabled.label(saveR, sLbl, 2, kColDimText, true);
        } else {
            std::snprintf(sLbl, sizeof(sLbl), "Save Slot %d", safeSlot + 1);
            std::snprintf(lLbl, sizeof(lLbl), "Load Slot %d", safeSlot + 1);
            if (delArmed) std::snprintf(dLbl, sizeof(dLbl), "Confirm Delete");
            else std::snprintf(dLbl, sizeof(dLbl), "Delete Slot %d", safeSlot + 1);
            drawButton(kPressIdSave, saveActionSaveRect(oy), sLbl, {38, 60, 44, 255}, false, 2);
        }
        drawButton(kPressIdLoad, saveActionLoadRect(oy), lLbl, {62, 48, 30, 255}, false, 2);
        drawButton(kPressIdDel, saveActionDelRect(oy), dLbl, delFill, delArmed, 2);

        if (!statusToast.empty()) {
            SDL_Rect ribbon{224, oy + 644, 576, 42};
            drawBevelFrame(ren, ribbon, kColHudHdr, true, false);
            BitmapText::drawCenteredShadowed(ren, 512, ribbon.y + 13, 2, statusToast,
                                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        } else {
            BitmapText::drawCenteredShadowed(ren, 512, oy + 658, 2,
                                             "Tap Back to return to the game.",
                                             kColMuted.r, kColMuted.g, kColMuted.b);
        }
        drawSwappedPill();
        return;
    }

    if (overlayView_ == BottomOverlayView::UpscalePanel) {
        SDL_Rect hdr{24, oy + 16, 976, 76};
        drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
        BitmapText::drawShadowed(ren, 44, oy + 32, 3, "Display", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        BitmapText::drawShadowed(ren, 44, oy + 64, 2, "Native viewport, filter, swap, and FPS HUD",
                                 kColMuted.r, kColMuted.g, kColMuted.b);
        drawButton(kPressIdOverlayBack, overlayBackRect(oy), "Back", {56, 36, 34, 255}, false, 2);

        BitmapText::drawShadowed(ren, 26, oy + 114, 2, "Camera Viewport",
                                 kColGold.r, kColGold.g, kColGold.b);
        static constexpr const char* kVpTitles[3] = {"Native 1x", "Close Zoom", "Classic 3:2"};
        static constexpr const char* kVpSub[3]    = {"512x384 -> 1024x768", "World height: 192", "480x320 Framed"};
        static constexpr const char* kVpDesc[3]   = {
            "Exact 2x full screen",
            "Closer view for combat",
            "Original handheld ratio"
        };
        const int curVp = std::clamp(graphicsScaleMode, 0, 2);
        for (int i = 0; i < 3; ++i) {
            SDL_Rect r{24 + i * 330, oy + 146, 316, 186};
            bool sel = (i == curVp);
            bool pressed = (pressedId_ == kPressIdGfxBase + i);
            drawBevelFrame(ren, r, pressed ? kColPressed : (sel ? kColHover : kColSurface), sel, pressed, true);
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 34, 3, kVpTitles[i],
                                             sel ? kColGoldHi.r : kColText.r,
                                             sel ? kColGoldHi.g : kColText.g,
                                             sel ? kColGoldHi.b : kColText.b);
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 84, 2, kVpSub[i],
                                             kColGold.r, kColGold.g, kColGold.b);
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 122, 2, kVpDesc[i],
                                             kColMuted.r, kColMuted.g, kColMuted.b);
            if (sel) {
                SDL_Rect badge{r.x + r.w - 94, r.y + 14, 78, 24};
                drawBevelFrame(ren, badge, kColHudHdr, true, false);
                BitmapText::drawCenteredShadowed(ren, badge.x + badge.w / 2, badge.y + 5, 1, "ACTIVE",
                                                 kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
            }
        }

        BitmapText::drawShadowed(ren, 26, oy + 362, 2, "Scaling Filter & Utilities",
                                 kColGold.r, kColGold.g, kColGold.b);
        const bool isSmooth = (scaleFilter != 0);
        auto drawUtilCard = [&](int id, const SDL_Rect& r, const char* title, const char* sub, bool active) {
            bool pressed = (pressedId_ == id);
            drawBevelFrame(ren, r, pressed ? kColPressed : (active ? kColHover : kColSurface), active, pressed, active);
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 28, 2, title,
                                             active ? kColGoldHi.r : kColText.r,
                                             active ? kColGoldHi.g : kColText.g,
                                             active ? kColGoldHi.b : kColText.b);
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 66, 2, sub,
                                             active ? kColGold.r : kColMuted.r,
                                             active ? kColGold.g : kColMuted.g,
                                             active ? kColGold.b : kColMuted.b);
        };
        drawUtilCard(kPressIdGfxBase + 10, {24, oy + 398, 232, 118}, "Pixel Crisp", "Nearest 2x", !isSmooth);
        drawUtilCard(kPressIdGfxBase + 11, {272, oy + 398, 232, 118}, "Soft Smooth", "Bilinear blend", isSmooth);
        drawUtilCard(kPressIdGfxBase + 12, {520, oy + 398, 232, 118}, "Swap Screens",
                     screensSwapped ? "Swapped (R2)" : "Standard (R2)", screensSwapped);
        drawUtilCard(kPressIdGfxBase + 13, {768, oy + 398, 232, 118}, "FPS HUD",
                     showFps ? "ON" : "OFF", showFps);

        SDL_Rect infoBox{24, oy + 586, 976, 148};
        drawBevelFrame(ren, infoBox, kColSurface, false, false, false);
        BitmapText::drawCenteredShadowed(ren, 512, infoBox.y + 30, 2,
                                         "Changes apply right away. Text stays crisp at 1.0x.",
                                         kColText.r, kColText.g, kColText.b);
        if (!statusToast.empty()) {
            SDL_Rect ribbon{262, infoBox.y + 76, 500, 42};
            drawBevelFrame(ren, ribbon, kColHudHdr, true, false);
            BitmapText::drawCenteredShadowed(ren, 512, ribbon.y + 13, 2, statusToast,
                                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        } else {
            BitmapText::drawCenteredShadowed(ren, 512, infoBox.y + 84, 2,
                                             "Saved automatically to saves/display.cfg.",
                                             kColMuted.r, kColMuted.g, kColMuted.b);
        }
        drawSwappedPill();
        return;
    }

    if (overlayView_ == BottomOverlayView::QuestLogPanel) {
        SDL_Rect hdr{24, oy + 16, 976, 76};
        drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
        BitmapText::drawShadowed(ren, 44, oy + 28, 3, "Quest Journal", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        char sub[48];
        if (party.quests.empty()) std::snprintf(sub, sizeof(sub), "No active quests");
        else std::snprintf(sub, sizeof(sub), "%zu active quest%s", party.quests.size(), party.quests.size() == 1 ? "" : "s");
        BitmapText::drawShadowed(ren, 44, oy + 62, 2, sub, kColMuted.r, kColMuted.g, kColMuted.b);
        drawButton(kPressIdOverlayBack, overlayBackRect(oy), "Back", {56, 36, 34, 255}, false, 2);
        renderQuestBody(ren, party, oy, 104, 646);
        drawSwappedPill();
        return;
    }

    if (overlayView_ == BottomOverlayView::HelpGuidePanel) {
        SDL_Rect hdr{24, oy + 16, 976, 76};
        drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
        BitmapText::drawShadowed(ren, 44, oy + 28, 3, "RG DS Plus Guide", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        BitmapText::drawShadowed(ren, 44, oy + 62, 2, "Controls and 2nd screen features",
                                 kColMuted.r, kColMuted.g, kColMuted.b);
        drawButton(kPressIdOverlayBack, overlayBackRect(oy), "Back", {56, 36, 34, 255}, false, 2);

        SDL_Rect leftCard{24, oy + 104, 480, 640};
        drawBevelFrame(ren, leftCard, kColSurface, false, false, true);
        BitmapText::drawShadowed(ren, 44, oy + 124, 2, "Physical Controls", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        static constexpr const char* kCtrlKeys[10] = {
            "D-Pad / Stick", "A", "B", "L1", "R1",
            "L2", "R2", "SELECT", "SELECT + R1", "START / +SEL"
        };
        static constexpr const char* kCtrlDesc[10] = {
            "Move / Menu cursor", "Attack / Confirm", "Hold to run 1.5x / Back",
            "Prev tab / Quick slot", "Next tab / Page A/B",
            "Switch party / Pause char", "Swap Top and Bottom",
            "Toggle Auto-Battle", "Speed 1x / 2x / 3x", "Pause / Exit PortMaster"
        };
        for (int i = 0; i < 10; ++i) {
            int ry = oy + 162 + i * 56;
            SDL_Rect row{40, ry, 448, 48};
            drawBevelFrame(ren, row, (i & 1) ? kColElevated : kColSocket, false, false, false);
            SDL_Rect rowClip{row.x + 6, row.y + 4, row.w - 12, row.h - 8};
            SDL_RenderSetClipRect(ren, &rowClip);
            BitmapText::drawShadowed(ren, row.x + 12, row.y + 16, 2, kCtrlKeys[i],
                                     kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
            int dw = BitmapText::measureWidth(kCtrlDesc[i], 2);
            BitmapText::drawShadowed(ren, row.x + row.w - 12 - dw, row.y + 16, 2, kCtrlDesc[i],
                                     kColText.r, kColText.g, kColText.b);
            SDL_RenderSetClipRect(ren, nullptr);
        }

        SDL_Rect rightCard{520, oy + 104, 480, 640};
        drawBevelFrame(ren, rightCard, kColSurface, false, false, true);
        BitmapText::drawShadowed(ren, 540, oy + 124, 2, "2nd Screen & Tips", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        static constexpr const char* kTipTitles[4] = {
            "Command Deck", "Save States", "Skill Party Switcher", "Map, Quests & Language"
        };
        static constexpr const char* kTipBodies[4] = {
            "Tap party cards to change leader. Use Bind Keys for X, Y, and L1. Tap Display for screen scaling.",
            "Open Save State or use the Pause dock. Pick one of 4 slots, then Save, Load, or tap Del twice.",
            "In Pause Skill, tap 1, 2, or 3 at the top-left to edit skills without changing field leader.",
            "Tap Zoom on the minimap for exits and markers, or Quests for drops. Change Language in System."
        };
        for (int i = 0; i < 4; ++i) {
            SDL_Rect box{536, oy + 162 + i * 142, 448, 128};
            drawBevelFrame(ren, box, kColSocket, false, false, false);
            SDL_Rect boxClip{box.x + 8, box.y + 8, box.w - 16, box.h - 16};
            SDL_RenderSetClipRect(ren, &boxClip);
            BitmapText::drawShadowed(ren, box.x + 14, box.y + 14, 2, kTipTitles[i],
                                     kColGold.r, kColGold.g, kColGold.b);
            auto lines = wrapLinesPixel(kTipBodies[i], box.w - 28, 2, 4);
            int ly = box.y + 42;
            for (const auto& ln : lines) {
                BitmapText::drawShadowed(ren, box.x + 14, ly, 2, ln, kColText.r, kColText.g, kColText.b);
                ly += 20;
            }
            SDL_RenderSetClipRect(ren, nullptr);
        }
        drawSwappedPill();
        return;
    }

    if (overlayView_ == BottomOverlayView::MapPanel) {
        SDL_Rect hdr{24, oy + 16, 976, 76};
        drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
        std::string mName = party.mapName.empty() ? ("Map " + std::to_string(std::max(0, party.mapId))) : party.mapName;
        if (mName.size() > 30) mName = mName.substr(0, 28) + "..";
        BitmapText::drawShadowed(ren, 44, oy + 28, 3, mName, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        int exitCnt = 0, qCnt = 0;
        for (const auto& mk : party.mapMarkers) {
            if (mk.kind == MapMarkerKind::Portal) ++exitCnt;
            else ++qCnt;
        }
        char mSub[64];
        std::snprintf(mSub, sizeof(mSub), "%d exit%s, %d quest marker%s",
                      exitCnt, exitCnt == 1 ? "" : "s", qCnt, qCnt == 1 ? "" : "s");
        BitmapText::drawShadowed(ren, 44, oy + 62, 2, mSub, kColMuted.r, kColMuted.g, kColMuted.b);
        drawButton(kPressIdWorldMap, mapWorldBtnRect(oy), "World Map", kColElevated, false, 2);
        drawButton(kPressIdOverlayBack, overlayBackRect(oy), "Back", {56, 36, 34, 255}, false, 2);

        SDL_Rect canvas{24, oy + 104, 620, 560};
        drawBevelFrame(ren, canvas, kColSocket, false, false, true);
        if (map.width > 0 && map.height > 0) {
            int mx = 0, my = 0, mScale = 1;
            computeMapPanelOrigin(map, oy, mx, my, mScale);
            SDL_Rect clip{canvas.x + 2, canvas.y + 2, canvas.w - 4, canvas.h - 4};
            SDL_RenderSetClipRect(ren, &clip);
            const auto& leader = party.members[static_cast<size_t>(party.activeIndex)];
            tileRenderer.renderMinimapBottom(ren, map, mx, my, mScale,
                                             party.camX, party.camY, 480, 320,
                                             leader.worldX / 16, leader.worldY / 16, false);
            drawMapMarkers(ren, party, mx, my, mScale, selectedMapMarker_, true);
            drawHeroAndAllies(ren, party, mx, my, mScale, true);
            SDL_RenderSetClipRect(ren, nullptr);
        } else {
            BitmapText::drawCenteredShadowed(ren, canvas.x + canvas.w / 2, canvas.y + canvas.h / 2 - 8, 2,
                                             "Map data unavailable", kColMuted.r, kColMuted.g, kColMuted.b);
        }

        SDL_Rect listBox{660, oy + 104, 340, 560};
        drawBevelFrame(ren, listBox, kColSurface, false, false, true);
        BitmapText::drawShadowed(ren, 676, oy + 120, 2, "Map Markers", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        const int total = static_cast<int>(party.mapMarkers.size());
        if (total == 0) {
            BitmapText::drawCenteredShadowed(ren, listBox.x + listBox.w / 2, oy + 360, 2,
                                             "No exits or quest", kColMuted.r, kColMuted.g, kColMuted.b);
            BitmapText::drawCenteredShadowed(ren, listBox.x + listBox.w / 2, oy + 388, 2,
                                             "markers on this map.", kColMuted.r, kColMuted.g, kColMuted.b);
        } else {
            const int visible = 7;
            const int maxScroll = std::max(0, total - visible);
            const int curScroll = std::clamp(mapListScroll_, 0, maxScroll);
            for (int row = 0; row < visible; ++row) {
                int idx = curScroll + row;
                if (idx >= total) break;
                const auto& mk = party.mapMarkers[static_cast<size_t>(idx)];
                bool sel = (idx == selectedMapMarker_);
                bool pressed = (pressedId_ == kPressIdMapRowBase + row);
                SDL_Rect rr{672, oy + 152 + row * 62, 316, 56};
                drawBevelFrame(ren, rr, pressed ? kColPressed : (sel ? kColHover : kColElevated), sel, pressed, false);

                RgbaColor mc = markerColor(mk);
                SDL_Rect dot{rr.x + 10, rr.y + 18, 20, 20};
                SDL_SetRenderDrawColor(ren, mc.r, mc.g, mc.b, 255);
                SDL_RenderFillRect(ren, &dot);
                SDL_SetRenderDrawColor(ren, (mk.kind == MapMarkerKind::Portal && mk.questLinked) ? kColGoldHi.r : 18,
                                       (mk.kind == MapMarkerKind::Portal && mk.questLinked) ? kColGoldHi.g : 14,
                                       (mk.kind == MapMarkerKind::Portal && mk.questLinked) ? kColGoldHi.b : 10, 255);
                SDL_RenderDrawRect(ren, &dot);

                std::string mLbl = mk.title.size() > 19 ? (mk.title.substr(0, 17) + "..") : mk.title;
                BitmapText::drawShadowed(ren, rr.x + 38, rr.y + 10, 2, mLbl,
                                         sel ? kColGoldHi.r : kColText.r,
                                         sel ? kColGoldHi.g : kColText.g,
                                         sel ? kColGoldHi.b : kColText.b);
                std::string dLbl = mk.detail.size() > 28 ? (mk.detail.substr(0, 26) + "..") : mk.detail;
                BitmapText::drawShadowed(ren, rr.x + 38, rr.y + 34, 1, dLbl,
                                         kColMuted.r, kColMuted.g, kColMuted.b);
            }
            if (maxScroll > 0) {
                SDL_Rect upR{672, oy + 600, 150, 48};
                SDL_Rect dnR{838, oy + 600, 150, 48};
                drawBevelFrame(ren, upR, curScroll > 0 ? kColElevated : kColSocket, false, pressedId_ == kPressIdMapListUp, false);
                drawBevelFrame(ren, dnR, curScroll < maxScroll ? kColElevated : kColSocket, false, pressedId_ == kPressIdMapListDown, false);
                BitmapText::drawCenteredShadowed(ren, upR.x + upR.w / 2, upR.y + 16, 2, "Up",
                                                 curScroll > 0 ? kColText.r : kColDimText.r,
                                                 curScroll > 0 ? kColText.g : kColDimText.g,
                                                 curScroll > 0 ? kColText.b : kColDimText.b);
                BitmapText::drawCenteredShadowed(ren, dnR.x + dnR.w / 2, dnR.y + 16, 2, "Down",
                                                 curScroll < maxScroll ? kColText.r : kColDimText.r,
                                                 curScroll < maxScroll ? kColText.g : kColDimText.g,
                                                 curScroll < maxScroll ? kColText.b : kColDimText.b);
            }
        }

        SDL_Rect infoBar{24, oy + 674, 976, 78};
        drawBevelFrame(ren, infoBar, kColSurface, false, false, false);
        SDL_Rect lHero{44, oy + 704, 16, 16};
        SDL_SetRenderDrawColor(ren, 236, 58, 58, 255); SDL_RenderFillRect(ren, &lHero);
        SDL_SetRenderDrawColor(ren, 255, 248, 226, 255); SDL_RenderDrawRect(ren, &lHero);
        BitmapText::drawShadowed(ren, 66, oy + 704, 2, "Hero", kColText.r, kColText.g, kColText.b);
        SDL_Rect lExit{142, oy + 704, 16, 16};
        SDL_SetRenderDrawColor(ren, 92, 225, 255, 255); SDL_RenderFillRect(ren, &lExit);
        BitmapText::drawShadowed(ren, 164, oy + 704, 2, "Exit", kColText.r, kColText.g, kColText.b);
        SDL_Rect lGoal{240, oy + 704, 16, 16};
        SDL_SetRenderDrawColor(ren, 255, 210, 74, 255); SDL_RenderFillRect(ren, &lGoal);
        BitmapText::drawShadowed(ren, 262, oy + 704, 2, "Quest", kColText.r, kColText.g, kColText.b);
        SDL_Rect lTurn{352, oy + 704, 16, 16};
        SDL_SetRenderDrawColor(ren, 92, 230, 138, 255); SDL_RenderFillRect(ren, &lTurn);
        BitmapText::drawShadowed(ren, 374, oy + 704, 2, "Turn-in", kColText.r, kColText.g, kColText.b);

        if (selectedMapMarker_ >= 0 && selectedMapMarker_ < total) {
            const auto& sm = party.mapMarkers[static_cast<size_t>(selectedMapMarker_)];
            char selTxt[96];
            std::snprintf(selTxt, sizeof(selTxt), "%s: %s",
                          markerBadgeText(sm), sm.title.c_str());
            std::string sStr = selTxt;
            if (sStr.size() > 38) sStr = sStr.substr(0, 36) + "..";
            BitmapText::drawShadowed(ren, 980 - BitmapText::measureWidth(sStr, 2), oy + 704, 2,
                                     sStr, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        } else if (!party.offMapQuestHint.empty()) {
            std::string hStr = party.offMapQuestHint;
            if (hStr.size() > 34) hStr = hStr.substr(0, 32) + "..";
            BitmapText::drawShadowed(ren, 980 - BitmapText::measureWidth(hStr, 2), oy + 704, 2,
                                     hStr, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        } else {
            const char* hint = "Tap a marker to inspect";
            BitmapText::drawShadowed(ren, 980 - BitmapText::measureWidth(hint, 2), oy + 704, 2,
                                     hint, kColMuted.r, kColMuted.g, kColMuted.b);
        }
        drawSwappedPill();
        return;
    }

    if (mode == BottomScreenMode::TitleDeck) {
        renderTitleDeck(ren, oy, party, slotExists, graphicsScaleMode, languageId, scaleFilter, uiSnap.titleFocus, uiAssets);
        drawSwappedPill();
        return;
    }
    if (mode == BottomScreenMode::ClassSelectDeck) {
        renderClassSelectDeck(ren, oy, party, uiAssets);
        drawSwappedPill();
        return;
    }
    if (mode == BottomScreenMode::ShopDeck) {
        renderShopDeck(ren, oy, party, uiAssets);
        drawSwappedPill();
        return;
    }
    if (mode == BottomScreenMode::MixtureDeck) {
        renderMixtureDeck(ren, oy, party, uiAssets);
        drawSwappedPill();
        return;
    }
    if (mode == BottomScreenMode::WorldMapDeck) {
        renderWorldMapDeck(ren, oy, party);
        drawSwappedPill();
        return;
    }
    if (mode == BottomScreenMode::GameOverDeck) {
        renderGameOverDeck(ren, oy, party);
        drawSwappedPill();
        return;
    }

    if (mode == BottomScreenMode::MenuDeck) {
        if (inPauseMenu) {
            static constexpr const char* kTabNames[6] = {"Status", "Equip", "Skill", "Party", "Quest", "System"};
            const int activeTabIdx = resolvePauseTabIdx(uiSnap, isSkillEquip, 0);
            for (int t = 0; t < 6; ++t) {
                bool activeTab = (t == activeTabIdx);
                drawButton(kPressIdMenuTabBase + t, menuTabRect(t, oy), kTabNames[t],
                           activeTab ? kMenuFocus : kColElevated, activeTab, 2);
            }
            drawButton(kPressIdMenuResume, {848, oy + 16, 152, 58}, "Resume", {40, 56, 40, 255}, false, 2);

            if (activeTabIdx == 0) {
                renderPauseStatusTab(ren, party, oy);
            } else if (activeTabIdx == 1) {
                renderPauseEquipTab(ren, party, oy, uiAssets);
            } else if (activeTabIdx == 3) {
                renderPausePartyTab(ren, party, oy, uiAssets);
            } else if (activeTabIdx == 4) {
                renderJournal(ren,party,oy,uiAssets);
                drawSwappedPill();
                return;
            } else if (activeTabIdx == 5) {
                renderPauseSystemTab(ren, oy, ffSpeed, safeSlot, slotExists, graphicsScaleMode, languageId, &party,
                                     screensSwapped, scaleFilter, showFps, uiAssets);
            } else {
                // Party switcher bar on Skill page (does not change field leader)
                for (int i = 0; i < 3; ++i) {
                    const LivePartyMember& m = party.members[static_cast<size_t>(i)];
                    SDL_Rect sr = menuPartySwitchRect(i, oy);
                    if (!m.present) {
                        drawBevelFrame(ren, sr, kColSocket, false, false, false);
                        BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2,
                                                         "Empty", kColDimText.r, kColDimText.g, kColDimText.b);
                        continue;
                    }
                    bool isCur = (i == party.menuCharIndex);
                    bool pressed = (pressedId_ == kPressIdMenuCharBase + i);
                    drawBevelFrame(ren, sr, pressed ? kColPressed : (isCur ? kMenuFocus : kColElevated),
                                   isCur, pressed, false);
                    std::string nm = m.name.size() > 10 ? m.name.substr(0, 10) : m.name;
                    char pLbl[24];
                    std::snprintf(pLbl, sizeof(pLbl), "%d.%s", i + 1, nm.c_str());
                    BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2, pLbl,
                                                     isCur ? kColGoldHi.r : kColText.r,
                                                     isCur ? kColGoldHi.g : kColText.g,
                                                     isCur ? kColGoldHi.b : kColText.b);
                }

                const auto& skillArr = (skillPane_ == 0) ? party.learnedSkills : party.passiveSkills;
                const deck::Paint p{ren,uiAssets,deckText_};
                for(int pane=0;pane<2;++pane)
                    drawButton(550+pane,skillGroupRect(pane,oy),pane?"Passive":"Active",kColElevated,pane==skillPane_,2);
                drawButton(kPressIdMenuPage,skillPageRect(oy),party.shortcutPage>=6?"Page B":"Page A",kColElevated,false,2);
                auto socket=[&](const LearnedSkillInfo& skill,SDL_Rect b) {
                    p.sprite(skill.learned?Ornament::Light:Ornament::Dark,b);
                    if(uiAssets && skill.iconAtlasIdx>=0)
                        uiAssets->drawSkillIconByIndex(ren,skill.iconAtlasIdx,deck::inner(b,b.w/6),!skill.learned);
                };
                const auto& focus=skillArr[std::clamp(focusedSkillIdx_,0,7)];
                p.folio({28,oy+146,968,96},18);
                socket(focus,{54,oy+158,72,72});
                p.label({142,oy+154,534,28},focus.name,3,deck::gold);
                char info[64];
                std::snprintf(info,sizeof(info),"MP %d  Lv.%d/%d",focus.mp,focus.level,focus.maxLevel);
                p.seal({718,oy+154,246,26},info);
                p.paragraph({142,oy+182,820,52},focus.description,2,kColText,false);
                for(int i=0;i<8;++i) {
                    auto b=learnedSkillRect(i,oy);
                    const auto& skill=skillArr[i];
                    p.iron(b,i==focusedSkillIdx_);
                    if(!skill.actId) continue;
                    socket(skill,{b.x+8,b.y+7,54,54});
                    p.label({b.x+70,b.y+9,260,22},skill.name,2,kColText);
                    std::snprintf(info,sizeof(info),"Lv.%d/%d  Need Lv.%d",skill.level,skill.maxLevel,skill.need);
                    p.label({b.x+70,b.y+36,260,22},info,2,deck::gold);
                    auto upgrade=skillUpgradeRect(i,oy);
                    if(skill.level>=skill.maxLevel) p.label(upgrade,"Max",2,deck::muted,true);
                    else if(skill.upgradeBlock.empty()) p.cta(upgrade,skill.learned?"Upgrade":"Learn",false,2);
                    else p.label(upgrade,skill.upgradeBlock,2,deck::muted,true);
                }
                p.label({36,oy+534,946,20},party.menuCharIndex!=party.activeIndex?"Leader slots only":
                    selectedSkillIdx_>=0?"Shortcut Bar   Tap a socket to bind":"Shortcut Bar",2,deck::gold);
                for(int i=0;i<6;++i) {
                    auto b=menuSkillSlotRect(i,oy);
                    const auto& sl=party.slots[i];
                    p.sprite(pressedId_==kPressIdMenuSlotBase+i?Ornament::BarFocus:Ornament::Bar,b);
                    char key[]={'S',char('1'+i),0};
                    p.key({b.x+57,b.y+5,40,24},bindings.slotForX==i?"X":bindings.slotForY==i?"Y":bindings.slotForR2==i?"L1":key);
                    SDL_Rect icon{b.x+51,b.y+31,52,52};
                    if(sl.occupied && uiAssets && sl.iconAtlasIdx>=0) {
                        if(sl.kind==1) uiAssets->drawSkillIconByIndex(ren,sl.iconAtlasIdx,icon,false);
                        else uiAssets->drawItemIcon(ren,sl.iconAtlasIdx,icon,sl.itemCount==0);
                        if(sl.kind==2) drawItemCountBadge(ren,icon,sl.itemCount);
                    }
                    p.label({b.x+6,b.y+86,b.w-12,20},sl.occupied?std::string_view(sl.label):"Empty",2,kColText,true);
                }
            }

            SDL_Rect sep{0, oy + 682, 1024, 2};
            SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
            SDL_RenderFillRect(ren, &sep);

            SDL_Rect dock{0, oy + 684, 1024, 84};
            SDL_SetRenderDrawColor(ren, kColHudHdr.r, kColHudHdr.g, kColHudHdr.b, 255);
            SDL_RenderFillRect(ren, &dock);

            if (activeTabIdx==2) {
                const deck::Paint p{ren,uiAssets,deckText_};
                const auto& skillArr = (skillPane_ == 0) ? party.learnedSkills : party.passiveSkills;
                const auto& focus = skillArr[std::clamp(focusedSkillIdx_, 0, 7)];
                const bool canBind = (skillPane_ == 0 && focus.learned && party.menuCharIndex == party.activeIndex);
                const bool canLearn = (focus.actId != 0 && focus.level < focus.maxLevel && focus.upgradeBlock.empty());
                p.iron(gearAction(0,oy));
                p.label(gearAction(0,oy),"Back (B)",2,kColText,true);
                if (canBind) p.cta(gearAction(1,oy),"Bind to Slot (X)",false,2);
                else {
                    p.iron(gearAction(1,oy));
                    p.label(gearAction(1,oy),"Bind to Slot (X)",2,kColDimText,true);
                }
                if (canLearn) p.cta(gearAction(2,oy),focus.learned?"Upgrade (A)":"Learn (A)",false,2);
                else {
                    p.iron(gearAction(2,oy));
                    p.label(gearAction(2,oy),focus.level>=focus.maxLevel?"MAX":"Learn / Upgrade (A)",2,kColDimText,true);
                }
                drawSwappedPill();
                return;
            }
            if (activeTabIdx==1 && !party.menuEquip.confirming) {
                const deck::Paint p{ren,uiAssets,deckText_};
                const auto& eq=party.menuEquip;
                p.iron(gearAction(0,oy));
                p.label(gearAction(0,oy),"Back (B)",2,kColText,true);
                p.iron(gearAction(1,oy));
                p.label(gearAction(1,oy),"Unequip (X)",2,!eq.selectedFromInventory && eq.equipped[std::clamp(eq.cursor,0,7)].present ? deck::gold : kColDimText,true);
                if(eq.selectedFromInventory) p.cta(gearAction(2,oy),"Equip / Use (A)",false,2);
                else {
                    p.iron(gearAction(2,oy));
                    p.label(gearAction(2,oy),"Equip / Use (A)",2,kColDimText,true);
                }
                drawSwappedPill();
                return;
            }
            drawButton(kPressIdMenuOk, {16, oy + 689, 118, 70}, "OK (A)", kMenuFocus, true);
            drawButton(kPressIdMenuBack, {142, oy + 689, 118, 70}, "Back", {56, 36, 34, 255});
            for (int s = 0; s < 4; ++s) {
                drawSlotPill(ren, pauseDockSlotRect(s, oy), s, s == safeSlot,
                             slotExists[static_cast<size_t>(s)], pressedId_ == kPressIdSaveSlotBase + s);
            }
            if (safeSlot == 3) {
                const deck::Paint disabled{ren, uiAssets, deckText_};
                SDL_Rect saveBox{532, oy + 689, 154, 70};
                disabled.iron(saveBox);
                disabled.label(saveBox, "Save", 2, kColDimText, true);
            } else {
                drawButton(kPressIdMenuSave, {532, oy + 689, 154, 70}, "Save", {38, 60, 44, 255});
            }
            if (slotExists[safeSlot]) {
                drawButton(kPressIdMenuLoad, {694, oy + 689, 154, 70}, "Load", {62, 48, 30, 255});
                drawButton(kPressIdMenuDel, {856, oy + 689, 152, 70}, delLabel, delFill, delArmed);
            } else {
                const deck::Paint disabled{ren,uiAssets,deckText_};
                for(int i=0;i<2;++i) {
                    SDL_Rect box{694+162*i,oy+689,i?152:154,70};
                    disabled.iron(box);
                    disabled.label(box,i?"Del":"Load",2,kColDimText,true);
                }
            }
        } else {
            SDL_Rect hdr{48, oy + 44, 928, 96};
            drawBevelFrame(ren, hdr, kColSurface, false, false, true);
            BitmapText::drawCenteredShadowed(ren, 512, oy + 62, 3, "Menu Controls",
                                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
            BitmapText::drawCenteredShadowed(ren, 512, oy + 106, 2,
                                             uiSnap.popupActive
                                                 ? "Choose an option on the top screen (A / B)."
                                                 : "Move with the D-Pad or stick, then press A.",
                                             kColMuted.r, kColMuted.g, kColMuted.b);

            {
                SDL_Rect r{48, oy + 188, 444, 156};
                bool pressed = (pressedId_ == kPressIdCutNext);
                drawBevelFrame(ren, r, pressed ? kColPressed : kColHover, true, pressed, true);
                BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 44, 3, "Confirm (A)",
                                                 kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
                BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 92, 2, "Confirm choice",
                                                 kColText.r, kColText.g, kColText.b);
            }
            {
                SDL_Rect r{532, oy + 188, 444, 156};
                bool pressed = (pressedId_ == kPressIdMenuBack);
                drawBevelFrame(ren, r, pressed ? kColPressed : kColElevated, false, pressed, true);
                BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 44, 3, "Back (B)",
                                                 kColText.r, kColText.g, kColText.b);
                BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 92, 2, "Go back or close",
                                                 kColMuted.r, kColMuted.g, kColMuted.b);
            }

            char spdLbl[24];
            std::snprintf(spdLbl, sizeof(spdLbl), "Speed: %dx", std::clamp(ffSpeed, 1, 3));
            drawButton(kPressIdCutSpeed, {48, oy + 392, 444, 108}, spdLbl,
                       ffSpeed > 1 ? kColHover : kColElevated, ffSpeed > 1, 3);
            for (int s = 0; s < 4; ++s) {
                drawSlotPill(ren, menuQuickSlotRect(s, oy), s, s == safeSlot,
                             slotExists[static_cast<size_t>(s)], pressedId_ == kPressIdSaveSlotBase + s);
            }
            drawButton(kPressIdQuickSave, {520, oy + 444, 146, 56}, "Save", {38, 60, 44, 255}, false, 2);
            drawButton(kPressIdQuickLoad, {674, oy + 444, 146, 56}, "Load", {62, 48, 30, 255}, false, 2);
            drawButton(kPressIdQuickDel, {828, oy + 444, 148, 56}, delLabel, delFill, delArmed, 2);

            SDL_Rect legend{48, oy + 548, 928, 70};
            drawBevelFrame(ren, legend, kColHudHdr, false, false, false);
            BitmapText::drawCenteredShadowed(ren, 512, legend.y + 26, 2,
                                             "D-Pad: Move   A: Confirm   B: Back",
                                             kColMuted.r, kColMuted.g, kColMuted.b);
        }

        if (!statusToast.empty()) {
            const SDL_Rect ribbon = inPauseMenu ? SDL_Rect{292, oy + 668, 440, 14}
                                                 : SDL_Rect{292, oy + 638, 440, 34};
            drawBevelFrame(ren, ribbon, kColHudHdr, true, false);
            BitmapText::drawCenteredShadowed(ren, 512, ribbon.y + (inPauseMenu ? 3 : 9), inPauseMenu ? 1 : 2, statusToast,
                                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        }
        drawSwappedPill();
        return;
    }

    // === COMMAND DECK ===
    SDL_Rect z1{24, oy + 16, 408, 312};
    drawBevelFrame(ren, z1, kColSurface, false, false, true);

    SDL_Rect hdrStrip{z1.x + 2, z1.y + 2, z1.w - 4, 34};
    SDL_SetRenderDrawColor(ren, kColHudHdr.r, kColHudHdr.g, kColHudHdr.b, 255);
    SDL_RenderFillRect(ren, &hdrStrip);
    SDL_SetRenderDrawColor(ren, 74, 62, 48, 255);
    SDL_RenderDrawLine(ren, hdrStrip.x, hdrStrip.y + hdrStrip.h, hdrStrip.x + hdrStrip.w, hdrStrip.y + hdrStrip.h);

    std::string shortMap = party.mapName.size() > 19 ? party.mapName.substr(0, 19) : party.mapName;
    if (shortMap.empty()) shortMap = "Carnia Frontier";
    BitmapText::drawShadowed(ren, 38, oy + 26, 2, shortMap, kColGold.r, kColGold.g, kColGold.b);
    drawButton(kPressIdMapZoom, cmdMapZoomRect(oy), "Zoom", kColElevated, false, 2);

    SDL_Rect mmWell{z1.x + 4, oy + 53, z1.w - 8, 232};
    SDL_SetRenderDrawColor(ren, kColSocket.r, kColSocket.g, kColSocket.b, 255);
    SDL_RenderFillRect(ren, &mmWell);

    if (map.width > 0 && map.height > 0) {
        int mmX = 0, mmY = 0, mmScale = 1;
        computeMinimapOrigin(map, oy, mmX, mmY, mmScale);
        SDL_Rect mmClip{mmWell.x + 1, mmWell.y + 1, mmWell.w - 2, mmWell.h - 2};
        SDL_RenderSetClipRect(ren, &mmClip);
        const auto& leader = party.members[static_cast<size_t>(party.activeIndex)];
        tileRenderer.renderMinimapBottom(ren, map, mmX, mmY, mmScale,
                                         party.camX, party.camY, 480, 320,
                                         leader.worldX / 16, leader.worldY / 16, false);
        drawMapMarkers(ren, party, mmX, mmY, mmScale, selectedMapMarker_, false);
        drawHeroAndAllies(ren, party, mmX, mmY, mmScale, false);
        SDL_RenderSetClipRect(ren, nullptr);
    } else {
        BitmapText::drawCenteredShadowed(ren, z1.x + z1.w / 2, oy + 165, 2,
                                         "No minimap", kColMuted.r, kColMuted.g, kColMuted.b);
    }

    SDL_Rect mmInfo{z1.x + 4, oy + 287, z1.w - 8, 37};
    SDL_SetRenderDrawColor(ren, kColHudHdr.r, kColHudHdr.g, kColHudHdr.b, 255);
    SDL_RenderFillRect(ren, &mmInfo);
    SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
    SDL_RenderDrawLine(ren, mmInfo.x, mmInfo.y, mmInfo.x + mmInfo.w - 1, mmInfo.y);
    if (selectedMapMarker_ >= 0 && selectedMapMarker_ < static_cast<int>(party.mapMarkers.size())) {
        const auto& sm = party.mapMarkers[static_cast<size_t>(selectedMapMarker_)];
        char smBuf[64];
        std::snprintf(smBuf, sizeof(smBuf), "%s: %s", markerBadgeText(sm), sm.title.c_str());
        std::string smStr = smBuf;
        if (smStr.size() > 30) smStr = smStr.substr(0, 28) + "..";
        BitmapText::drawShadowed(ren, mmInfo.x + 10, mmInfo.y + 11, 2, smStr,
                                 kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    } else {
        SDL_Rect lH{mmInfo.x + 14, mmInfo.y + 13, 12, 12};
        SDL_SetRenderDrawColor(ren, 236, 58, 58, 255); SDL_RenderFillRect(ren, &lH);
        SDL_SetRenderDrawColor(ren, 255, 248, 226, 255); SDL_RenderDrawRect(ren, &lH);
        BitmapText::drawShadowed(ren, lH.x + 18, mmInfo.y + 11, 2, "Hero", kColText.r, kColText.g, kColText.b);
        SDL_Rect lE{mmInfo.x + 144, mmInfo.y + 13, 12, 12};
        SDL_SetRenderDrawColor(ren, 92, 225, 255, 255); SDL_RenderFillRect(ren, &lE);
        BitmapText::drawShadowed(ren, lE.x + 18, mmInfo.y + 11, 2, "Exit", kColText.r, kColText.g, kColText.b);
        SDL_Rect lQ{mmInfo.x + 266, mmInfo.y + 13, 12, 12};
        SDL_SetRenderDrawColor(ren, 255, 210, 74, 255); SDL_RenderFillRect(ren, &lQ);
        BitmapText::drawShadowed(ren, lQ.x + 18, mmInfo.y + 11, 2, "Quest", kColText.r, kColText.g, kColText.b);
    }

    char ffBtn[16];
    std::snprintf(ffBtn, sizeof(ffBtn), "Speed %dx", std::clamp(ffSpeed, 1, 3));
    drawButton(kPressIdMap, cmdMapRect(oy), "Map", kColElevated);
    drawButton(kPressIdMenu, cmdMenuRect(oy), "Menu", kColElevated);
    drawButton(kPressIdSpeed, cmdSpeedRect(oy),
               ffBtn, ffSpeed > 1 ? kColHover : kColElevated, ffSpeed > 1);
    drawButton(kPressIdBind, cmdBindRect(oy),
               bindMode_ ? "Done" : "Bind Keys", bindMode_ ? kColHover : kColElevated, bindMode_);
    drawButton(kPressIdDisplay, cmdDisplayRect(oy), "Display", kColElevated);

    {
        SDL_Rect qr = cmdQuestModeRect(oy);
        bool qPressed = (pressedId_ == kPressIdQuestMode);
        drawBevelFrame(ren, qr, qPressed ? kColPressed : kColSurface, false, qPressed, true);
        BitmapText::drawCenteredShadowed(ren, qr.x + qr.w / 2, qr.y + 24, 3, "Quests",
                                         kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        char qSub[32];
        if (party.quests.empty()) std::snprintf(qSub, sizeof(qSub), "No Quests");
        else std::snprintf(qSub, sizeof(qSub), "%zu Active", party.quests.size());
        BitmapText::drawCenteredShadowed(ren, qr.x + qr.w / 2, qr.y + 70, 2, qSub,
                                         kColMuted.r, kColMuted.g, kColMuted.b);
    }
    {
        SDL_Rect sr = cmdSaveModeRect(oy);
        bool pressed = (pressedId_ == kPressIdSaveMode);
        drawBevelFrame(ren, sr, pressed ? kColPressed : kColSurface, false, pressed, true);
        BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 24, 3, "Save State",
                                         kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        char slotSub[40];
        std::snprintf(slotSub, sizeof(slotSub), "Slot %d: %s",
                      safeSlot + 1, slotExists[static_cast<size_t>(safeSlot)] ? "Saved" : "Empty");
        BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 70, 2, slotSub,
                                         kColMuted.r, kColMuted.g, kColMuted.b);
    }

    // Zone 2: Party Roster Cards (Top-Right)
    BitmapText::drawShadowed(ren, 452, oy + 16, 2, "Party", kColGold.r, kColGold.g, kColGold.b);
    if (!screensSwapped) {
        std::string hint = "Tap or L2";
        BitmapText::drawShadowed(ren, 998 - BitmapText::measureWidth(hint, 2), oy + 18, 2,
                                 hint, kColMuted.r, kColMuted.g, kColMuted.b);
    }

    for (int i = 0; i < 3; ++i) {
        const LivePartyMember& m = party.members[static_cast<size_t>(i)];
        bool active = (i == party.activeIndex) && m.present;
        bool pressed = (pressedId_ == kPressIdPartyBase + i);
        bool critical = m.present && m.maxHp > 0 && (m.hp * 4 < m.maxHp);
        SDL_Rect card = partyCardRect(i, oy);

        RgbaColor cardFill = pressed ? kColPressed : (active ? kColHover : kColSurface);
        drawBevelFrame(ren, card, cardFill, active, pressed, false);

        if (critical && critBlinkOn_) {
            SDL_SetRenderDrawColor(ren, kColDanger.r, kColDanger.g, kColDanger.b, 255);
            SDL_Rect critRim{card.x + 2, card.y + 2, card.w - 4, card.h - 4};
            SDL_RenderDrawRect(ren, &critRim);
        }

        if (!m.present) {
            BitmapText::drawCenteredShadowed(ren, card.x + card.w / 2, card.y + 44, 2,
                                             "Empty Slot", kColDimText.r, kColDimText.g, kColDimText.b);
            continue;
        }

        SDL_Rect pWell{card.x + 12, card.y + 12, 66, 78};
        drawBevelFrame(ren, pWell, kColSocket, active, false, false);
        SDL_Rect pDst{pWell.x + 3, pWell.y + 3, 60, 72};
        if (!(uiAssets && (uiAssets->drawBust(ren, m.portraitIdx, deck::inner(pDst, 2)) ||
                           uiAssets->drawMiniPortrait(ren, m.portraitIdx, active, pDst)))) {
            SDL_SetRenderDrawColor(ren, active ? 132 : 76, active ? 96 : 64, 48, 255);
            SDL_RenderFillRect(ren, &pDst);
            BitmapText::drawCenteredShadowed(ren, pDst.x + pDst.w / 2, pDst.y + 28, 3,
                                             m.name.substr(0, 1), kColText.r, kColText.g, kColText.b);
        }

        const int rx = card.x + 90;
        char lvTxt[16];
        std::snprintf(lvTxt, sizeof(lvTxt), "Lv.%d", std::max(1, m.level));
        const int lvW = BitmapText::measureWidth(lvTxt, 2) + 12;
        const int lvX = card.x + card.w - (active ? 104 : 12) - lvW;

        std::string dispName = m.name;
        const int maxNameW = std::max(48, lvX - rx - 8);
        while (!dispName.empty() && BitmapText::measureWidth(dispName, 2) > maxNameW) {
            dispName.pop_back();
        }
        BitmapText::drawShadowed(ren, rx, card.y + 11, 2, dispName,
                                 active ? kColGoldHi.r : kColText.r,
                                 active ? kColGoldHi.g : kColText.g,
                                 active ? kColGoldHi.b : kColText.b);

        SDL_Rect lvPill{lvX, card.y + 9, lvW, 20};
        SDL_SetRenderDrawColor(ren, 36, 26, 16, 255);
        SDL_RenderFillRect(ren, &lvPill);
        SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
        SDL_RenderDrawRect(ren, &lvPill);
        BitmapText::drawCenteredShadowed(ren, lvPill.x + lvPill.w / 2, lvPill.y + 3, 2,
                                         lvTxt, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        if (active) {
            SDL_Rect leadPill{card.x + card.w - 98, card.y + 9, 86, 20};
            SDL_SetRenderDrawColor(ren, 58, 44, 22, 255);
            SDL_RenderFillRect(ren, &leadPill);
            SDL_SetRenderDrawColor(ren, kColGold.r, kColGold.g, kColGold.b, 255);
            SDL_RenderDrawRect(ren, &leadPill);
            BitmapText::drawCenteredShadowed(ren, leadPill.x + leadPill.w / 2, leadPill.y + 3, 2,
                                             "Leader", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        }

        const int barW = 248;
        SDL_Rect hpBg{rx, card.y + 35, barW, 17};
        SDL_SetRenderDrawColor(ren, 40, 16, 16, 255);
        SDL_RenderFillRect(ren, &hpBg);
        int hpW = std::clamp((barW * m.hp) / std::max(1, m.maxHp), 0, barW);
        if (hpW > 0) {
            SDL_Rect hpFill{rx, card.y + 35, hpW, 17};
            SDL_SetRenderDrawColor(ren, critical ? 232 : 196, critical ? 54 : 52, critical ? 54 : 48, 255);
            SDL_RenderFillRect(ren, &hpFill);
            SDL_Rect hpHi{rx, card.y + 36, hpW, 2};
            SDL_SetRenderDrawColor(ren, 245, 118, 108, 255);
            SDL_RenderFillRect(ren, &hpHi);
        }
        SDL_SetRenderDrawColor(ren, 92, 72, 58, 255);
        SDL_RenderDrawRect(ren, &hpBg);
        char hpTxt[32];
        std::snprintf(hpTxt, sizeof(hpTxt), "HP %d/%d", m.hp, m.maxHp);
        if (std::strlen(hpTxt) > 14) {
            std::snprintf(hpTxt, sizeof(hpTxt), "%d/%d", m.hp, m.maxHp);
        }
        BitmapText::drawShadowed(ren, rx + barW + 10, card.y + 36, 2, hpTxt,
                                 critical ? kColDanger.r : kColText.r,
                                 critical ? kColDanger.g : kColText.g,
                                 critical ? kColDanger.b : kColText.b);

        SDL_Rect mpBg{rx, card.y + 56, barW, 15};
        SDL_SetRenderDrawColor(ren, 16, 24, 44, 255);
        SDL_RenderFillRect(ren, &mpBg);
        int mpW = std::clamp((barW * m.mp) / std::max(1, m.maxMp), 0, barW);
        if (mpW > 0) {
            SDL_Rect mpFill{rx, card.y + 56, mpW, 15};
            SDL_SetRenderDrawColor(ren, 58, 122, 212, 255);
            SDL_RenderFillRect(ren, &mpFill);
            SDL_Rect mpHi{rx, card.y + 57, mpW, 2};
            SDL_SetRenderDrawColor(ren, 120, 178, 248, 255);
            SDL_RenderFillRect(ren, &mpHi);
        }
        SDL_SetRenderDrawColor(ren, 74, 82, 102, 255);
        SDL_RenderDrawRect(ren, &mpBg);
        char mpTxt[32];
        std::snprintf(mpTxt, sizeof(mpTxt), "MP %d/%d", m.mp, m.maxMp);
        if (std::strlen(mpTxt) > 14) {
            std::snprintf(mpTxt, sizeof(mpTxt), "%d/%d", m.mp, m.maxMp);
        }
        BitmapText::drawShadowed(ren, rx + barW + 10, card.y + 56, 2, mpTxt, 188, 218, 250);

        SDL_Rect expBg{rx, card.y + 76, barW, 14};
        SDL_SetRenderDrawColor(ren, 34, 24, 12, 255);
        SDL_RenderFillRect(ren, &expBg);
        int expInnerW = barW - 2;
        int expW = 0;
        if (m.nextExp > 0u) {
            expW = static_cast<int>((static_cast<uint64_t>(m.exp) * static_cast<uint64_t>(expInnerW)) / m.nextExp);
        } else if (m.expPercent >= 100) {
            expW = expInnerW;
        }
        expW = std::clamp(expW, 0, expInnerW);
        if (expW > 0) {
            SDL_Rect expFill{rx + 1, card.y + 77, expW, 12};
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderFillRect(ren, &expFill);
            SDL_Rect expHi{rx + 1, card.y + 77, expW, 2};
            SDL_SetRenderDrawColor(ren, 248, 214, 108, 255);
            SDL_RenderFillRect(ren, &expHi);
            SDL_Rect expLo{rx + 1, card.y + 87, expW, 2};
            SDL_SetRenderDrawColor(ren, 142, 94, 18, 255);
            SDL_RenderFillRect(ren, &expLo);
        }
        SDL_SetRenderDrawColor(ren, 42, 32, 24, 255);
        for (int q = 1; q <= 3; ++q) {
            int qx = rx + (barW * q) / 4;
            SDL_RenderDrawLine(ren, qx, card.y + 77, qx, card.y + 88);
        }
        SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
        SDL_RenderDrawRect(ren, &expBg);
        char expTxt[24];
        if (m.nextExp == 0u && m.level > 0) {
            std::snprintf(expTxt, sizeof(expTxt), "EXP MAX");
        } else {
            std::snprintf(expTxt, sizeof(expTxt), "EXP %d%%", std::clamp(m.expPercent, 0, 100));
        }
        BitmapText::drawShadowed(ren, rx + barW + 10, card.y + 76, 2, expTxt, 242, 210, 139);
    }

    if (bindMode_) {
        SDL_Rect bindBox{24, oy + 600, 408, 142};
        drawBevelFrame(ren, bindBox, kColSurface, true, false, false);
        static const char* kBtnNames[3] = {"X", "Y", "L1"};
        for (int b = 0; b < 3; ++b) {
            bool sel = (bindTarget_ == b);
            drawButton(kPressIdBindBase + b, bindPillRect(b, oy), kBtnNames[b],
                       sel ? kColHover : kColElevated, sel);
        }
        BitmapText::drawCenteredShadowed(ren, 228, oy + 692, 2,
                                         "Tap a slot on the right to bind",
                                         kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    } else if (!statusToast.empty()) {
        SDL_Rect toastBox{24, oy + 600, 408, 142};
        drawBevelFrame(ren, toastBox, kColHudHdr, true, false, false);
        BitmapText::drawCenteredShadowed(ren, toastBox.x + toastBox.w / 2, toastBox.y + 58, 2,
                                         statusToast, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    } else {
        renderActiveEffectsBox(ren, party, oy);
    }

    // Zone 3: Right-Thumb 3x2 Skill & Item Grid + Page Toggle
    BitmapText::drawShadowed(ren, 452, oy + 375, 2, "Skills & Items", kColGold.r, kColGold.g, kColGold.b);
    {
        bool pageB = (party.shortcutPage >= 6);
        drawButton(kPressIdPage, cmdPageRect(oy), pageB ? "Page B" : "Page A",
                   pageB ? kColHover : kColElevated, pageB, 2);
    }
    for (int i = 0; i < 6; ++i) {
        const LiveShortcutSlot& slot = party.slots[static_cast<size_t>(i)];
        SDL_Rect r = skillBtnRect(i, oy);
        bool pressed = (pressedId_ == kPressIdSlotBase + i);

        RgbaColor cardFill = pressed ? kColPressed : kColSurface;
        drawBevelFrame(ren, r, cardFill, bindMode_, pressed, false);

        SDL_Rect socket{r.x + (r.w - 68) / 2, r.y + 18, 68, 68};
        drawBevelFrame(ren, socket, kColSocket, false, false, false);

        bool drewIcon = false;
        SDL_Rect iconDst{socket.x + 6, socket.y + 6, 56, 56};
        const bool iconDimmed = (slot.kind == 2 && slot.itemCount == 0);
        if (slot.occupied && uiAssets && slot.iconAtlasIdx >= 0) {
            if (slot.kind == 1) {
                drewIcon = uiAssets->drawSkillIconByIndex(ren, slot.iconAtlasIdx, iconDst, false);
            } else {
                drewIcon = uiAssets->drawItemIcon(ren, slot.iconAtlasIdx, iconDst, iconDimmed);
            }
        }
        if (!drewIcon) {
            SDL_Rect emb{socket.x + 12, socket.y + 12, 44, 44};
            SDL_SetRenderDrawColor(ren, slot.occupied ? slot.colorR : 48,
                                   slot.occupied ? slot.colorG : 40,
                                   slot.occupied ? slot.colorB : 34, slot.occupied ? 190 : 90);
            SDL_RenderFillRect(ren, &emb);
            BitmapText::drawCenteredShadowed(ren, socket.x + 34, socket.y + 24, 3,
                                             std::to_string(i + 1), kColText.r, kColText.g, kColText.b);
        }
        drawCooldownOverlay(ren, iconDst, slot, 2);
        if (slot.occupied && slot.kind == 2 && slot.itemCount >= 0) {
            drawItemCountBadge(ren, socket, slot.itemCount);
        }

        SDL_Rect numChip{r.x + 8, r.y + 8, 22, 22};
        SDL_SetRenderDrawColor(ren, kColHudHdr.r, kColHudHdr.g, kColHudHdr.b, 255);
        SDL_RenderFillRect(ren, &numChip);
        SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
        SDL_RenderDrawRect(ren, &numChip);
        BitmapText::drawCenteredShadowed(ren, numChip.x + 11, numChip.y + 4, 2,
                                         std::to_string(i + 1), kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

        int keyRight = r.x + r.w - 8;
        if (bindings.slotForR2 == i) {
            drawKeycapTag(ren, keyRight, r.y + 8, "L1");
            keyRight -= 38;
        }
        if (bindings.slotForY == i) {
            drawKeycapTag(ren, keyRight, r.y + 8, "Y");
            keyRight -= 26;
        }
        if (bindings.slotForX == i) {
            drawKeycapTag(ren, keyRight, r.y + 8, "X");
        }

        RgbaColor lblCol = slot.occupied ? kColText : kColDimText;
        drawWrappedLabelCentered(ren, r.x + r.w / 2, r.y + 96, 15, slot.label, lblCol.r, lblCol.g, lblCol.b);

        const char* catTxt = !slot.occupied ? "Empty"
                           : (slot.kind == 1 ? "Skill" : (slot.itemCount == 0 ? "Out" : "Item"));
        uint8_t cr = !slot.occupied ? kColDimText.r : (slot.kind == 1 ? kColGold.r : (slot.itemCount == 0 ? kColDanger.r : 138));
        uint8_t cg = !slot.occupied ? kColDimText.g : (slot.kind == 1 ? kColGold.g : (slot.itemCount == 0 ? kColDanger.g : 214));
        uint8_t cb = !slot.occupied ? kColDimText.b : (slot.kind == 1 ? kColGold.b : (slot.itemCount == 0 ? kColDanger.b : 122));
        BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 132, 2, catTxt, cr, cg, cb);
    }
    drawSwappedPill();
}

void HudBottom::renderActiveEffectsBox(SDL_Renderer* ren, const LivePartyState& party, int oy) const {
    if (party.activeEffects.empty()) {
        return;
    }

    const int count = std::min<int>(static_cast<int>(party.activeEffects.size()), 6);
    const int rows = (count > 3) ? 2 : 1;
    const int boxH = (rows == 1) ? 92 : 142;
    SDL_Rect box{24, oy + 600, 408, boxH};
    drawBevelFrame(ren, box, kColSurface, false, false, false);

    BitmapText::drawShadowed(ren, 36, oy + 609, 2, "Active Buffs", kColGold.r, kColGold.g, kColGold.b);
    char cntTxt[24];
    std::snprintf(cntTxt, sizeof(cntTxt), "%zu Active", party.activeEffects.size());
    int cw = BitmapText::measureWidth(cntTxt, 1);
    BitmapText::drawShadowed(ren, 420 - cw, oy + 613, 1, cntTxt, kColMuted.r, kColMuted.g, kColMuted.b);

    for (int idx = 0; idx < count; ++idx) {
        const auto& e = party.activeEffects[static_cast<size_t>(idx)];
        int col = idx % 3;
        int row = idx / 3;
        SDL_Rect chip{34 + col * 130, oy + 634 + row * 54, 124, 46};
        RgbaColor rim = e.isDebuff ? kColDanger : RgbaColor{92, 210, 138, 255};
        SDL_SetRenderDrawColor(ren, kColSocket.r, kColSocket.g, kColSocket.b, 255);
        SDL_RenderFillRect(ren, &chip);
        SDL_SetRenderDrawColor(ren, rim.r, rim.g, rim.b, 255);
        SDL_RenderDrawRect(ren, &chip);

        std::string nm = e.name.size() > 13 ? e.name.substr(0, 12) : e.name;
        BitmapText::drawShadowed(ren, chip.x + 6, chip.y + 6, 1, nm,
                                 e.isDebuff ? 255 : kColText.r,
                                 e.isDebuff ? 168 : kColText.g,
                                 e.isDebuff ? 156 : kColText.b);
        if (e.hasTimer) {
            char tm[16];
            if (e.remainingSec >= 60) {
                std::snprintf(tm, sizeof(tm), "%dm%02d", e.remainingSec / 60, e.remainingSec % 60);
            } else {
                std::snprintf(tm, sizeof(tm), "%ds", e.remainingSec);
            }
            BitmapText::drawShadowed(ren, chip.x + 6, chip.y + 22, 2, tm,
                                     e.isDebuff ? kColDanger.r : kColGoldHi.r,
                                     e.isDebuff ? kColDanger.g : kColGoldHi.g,
                                     e.isDebuff ? kColDanger.b : kColGoldHi.b);
            int barW = std::clamp(static_cast<int>(std::lround(static_cast<float>(chip.w - 4) * e.durationRatio)), 1, chip.w - 4);
            SDL_Rect bar{chip.x + 2, chip.y + chip.h - 5, barW, 3};
            SDL_SetRenderDrawColor(ren, rim.r, rim.g, rim.b, 255);
            SDL_RenderFillRect(ren, &bar);
        } else {
            BitmapText::drawShadowed(ren, chip.x + 6, chip.y + 22, 1, "ACTIVE", rim.r, rim.g, rim.b);
        }
    }
}

void HudBottom::renderPauseStatusTab(SDL_Renderer* ren, const LivePartyState& party, int oy) const {
    for (int i = 0; i < 3; ++i) {
        const LivePartyMember& m = party.members[static_cast<size_t>(i)];
        SDL_Rect sr = menuPartySwitchRect(i, oy);
        if (!m.present) {
            drawBevelFrame(ren, sr, kColSocket, false, false, false);
            BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2, "Empty",
                                             kColDimText.r, kColDimText.g, kColDimText.b);
            continue;
        }
        bool isCur = (i == party.menuCharIndex);
        bool pressed = (pressedId_ == kPressIdMenuCharBase + i);
        drawBevelFrame(ren, sr, pressed ? kColPressed : (isCur ? kMenuFocus : kColElevated), isCur, pressed, false);
        std::string nm = m.name.size() > 10 ? m.name.substr(0, 10) : m.name;
        char pLbl[24];
        std::snprintf(pLbl, sizeof(pLbl), "%d.%s", i + 1, nm.c_str());
        BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2, pLbl,
                                         isCur ? kColGoldHi.r : kColText.r,
                                         isCur ? kColGoldHi.g : kColText.g,
                                         isCur ? kColGoldHi.b : kColText.b);
    }

    const LiveMenuCharStats& st = party.menuStats;
    deck::Paint{ren,nullptr,deckText_}.seal({554,oy+88,106,24},"Leader");
    const auto& leader=party.members[std::clamp(party.activeIndex,0,2)];
    deck::Paint{ren,nullptr,deckText_}.label({670,oy+88,300,24},leader.name,2,kColText);
    const LivePartyMember& curM = party.members[static_cast<size_t>(std::clamp(party.menuCharIndex, 0, 2))];
    char hdrBadge[48];
    std::snprintf(hdrBadge, sizeof(hdrBadge), "Lv.%d %s  PTS:%d  SP:%d",
                  std::max(1, st.level > 0 ? st.level : curM.level),
                  st.className.empty() ? "Hero" : st.className.c_str(),
                  st.statPoints, st.skillPoints);
    const int badgeScale = BitmapText::measureWidth(hdrBadge, 2) <= 438 ? 2 : 1;
    BitmapText::drawShadowed(ren, 996 - BitmapText::measureWidth(hdrBadge, badgeScale), oy + 130 - 4 * badgeScale, badgeScale,
                             hdrBadge, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    SDL_Rect leftCard{24, oy + 150, 480, 518};
    drawBevelFrame(ren, leftCard, kColSurface, false, false, true);
    BitmapText::drawShadowed(ren, 44, oy + 164, 3, "Vitals & Attributes", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    const deck::Paint paint{ren,nullptr,deckText_};
    auto drawVitalBar = [&](int y, const char* lbl, int cur, int maxV, uint8_t r, uint8_t g, uint8_t b) {
        BitmapText::drawShadowed(ren, 44, y, 2, lbl, kColMuted.r, kColMuted.g, kColMuted.b);
        SDL_Rect bg{104, y + 1, 250, 18};
        SDL_SetRenderDrawColor(ren, kColSocket.r, kColSocket.g, kColSocket.b, 255);
        SDL_RenderFillRect(ren, &bg);
        int w = static_cast<int>(std::clamp<int64_t>((250LL * cur) / std::max(1, maxV), 0, 250));
        if (w > 0) {
            SDL_Rect f{104, y + 1, w, 18};
            const auto base=r==185 ? RgbaColor{127,29,29,255} : r==37 ? RgbaColor{30,58,138,255} : RgbaColor{122,76,11,255};
            paint.gradient(f,{r,g,b,255},base);
            paint.fill({f.x,f.y+1,w,1},deck::muted);
        }
        SDL_SetRenderDrawColor(ren, kColBrass.r, kColBrass.g, kColBrass.b, 255);
        SDL_RenderDrawRect(ren, &bg);
        char vt[32];
        std::snprintf(vt, sizeof(vt), "%d/%d", cur, maxV);
        BitmapText::drawShadowed(ren, 364, y, BitmapText::measureWidth(vt, 2) <= 130 ? 2 : 1, vt, kColText.r, kColText.g, kColText.b);
    };
    drawVitalBar(oy + 208, "HP", curM.hp, curM.maxHp, 185, 28, 28);
    drawVitalBar(oy + 240, "MP", curM.mp, curM.maxMp, 37, 99, 235);
    drawVitalBar(oy + 272, "EXP", curM.exp, curM.nextExp, 217, 155, 38);

    SDL_Rect statHdr{44, oy + 320, 440, 24};
    SDL_SetRenderDrawColor(ren, kColHudHdr.r, kColHudHdr.g, kColHudHdr.b, 255);
    SDL_RenderFillRect(ren, &statHdr);
    BitmapText::drawShadowed(ren, 54, oy + 324, 2, "STAT", kColGold.r, kColGold.g, kColGold.b);
    BitmapText::drawShadowed(ren, 170, oy + 324, 2, "TOTAL", kColGold.r, kColGold.g, kColGold.b);
    BitmapText::drawShadowed(ren, 276, oy + 324, 2, "BASE", kColGold.r, kColGold.g, kColGold.b);
    BitmapText::drawShadowed(ren, 358, oy + 324, 2, "BONUS", kColGold.r, kColGold.g, kColGold.b);

    static constexpr const char* kStatLabels[5] = {"STR", "DEX", "VIT", "INT", "MEN"};
    for (int i = 0; i < 5; ++i) {
        const auto row = statRowRect(i, oy);
        const int ry = row.y;
        const bool selected = i == st.selectedStat;
        drawBevelFrame(ren, row, selected ? kMenuFocus : ((i & 1) ? kColElevated : kColSocket),
                       selected, false, false);
        if (st.statPoints > 0) {
            const auto plus = statPlusRect(i, oy);
            paint.cta(plus,"+1",false,2);
        }
        BitmapText::drawShadowed(ren, 58, ry + 14, 2, kStatLabels[i], kColText.r, kColText.g, kColText.b);
        char totB[16], baseB[16], bonB[16];
        std::snprintf(totB, sizeof(totB), "%d", st.totalStat[static_cast<size_t>(i)]);
        std::snprintf(baseB, sizeof(baseB), "%d", st.baseStat[static_cast<size_t>(i)]);
        int bon = st.bonusStat[static_cast<size_t>(i)];
        std::snprintf(bonB, sizeof(bonB), "%s%d", bon >= 0 ? "+" : "", bon);
        BitmapText::drawShadowed(ren, 176, ry + 14, 2, totB, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        BitmapText::drawShadowed(ren, 282, ry + 14, 2, baseB, kColMuted.r, kColMuted.g, kColMuted.b);
        BitmapText::drawShadowed(ren, 360, ry + 14, BitmapText::measureWidth(bonB, 2) > 78 ? 1 : 2, bonB,
                                 bon > 0 ? 92 : (bon < 0 ? kColDanger.r : kColDimText.r),
                                 bon > 0 ? 230 : (bon < 0 ? kColDanger.g : kColDimText.g),
                                 bon > 0 ? 138 : (bon < 0 ? kColDanger.b : kColDimText.b));
    }

    SDL_Rect rightCard{520, oy + 150, 480, 518};
    drawBevelFrame(ren, rightCard, kColSurface, false, false, true);
    BitmapText::drawShadowed(ren, 540, oy + 164, 3, "Combat Stats", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    auto drawCombatBox = [&](int col, int row, const char* lbl, const std::string& val) {
        SDL_Rect cb{540 + col * 224, oy + 200 + row * 51, 212, 48};
        drawBevelFrame(ren, cb, kColSocket, false, false, false);
        BitmapText::drawShadowed(ren, cb.x + 12, cb.y + 18, 2, lbl, kColMuted.r, kColMuted.g, kColMuted.b);
        const int scale = BitmapText::measureWidth(val, 2) <= 118 ? 2 : 1;
        int vw = BitmapText::measureWidth(val, scale);
        BitmapText::drawShadowed(ren, cb.x + cb.w - 12 - vw, cb.y + 18, scale, val, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    };
    char b1[24], b2[24], b3[24], b4[24];
    drawCombatBox(0,4,"ATK",std::to_string(st.physDmg));
    drawCombatBox(1,4,"HIT",std::to_string(st.hitPercent)+"%");
    drawCombatBox(0, 0, "DMG", std::to_string(st.minPhysDmg) + "-" + std::to_string(st.physDmg));
    drawCombatBox(1, 0, "M.DMG", std::to_string(st.magDmg));
    drawCombatBox(0, 1, "DEF", std::to_string(st.physDef));
    drawCombatBox(1, 1, "M.DEF", std::to_string(st.magDef));
    std::snprintf(b1, sizeof(b1), "%d.%d%%", st.physCritTenths / 10, st.physCritTenths % 10);
    std::snprintf(b2, sizeof(b2), "%d.%d%%", st.magCritTenths / 10, st.magCritTenths % 10);
    std::snprintf(b3, sizeof(b3), "%d.%d%%", st.physEvdTenths / 10, st.physEvdTenths % 10);
    std::snprintf(b4, sizeof(b4), "%d.%d%%", st.magEvdTenths / 10, st.magEvdTenths % 10);
    drawCombatBox(0, 2, "CRT", b1);
    drawCombatBox(1, 2, "M.CRT", b2);
    drawCombatBox(0, 3, "EVD", b3);
    drawCombatBox(1, 3, "M.EVD", b4);

    BitmapText::drawShadowed(ren, 540, oy + 468, 2, "Active Buffs", kColGold.r, kColGold.g, kColGold.b);
    int exIdx = 0;
    for (const auto& ef : party.menuCharEffects) {
        if (exIdx >= 4) break;
        int col = exIdx % 2;
        int row = exIdx / 2;
        SDL_Rect er{540 + col * 224, oy + 500 + row * 72, 212, 62};
        drawBevelFrame(ren, er, kColSocket, false, false, false);
        BitmapText::drawShadowed(ren, er.x + 12, er.y + 12, 2, ef.name, kColText.r, kColText.g, kColText.b);
        char sub[24];
        if (ef.hasTimer) {
            if (ef.remainingSec >= 60) {
                std::snprintf(sub, sizeof(sub), "%dm%02d left", ef.remainingSec / 60, ef.remainingSec % 60);
            } else {
                std::snprintf(sub, sizeof(sub), "%ds left", ef.remainingSec);
            }
        } else {
            std::snprintf(sub, sizeof(sub), "Active");
        }
        BitmapText::drawShadowed(ren, er.x + 12, er.y + 36, 1, sub,
                                 ef.isDebuff ? kColDanger.r : kColGold.r,
                                 ef.isDebuff ? kColDanger.g : kColGold.g,
                                 ef.isDebuff ? kColDanger.b : kColGold.b);
        ++exIdx;
    }
    if (exIdx == 0) {
        BitmapText::drawCenteredShadowed(ren, 760, oy + 560, 2, "No active buffs",
                                         kColDimText.r, kColDimText.g, kColDimText.b);
    }
}

void HudBottom::renderPauseEquipTab(SDL_Renderer* ren, const LivePartyState& party,
                                    int oy, const UiAssets* uiAssets) const {
    for (int i = 0; i < 3; ++i) {
        const LivePartyMember& m = party.members[static_cast<size_t>(i)];
        SDL_Rect sr = menuPartySwitchRect(i, oy);
        if (!m.present) {
            drawBevelFrame(ren, sr, kColSocket, false, false, false);
            BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2, "Empty",
                                             kColDimText.r, kColDimText.g, kColDimText.b);
            continue;
        }
        bool isCur = (i == party.menuCharIndex);
        bool pressed = (pressedId_ == kPressIdMenuCharBase + i);
        drawBevelFrame(ren, sr, pressed ? kColPressed : (isCur ? kMenuFocus : kColElevated), isCur, pressed, false);
        std::string nm = m.name.size() > 10 ? m.name.substr(0, 10) : m.name;
        char pLbl[24];
        std::snprintf(pLbl, sizeof(pLbl), "%d.%s", i + 1, nm.c_str());
        BitmapText::drawCenteredShadowed(ren, sr.x + sr.w / 2, sr.y + 14, 2, pLbl,
                                         isCur ? kColGoldHi.r : kColText.r,
                                         isCur ? kColGoldHi.g : kColText.g,
                                         isCur ? kColGoldHi.b : kColText.b);
    }

    char goldTxt[32];
    std::snprintf(goldTxt, sizeof(goldTxt), "Gold: %d G", party.menuEquip.gold);
    BitmapText::drawShadowed(ren, 996 - BitmapText::measureWidth(goldTxt, 2), oy + 110, 2,
                             goldTxt, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    SDL_Rect leftCard{24, oy + 148, 480, 520};
    drawBevelFrame(ren, leftCard, kColSurface, false, false, true);
    const deck::Paint p{ren,uiAssets,deckText_};
    const int selSlot=std::clamp(party.menuEquip.cursor,0,7);
    for (int s = 0; s < 8; ++s) {
        const auto& it = party.menuEquip.equipped[static_cast<size_t>(s)];
        const auto r=gearRow(s,oy);
        bool sel=!party.menuEquip.selectedFromInventory && s==selSlot;
        bool pressed = (pressedId_ == kPressIdEquipSlotBase + s);
        drawBevelFrame(ren, r, pressed ? kColPressed : (sel ? kMenuFocus : kColElevated), sel, pressed, false);

        SDL_Rect well{r.x + 8, r.y + 8, 40, 40};
        SDL_SetRenderDrawColor(ren, kColSocket.r, kColSocket.g, kColSocket.b, 255);
        SDL_RenderFillRect(ren, &well);
        p.sprite(sel?Ornament::GearFocus:Ornament::GearSlot,well);
        if (!it.present) p.sprite(static_cast<Ornament>(int(Ornament::Empty0)+s),deck::inner(well,4));
        if (it.present && uiAssets && it.iconAtlasIdx >= 0) {
            uiAssets->drawItemIcon(ren, it.iconAtlasIdx, well, false);
        }
        BitmapText::drawShadowed(ren, r.x + 56, r.y + 7, 2, GameDatabase::equipSlotLabel(s),
                                 kColGold.r, kColGold.g, kColGold.b);
        std::string nm = it.present ? it.name : "Empty";
        if (nm.size() > 22) nm = nm.substr(0, 20) + "..";
        BitmapText::drawShadowed(ren, r.x + 56, r.y + 30, 2, nm,
                                 it.present ? kColText.r : kColDimText.r,
                                 it.present ? kColText.g : kColDimText.g,
                                 it.present ? kColText.b : kColDimText.b);
        if (it.present) {
            char stTxt[24];
            if (it.def > 0) std::snprintf(stTxt, sizeof(stTxt), "DEF %d", it.def);
            else stTxt[0] = '\0';
            if (stTxt[0] != '\0') {
                int sw = BitmapText::measureWidth(stTxt, 2);
                BitmapText::drawShadowed(ren, r.x + r.w - 12 - sw, r.y + 20, 2, stTxt,
                                         kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
            }
        }
    }

    SDL_Rect rightCard{520, oy + 148, 480, 520};
    drawBevelFrame(ren, rightCard, kColSurface, false, false, true);
    const bool showSelected = party.menuEquip.selectedFromInventory;
    const LiveItemSummary& item = showSelected
                                      ? party.menuEquip.selectedItem
                                      : party.menuEquip.equipped[static_cast<size_t>(selSlot)];

    p.folio({530,oy+156,460,130},20);
    if(!showSelected && item.present) p.seal({616,oy+246,116,26},"Equipped");
    for(int i=0;i<5;++i) {
        auto tab=bagTab(i,oy);
        bool active=i==party.menuEquip.page;
        p.iron(tab,active);
        p.sprite(i==4?Ornament::QuestBag:active?Ornament::BagActive:Ornament::Bag,{tab.x+6,tab.y+14,26,26});
        static const char* names[]={"Bag 1","Bag 2","Bag 3","Bag 4","Quest"};
        p.label({tab.x+34,tab.y,50,54},names[i],2,active?deck::gold:kColText,true);
    }
    if (!item.present) {
        BitmapText::drawCenteredShadowed(ren, 760, oy + 380, 2, "Select an item to inspect",
                                         kColMuted.r, kColMuted.g, kColMuted.b);
        return;
    }

    SDL_Rect iconWell{540, oy + 208, 64, 64};
    drawBevelFrame(ren, iconWell, kColSocket, true, false, false);
    if (uiAssets && item.iconAtlasIdx >= 0) {
        SDL_Rect idst{546, oy + 214, 52, 52};
        uiAssets->drawItemIcon(ren, item.iconAtlasIdx, idst, false);
    }
    p.paragraph({616,oy+174,354,64},item.name,2,kColText,false);
    char meta[64];
    std::snprintf(meta,sizeof(meta),"%s  Lv.%d",item.equipSlot>=0 ? GameDatabase::equipSlotLabel(item.equipSlot) : "Item",std::max(1,item.equipLevel));
    p.label({738,oy+245,234,28},meta,2,deck::gold);

    SDL_Rect statBox{540, oy + 294, 440, 128};
    drawBevelFrame(ren, statBox, kColSocket, false, false, false);
    char dfLine[48], mdLine[48];
    std::snprintf(dfLine, sizeof(dfLine), "DEF: %d", item.def);
    std::snprintf(mdLine, sizeof(mdLine), "M.DEF: %d", item.magDef);
    BitmapText::drawShadowed(ren, 558, oy + 312, 2, "Protection", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    BitmapText::drawShadowed(ren, 558, oy + 346, 2, dfLine, kColText.r, kColText.g, kColText.b);
    BitmapText::drawShadowed(ren, 558, oy + 380, 2, mdLine, kColText.r, kColText.g, kColText.b);

    if (party.menuEquip.selectedFromInventory && party.menuEquip.compareSlot >= 0 && party.menuEquip.compareSlot < 8) {
        const auto& eq = party.menuEquip.equipped[static_cast<size_t>(party.menuEquip.compareSlot)];
        SDL_Rect cmpBox{540, oy + 430, 440, 166};
        drawBevelFrame(ren, cmpBox, kColElevated, true, false, false);
        std::string eqNm = eq.present ? eq.name : "None";
        if (eqNm.size() > 24) eqNm = eqNm.substr(0, 22) + "..";
        BitmapText::drawShadowed(ren, 558, oy + 462, 2, "Compare vs Equipped:", kColGold.r, kColGold.g, kColGold.b);
        BitmapText::drawShadowed(ren, 558, oy + 492, 2, eqNm, kColMuted.r, kColMuted.g, kColMuted.b);

        auto drawDelta = [&](int y, const char* lbl, int diff) {
            char db[32];
            std::snprintf(db, sizeof(db), "%s: %s%d", lbl, diff >= 0 ? "+" : "", diff);
            RgbaColor c = (diff > 0) ? RgbaColor{92, 230, 138, 255} : ((diff < 0) ? kColDanger : kColMuted);
            BitmapText::drawShadowed(ren, 558, y, 2, db, c.r, c.g, c.b);
        };
        drawDelta(oy + 530, "DEF", item.def - (eq.present ? eq.def : 0));
        drawDelta(oy + 562, "M.DEF", item.magDef - (eq.present ? eq.magDef : 0));
    }
}

void HudBottom::renderPausePartyTab(SDL_Renderer* ren, const LivePartyState& party,
                                    int oy, const UiAssets* uiAssets) const {
    const deck::Paint p{ren,uiAssets,deckText_};
    for (int i = 0; i < 3; ++i) {
        const auto& m = party.members[static_cast<size_t>(i)];
        const auto r=partyCard(i,oy);
        bool active = m.present && (i == party.activeIndex);
        bool pressed = (pressedId_ == kPressIdPartyRowBase + i);
        p.iron(r,active || pressed,true);
        if (!m.present) {
            BitmapText::drawCenteredShadowed(ren, r.x + r.w / 2, r.y + 68, 2, "Empty Party Slot",
                                             kColDimText.r, kColDimText.g, kColDimText.b);
            continue;
        }
        SDL_Rect pWell{r.x + 14, r.y + 17, 74, 88};
        drawBevelFrame(ren, pWell, kColSocket, active, false, false);
        SDL_Rect pDst{pWell.x + 4, pWell.y + 4, 66, 80};
        p.fill(pDst,{239,225,196,255});
        if (!(uiAssets && (uiAssets->drawBust(ren, m.portraitIdx, deck::inner(pDst, 2)) ||
                           uiAssets->drawMiniPortrait(ren, m.portraitIdx, active, pDst)))) {
            SDL_SetRenderDrawColor(ren, 76, 64, 48, 255);
            SDL_RenderFillRect(ren, &pDst);
        }
        static constexpr const char* modes[]={"Attack","Assist","Heal","Hold"};
        p.iron(partyAiBox(i,oy));
        p.label(partyAiBox(i,oy),modes[party.partyAi[i]&3],2,deck::gold,true);
        p.label({r.x+100,r.y+10,active?120:206,30},m.name,2,kColText);
        char sub[72];
        std::snprintf(sub,sizeof(sub),"Lv.%d %s",std::max(1,m.level),m.className.c_str());
        p.label({r.x+100,r.y+42,204,24},sub,2,deck::muted);
        if(active) p.seal({r.x+222,r.y+12,84,26},"Leader");
        char hpT[32], mpT[32];
        std::snprintf(hpT, sizeof(hpT), "HP %d/%d", m.hp, m.maxHp);
        std::snprintf(mpT, sizeof(mpT), "MP %d/%d", m.mp, m.maxMp);
        auto vial=[&](int y,int current,int cap,const char* value,bool hp) {
            SDL_Rect bar{r.x+106,r.y+y,200,31};
            p.fill(bar,kColSocket);
            SDL_Rect fill{bar.x+2,bar.y+2,int(std::clamp(196LL*current/std::max(1,cap),0LL,196LL)),26};
            if(fill.w) {
                p.gradient(fill,hp?RgbaColor{185,28,28,255}:RgbaColor{37,99,235,255},
                    hp?RgbaColor{127,29,29,255}:RgbaColor{30,58,138,255});
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                p.fill({fill.x,fill.y,fill.w,2},{248,226,176,110});
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            }
            p.rim(bar,deck::brass);
            p.label(bar,value,2,kColText,true);
        };
        vial(69,m.hp,m.maxHp,hpT,true);
        vial(110,m.mp,m.maxMp,mpT,false);
    }

    p.iron({24,oy+265,976,400},false,true);
    const int page=party.reserveMercs.size()>8?reservePage_:0;
    char vault[64];
    std::snprintf(vault,sizeof(vault),"Mercenary Reserve Vault (%zu/15)",party.reserveMercs.size());
    p.label({46,oy+279,550,46},vault,3,deck::gold);
    if(party.reserveMercs.size()>8)
        drawGrimoireButton(ren,pressedId_,553,reservePageBox(oy),page?"< 2/2":"1/2 >",kMenuFocus,true,2);
    if(party.reserveMercs.empty()) {
        p.iron(reserveTargetBox(oy));
        p.label(reserveTargetBox(oy),"Swap",2,kColDimText,true);
        for(int i=0;i<15;++i) {
            SDL_Rect cell{46+i%5*188,oy+344+i/5*78,178,70};
            p.iron(cell);
            p.label(cell,std::to_string(i+1),2,kColDimText,true);
        }
        p.label({48,oy+593,928,46},"Use a seal or visit a guild to recruit mercenaries.",2,deck::muted,true);
        return;
    }
    char target[32];
    std::snprintf(target,sizeof(target),"Swap: Slot %d",mercSwapTargetSlot_+1);
    drawGrimoireButton(ren,pressedId_,552,reserveTargetBox(oy),target,kMenuFocus,true,2);
    int row = 0;
    for (size_t index = page * 8; index < party.reserveMercs.size(); ++index) {
        const auto& mc = party.reserveMercs[index];
        if (row >= 8) break;
        auto mr=reserveCard(row,oy);
        const bool focused=int(index)==reserveFocus_;
        p.iron(mr,focused);
        SDL_Rect bust{mr.x+10,mr.y+12,54,62};
        p.fill(bust,deck::paper);
        if (uiAssets && !uiAssets->drawBust(ren, mc.portraitIdx, deck::inner(bust, 2)))
            uiAssets->drawMiniPortrait(ren, mc.portraitIdx, true, bust);
        p.label({mr.x+71,mr.y+12,143,30},mc.name,2,kColText);
        char level[64];
        std::snprintf(level,sizeof(level),"Lv.%d %s",mc.level,mc.className.c_str());
        p.label({mr.x+71,mr.y+44,143,30},level,2,deck::muted);
        p.label({mr.x+8,mr.y+86,208,30},focused?"A: Swap":mc.inActiveParty?"In Party":"Reserve",2,deck::gold,true);
        ++row;
    }
}

void HudBottom::renderPauseSystemTab(SDL_Renderer* ren, int oy, int ffSpeed, int activeSaveSlot,
                                     const std::array<bool, 4>& slotExists, int graphicsScaleMode,
                                     int languageId, const LivePartyState* party,
                                     bool screensSwapped, int scaleFilter, bool showFps, const UiAssets* assets) const {
    const deck::Paint p{ren,assets,deckText_};
    SDL_Rect leftCard{24, oy + 88, 480, 580};
    p.iron(leftCard,false,true);
    BitmapText::drawShadowed(ren, 40, oy + 101, 3, "Display & System", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);

    static constexpr const char* kVpTitles[3] = {"Native 1x", "Close Zoom", "Classic 3:2"};
    static constexpr const char* kVpSub[3]    = {"512x384", "H:192", "480x320"};
    const int curVp = std::clamp(graphicsScaleMode, 0, 2);
    for (int i = 0; i < 3; ++i) {
        SDL_Rect gr{40 + i * 149, oy + 136, 142, 86};
        bool sel = (i == curVp);
        bool pressed = (pressedId_ == kPressIdSysGfxBase + i);
        drawBevelFrame(ren, gr, pressed ? kColPressed : (sel ? kMenuFocus : kColElevated), sel, pressed, false);
        BitmapText::drawCenteredShadowed(ren, gr.x + gr.w / 2, gr.y + 12, 2, kVpTitles[i],
                                         sel ? kColGoldHi.r : kColText.r,
                                         sel ? kColGoldHi.g : kColText.g,
                                         sel ? kColGoldHi.b : kColText.b);
        BitmapText::drawCenteredShadowed(ren, gr.x + gr.w / 2, gr.y + 35, 2, kVpSub[i],
                                         kColMuted.r, kColMuted.g, kColMuted.b);
        if (sel) {
            BitmapText::drawCenteredShadowed(ren, gr.x + gr.w / 2, gr.y + 58, 2, "ACTIVE",
                                             kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        }
    }

    const bool isSmooth = (scaleFilter != 0);
    SDL_Rect crispR{40, oy + 236, 142, 72};
    drawBevelFrame(ren, crispR, pressedId_ == kPressIdSysGfxBase + 10 ? kColPressed : (!isSmooth ? kMenuFocus : kColElevated),
                   !isSmooth, pressedId_ == kPressIdSysGfxBase + 10, false);
    BitmapText::drawCenteredShadowed(ren, crispR.x + crispR.w / 2, crispR.y + 28, 2, "Crisp",
                                     !isSmooth ? kColGoldHi.r : kColText.r,
                                     !isSmooth ? kColGoldHi.g : kColText.g,
                                     !isSmooth ? kColGoldHi.b : kColText.b);

    SDL_Rect smoothR{189, oy + 236, 142, 72};
    drawBevelFrame(ren, smoothR, pressedId_ == kPressIdSysGfxBase + 11 ? kColPressed : (isSmooth ? kMenuFocus : kColElevated),
                   isSmooth, pressedId_ == kPressIdSysGfxBase + 11, false);
    BitmapText::drawCenteredShadowed(ren, smoothR.x + smoothR.w / 2, smoothR.y + 28, 2, "Smooth",
                                     isSmooth ? kColGoldHi.r : kColText.r,
                                     isSmooth ? kColGoldHi.g : kColText.g,
                                     isSmooth ? kColGoldHi.b : kColText.b);

    SDL_Rect fpsR{338, oy + 236, 142, 72};
    drawBevelFrame(ren, fpsR, pressedId_ == kPressIdSysGfxBase + 12 ? kColPressed : (showFps ? kMenuFocus : kColElevated),
                   showFps, pressedId_ == kPressIdSysGfxBase + 12, false);
    BitmapText::drawCenteredShadowed(ren, fpsR.x + fpsR.w / 2, fpsR.y + 28, 2, showFps ? "FPS: ON" : "FPS: OFF",
                                     showFps ? kColGoldHi.r : kColText.r,
                                     showFps ? kColGoldHi.g : kColText.g,
                                     showFps ? kColGoldHi.b : kColText.b);

    char spdLbl[24];
    std::snprintf(spdLbl, sizeof(spdLbl), "Speed: %dx", std::clamp(ffSpeed, 1, 3));
    SDL_Rect spdR{40, oy + 348, 214, 72};
    drawBevelFrame(ren, spdR, pressedId_ == kPressIdSysSpeed ? kColPressed : (ffSpeed > 1 ? kMenuFocus : kColElevated),
                   ffSpeed > 1, pressedId_ == kPressIdSysSpeed, false);
    BitmapText::drawCenteredShadowed(ren, spdR.x + spdR.w / 2, spdR.y + 28, 2, spdLbl,
                                     ffSpeed > 1 ? kColGoldHi.r : kColText.r,
                                     ffSpeed > 1 ? kColGoldHi.g : kColText.g,
                                     ffSpeed > 1 ? kColGoldHi.b : kColText.b);

    SDL_Rect swpR{266, oy + 348, 214, 72};
    drawBevelFrame(ren, swpR, pressedId_ == kPressIdSysSwap ? kColPressed : (screensSwapped ? kMenuFocus : kColElevated),
                   screensSwapped, pressedId_ == kPressIdSysSwap, false);
    BitmapText::drawCenteredShadowed(ren, swpR.x + swpR.w / 2, swpR.y + 28, 2,
                                     screensSwapped ? "Swapped (R2)" : "Swap Screens (R2)",
                                     screensSwapped ? kColGoldHi.r : kColText.r,
                                     screensSwapped ? kColGoldHi.g : kColText.g,
                                     screensSwapped ? kColGoldHi.b : kColText.b);

    SDL_Rect langR{40, oy + 432, 440, 104};
    drawBevelFrame(ren, langR, pressedId_ == kPressIdSysLang ? kColPressed : kColElevated,
                   false, pressedId_ == kPressIdSysLang, false);
    const char* langLbl = (languageId == 1 || languageId == 3) ? "Language: French" : "Language: English";
    BitmapText::drawCenteredShadowed(ren, langR.x + langR.w / 2, langR.y + 18, 2, langLbl,
                                     kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    BitmapText::drawCenteredShadowed(ren, langR.x + langR.w / 2, langR.y + 46, 2,
                                     "Reopen menu to refresh all text",
                                     kColMuted.r, kColMuted.g, kColMuted.b);
    BitmapText::drawCenteredShadowed(ren, langR.x + langR.w / 2, langR.y + 72, 2,
                                     "Tap to switch language",
                                     kColDimText.r, kColDimText.g, kColDimText.b);

    SDL_Rect hlpR{40, oy + 548, 440, 104};
    drawBevelFrame(ren, hlpR, pressedId_ == kPressIdSysHelp ? kColPressed : kColElevated,
                   false, pressedId_ == kPressIdSysHelp, false);
    BitmapText::drawCenteredShadowed(ren, hlpR.x + hlpR.w / 2, hlpR.y + 26, 2, "RG DS Controls & Guide",
                                     kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    BitmapText::drawCenteredShadowed(ren, hlpR.x + hlpR.w / 2, hlpR.y + 60, 2,
                                     "Buttons, Saves, Map & Quests",
                                     kColMuted.r, kColMuted.g, kColMuted.b);

    SDL_Rect rightCard{520, oy + 88, 480, 580};
    p.iron(rightCard,false,true);
    BitmapText::drawShadowed(ren, 536, oy + 101, 3, "Save Tomes", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    for (int s = 0; s < 4; ++s) {
        SDL_Rect sr{536, oy + 140 + s * 116, 448, 104};
        bool sel = (s == activeSaveSlot);
        bool exists = slotExists[static_cast<size_t>(s)];
        bool pressed = (pressedId_ == kPressIdSysSaveSlotBase + s);
        drawBevelFrame(ren, sr, pressed ? kColPressed : (sel ? kMenuFocus : kColElevated), sel, pressed, false);
        p.fill({sr.x+6,sr.y+5,5,sr.h-10},deck::gold);
        const bool hasMeta = exists && party && party->saveSlots[static_cast<size_t>(s)].exists;
        if(exists && assets) {
            SDL_Rect bust{sr.x+17,sr.y+16,62,72};
            p.fill(bust,{239,225,196,255});
            const int bustIdx = (hasMeta && party->saveSlots[static_cast<size_t>(s)].heroName == "Lasiel") ? 6 : 0;
            if (!assets->drawBust(ren, bustIdx, deck::inner(bust, 2)))
                assets->drawMiniPortrait(ren, bustIdx, true, bust);
        }
        char lbl[24];
        if (s == 3) std::snprintf(lbl, sizeof(lbl), "AUTO");
        else std::snprintf(lbl, sizeof(lbl), "S%d", s + 1);
        const int labelY = sr.y + (hasMeta ? 22 : 42);
        BitmapText::drawShadowed(ren, sr.x + (exists?90:20), labelY, 2, lbl,
                                 sel ? kColGoldHi.r : kColText.r,
                                 sel ? kColGoldHi.g : kColText.g,
                                 sel ? kColGoldHi.b : kColText.b);
        const char* st = exists ? "Saved" : "Empty";
        BitmapText::drawShadowed(ren, sr.x + sr.w - 20 - BitmapText::measureWidth(st, 2), labelY, 2, st,
                                 exists ? 92 : kColDimText.r,
                                 exists ? 230 : kColDimText.g,
                                 exists ? 138 : kColDimText.b);
        if (hasMeta) {
            const auto& sm = party->saveSlots[static_cast<size_t>(s)];
            char meta[64];
            std::snprintf(meta, sizeof(meta), "Lv.%d %s  %dG", sm.level, sm.className.c_str(), sm.gold);
            const int scale = BitmapText::measureWidth(meta, 2) <= sr.w - 105 ? 2 : 1;
            BitmapText::drawShadowed(ren, sr.x + (exists?90:20), sr.y + 60, scale, meta, kColMuted.r, kColMuted.g, kColMuted.b);
        }
    }
    BitmapText::drawCenteredShadowed(ren, 760, oy + 618, 2, "Use Save / Load / Del below",
                                     kColMuted.r, kColMuted.g, kColMuted.b);
}

void HudBottom::renderTitleDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                                const std::array<bool,4>& slotExists, int graphicsScaleMode,
                                int languageId, int scaleFilter, int focus, const UiAssets* assets) const {
    const deck::Paint p{ren,assets,deckText_};
    p.iron({30,oy+26,964,104},false,true);
    p.label({58,oy+42,560,42},"INOTIA 3",4,deck::gold);
    p.label({58,oy+86,560,26},"Carnia Grimoire",2,deck::muted);
    p.key({700,oy+65,26,26},"A");
    p.label({736,oy+65,148,26},"Start / Load",2,kColText);
    p.key({894,oy+65,26,26},"B");
    p.label({930,oy+65,50,26},"Back",2,kColText);

    const SDL_Rect ng = newGameRect(oy);
    p.iron(ng,focus == 0 || pressedId_ == 400);
    p.label({60,ng.y+17,622,42},"NEW GAME",4,deck::gold);
    p.label({60,ng.y+60,622,28},"Forge a hero and begin your journey across Carnia.",2,deck::muted);
    p.cta({732,ng.y+24,232,56},"Select Class (A)",pressedId_ == 400,2);
    p.label({30,oy+264,310,32},"CONTINUE FROM SAVE TOME",2,focus == 1 ? deck::focus : deck::gold);
    p.divider(344,oy+280,650);
    for (int i = 0; i < 4; ++i) {
        const SDL_Rect b = tomeRect(i,oy);
        const auto& sm = party.saveSlots[i];
        const bool present = sm.exists || slotExists[i];
        const bool selected = focus == i+2 || pressedId_ == 410+i;
        if (present) {
            p.folio(b,18);
            if (selected) p.rim(deck::inner(b,-2),deck::focus,2);
        } else p.iron(b,selected);
        char buf[48];
        if (i == 3) std::snprintf(buf, sizeof(buf), "AUTO");
        else std::snprintf(buf, sizeof(buf), "Slot %d", i + 1);
        p.label({b.x+24,b.y+17,86,26},buf,2,present ? deck::gold : kColText);
        p.fill({b.x+18,b.y+51,b.w-36,1},deck::brass);
        if (!present) {
            p.label({b.x+138,b.y+17,70,26},"Empty",2,deck::muted);
            p.label({b.x,b.y+98,b.w,32},"Unwritten Tome",2,deck::muted,true);
            p.label({b.x,b.y+184,b.w,28},"No save data",2,deck::muted,true);
            continue;
        }
        p.seal({b.x+124,b.y+17,82,26},i == 3 ? "AUTO" : "Saved");
        if (!sm.exists) {
            p.label({b.x,b.y+98,b.w,32},"Load",2,kColText,true);
            continue;
        }
        // The summary has no portrait field. Use the prologue bust when explicitly named.
        p.bust({b.x+18,b.y+66,58,62},sm.heroName == "Lasiel" ? 6 : 0);
        p.label({b.x+86,b.y+65,132,26},sm.heroName.empty() ? sm.className : sm.heroName,2,kColText);
        std::snprintf(buf,sizeof(buf),"Lv.%d",sm.level);
        p.label({b.x+86,b.y+95,130,18},buf,2,deck::muted);
        p.label({b.x+86,b.y+116,130,18},sm.className,2,deck::muted);
        p.label({b.x+18,b.y+142,b.w-36,24},sm.mapName,2,kColText);
        p.fill({b.x+18,b.y+176,b.w-36,32},deck::rail);
        p.sprite(Ornament::Pile,{b.x+26,b.y+184,24,16});
        std::snprintf(buf,sizeof(buf),"%d G",sm.gold);
        p.label({b.x+56,b.y+176,b.w-76,32},buf,2,deck::gold);
    }

    static constexpr const char* modes[] = {"Native 1x","Close Zoom","Classic 3:2"};
    char mode[32];
    std::snprintf(mode,sizeof(mode),"%s (%s)",modes[std::clamp(graphicsScaleMode,0,2)],scaleFilter ? "Smooth" : "Crisp");
    const char* language = (languageId == 1 || languageId == 3) ? "French" : "English";
    for (int i = 0; i < 2; ++i) {
        const auto b = preferenceRect(i,oy);
        p.iron(b,pressedId_ == 420+i);
        p.sprite(Ornament::Gear,{b.x+21,b.y+18,28,28});
        p.label({b.x+61,b.y,150,b.h},i ? "Language" : "Display Mode",2,kColText);
        p.label({b.x+218,b.y,244,b.h},i ? language : mode,2,deck::gold,true);
    }
}

void HudBottom::renderClassSelectDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                                      const UiAssets* assets) const {
    const deck::Paint p{ren,assets,deckText_};
    p.iron({28,oy+24,968,66},false,true);
    p.label({52,oy+24,462,66},"Choose Your Class",3,deck::gold);
    p.label({536,oy+24,440,66},"Tap a crest or use D-Pad to preview",2,deck::muted);
    for (int i = 0; i < 6; ++i) {
        const auto b = classCardRect(i,oy);
        const auto& cp = party.classPreviews[i];
        const bool selected = i == party.selectedClassId;
        p.iron(b,selected || pressedId_ == 430+i);
        p.sprite(selected ? Ornament::Light : Ornament::Dark,{b.x+18,b.y+46,84,84});
        if (assets && cp.starterIconIdx >= 0)
            assets->drawSkillIconByIndex(ren,cp.starterIconIdx,{b.x+33,b.y+61,54,54});
        const int x = b.x+116;
        p.label({x,b.y+26,selected ? 220 : 342,34},cp.name,3,selected ? deck::gold : kColText);
        if (selected) p.seal({b.x+340,b.y+29,118,28},"Selected");
        const int values[] = {cp.str,cp.dex,cp.vit,cp.intel,cp.men};
        static constexpr const char* stats[] = {"STR","DEX","VIT","INT","MEN","LUK"};
        for (int j = 0; j < 6; ++j) {
            const int sx = x+114*(j%3), y = b.y+68+25*(j/3);
            p.label({sx,y,44,20},stats[j],2,deck::muted);
            char value[16] = "??";
            if (j < 5) std::snprintf(value,sizeof(value),"%d",values[j]);
            p.label({sx+48,y,50,20},value,2,kColText);
        }
        p.label({x,b.y+124,94,24},"Starter",2,deck::muted);
        p.label({x+98,b.y+124,244,24},cp.starterSkill,2,deck::gold);
    }
    const auto back = classBackRect(oy);
    p.iron(back,pressedId_ == 440);
    p.label(back,"Back (B)",3,kColText,true);
    char start[96];
    const auto& name = party.classPreviews[std::clamp(party.selectedClassId,0,5)].name;
    std::snprintf(start,sizeof(start),"Start Story as %s (A)",name.c_str());
    p.cta(classStartRect(oy),start,pressedId_ == 441);
}

void HudBottom::renderChronicle(SDL_Renderer* ren, int oy, const GameUiSnapshot& ui,
                                const UiAssets* assets, int speed, const std::string& toast) const {
    const deck::Paint p{ren,assets,deckText_};
    const bool choice = ui.awaitingChoice;
    const bool ready = !choice && ui.canAdvanceDialog;
    const bool canSkip = !choice && ui.cutsceneSkipAvailable;
    const bool narration = ready && ui.narration;
    const bool history = ready && !ui.previousPage.empty();
    p.iron({30,oy+24,964,72},false,true);
    p.sprite(Ornament::Speech,{54,oy+44,32,31});
    p.label({104,oy+24,536,72},narration && ui.eventId == 0 ? "Prologue Chronicle" : "Cutscene Chronicle",3,deck::gold);
    const std::string_view speaker = ui.speaker;
    std::string_view tag = choice ? "Choice" : !ready ? "Scene" : narration ? "Narration" : "Dialogue";
    if (ready && !narration && !speaker.empty()) tag = speaker;
    const int sealW = std::clamp(26+int(tag.size())*12,116,300);
    p.seal({964-sealW,oy+45,sealW,30},tag);

    const SDL_Rect card{30,oy+(narration && !history ? 178 : 116),964,history ? 242 : narration ? 300 : 448};
    p.folio(card);
    if (!ready) {
        p.label({card.x,card.y+162,card.w,48},choice ? "Choose a response" : "Scene in progress",3,deck::gold,true);
        p.divider(340,card.y+224,344);
        p.label({card.x,card.y+240,card.w,42},choice ? "Use D-Pad and A on the game screen" : "Watch the game screen",2,kColText,true);
    } else if (narration) {
        p.label({card.x,card.y+24,card.w,36},"NARRATION",2,deck::gold,true);
        p.divider(372,card.y+66,280);
        p.paragraph({78,card.y+80,868,card.h-108},ui.page,4,kColText,true,ui.shown);
    } else {
        const bool face = ui.portrait >= 0 && ui.portrait < 20 && assets;
        if (face) p.bust({72,card.y+card.h/2-72,144,144},ui.portrait);
        const int x = face ? 248 : 80;
        const int top = card.y+(history ? 26 : 120);
        p.label({x,top,942-x,40},speaker.empty() ? "Dialogue" : speaker,3,deck::gold);
        p.divider(x,top+50,340);
        p.paragraph({x,top+62,950-x,history ? 130 : 140},ui.page,3,kColText,false,ui.shown);
    }
    if (history) {
        p.iron({30,oy+374,964,190},false,true);
        p.label({58,oy+388,270,32},"DIALOGUE LOG",2,deck::gold);
        p.divider(256,oy+405,708);
        p.label({58,oy+432,880,24},ui.previousSpeaker.empty() ? "Narration" : std::string_view(ui.previousSpeaker),2,deck::gold);
        p.paragraph({58,oy+458,906,88},ui.previousPage,2,kColText,false);
    }

    const auto next = nextRect(oy), skip = skipRect(oy);
    if (ready) {
        p.cta(next,ui.revealingDialog ? "Show Full Text (A)" : "Next Dialog (A)",pressedId_ == kPressIdCutNext);
        p.rim(next,deck::focus,2);
    } else {
        p.iron(next);
        p.label(next,choice ? "Choose on game screen" : "Waiting",3,deck::muted,true);
    }
    p.iron(skip,canSkip && pressedId_ == kPressIdCutSkip);
    p.label(skip,canSkip ? "Skip Cutscene" : "Skip Locked",3,canSkip ? kColText : deck::muted,true);
    p.iron({30,oy+684,964,56},false,true);
    p.fill({50,oy+690,924,44},deck::rail);
    p.key({54,oy+699,26,26},"A");
    p.label({90,oy+684,104,56},choice ? "Confirm" : "Next",2,deck::muted);
    const auto speedBox = speedRect(oy);
    if (!choice && pressedId_ == kPressIdCutSpeed) p.rim(deck::inner(speedBox,4),deck::focus);
    char factor[8];
    std::snprintf(factor,sizeof(factor),"%dx",std::clamp(speed,1,3));
    p.key({speedBox.x+10,oy+699,128,26},"SELECT+R1");
    p.label({speedBox.x+150,oy+684,142,56},"Scene Speed",2,deck::muted);
    p.seal({speedBox.x+298,oy+699,52,26},factor);
    // Phase 8B reveal follows real UI time even when scene simulation is accelerated.
    p.label({582,oy+684,180,56},toast,2,deck::gold,true);
    p.label({770,oy+684,128,56},"Text Speed",2,deck::muted);
    p.seal({910,oy+699,56,26},"1x");
}

void HudBottom::renderShopDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                               const UiAssets* uiAssets) const {
    const auto& c = party.companion;
    const deck::Paint p{ren,uiAssets,deckText_};
    SDL_Rect hdr{28, oy + 24, 968, 60};
    p.iron(hdr,false,true);
    if(uiAssets) uiAssets->drawOrnament(ren,Ornament::Signpost,{46,oy+34,39,39});
    p.label({98,oy+30,610,48},c.shopTitle.empty()?"Shop":c.shopTitle,3,deck::gold);
    char gBuf[48];
    if (c.shopIsStorage) std::snprintf(gBuf, sizeof(gBuf), "Bag %d/80  Box %d/40", c.bagCount, c.storageCount);
    else std::snprintf(gBuf, sizeof(gBuf), "%d G", party.menuEquip.gold);
    BitmapText::drawShadowed(ren, 972 - BitmapText::measureWidth(gBuf, 2), oy + 44, 2, gBuf, kColGold.r, kColGold.g, kColGold.b);
    const int tabCount = c.shopIsStorage ? 2 : 3;

    static constexpr const char* kShopTabs[3] = {"Buy", "Sell", "Investigate"};
    static constexpr const char* kStorTabs[2] = {"Deposit to Box", "Withdraw to Bag"};
    for (int t = 0; t < tabCount; ++t) {
        auto tr=shopTabRect(t,oy,c.shopIsStorage);
        const char* caption=c.shopIsStorage?kStorTabs[t]:kShopTabs[t];
        if(c.shopTab==t) p.cta(tr,caption,pressedId_==460+t,2);
        else { p.iron(tr); p.label(tr,caption,2,kColText,true); }
    }

    SDL_Rect left{28, oy + 196, 476, 424};
    SDL_Rect right{520, oy + 196, 476, 424};
    p.folio(left);
    p.iron(right,false,true);
    if (!c.shopSelectedItem.present) {
        p.label(left,"No item selected",2,deck::muted,true);
        BitmapText::drawCenteredShadowed(ren, 758, oy + 398, 2, "Pick an item on top screen", kColDimText.r, kColDimText.g, kColDimText.b);
    } else {
        const auto& it = c.shopSelectedItem;
        SDL_Rect well{48, oy + 224, 72, 72};
        drawBevelFrame(ren, well, kColSocket, true, false, false);
        if (uiAssets && it.iconAtlasIdx >= 0) uiAssets->drawItemIcon(ren, it.iconAtlasIdx, {well.x + 6, well.y + 6, 60, 60}, false);
        p.paragraph({136,oy+218,338,46},it.name,2,kColText,false);
        char pBuf[48];
        if (!c.shopIsStorage && c.shopSelectedPrice > 0) std::snprintf(pBuf, sizeof(pBuf), "Price: %d G", c.shopSelectedPrice);
        else if (!c.shopIsStorage && c.shopTab==2 && c.shopSellValue>0) std::snprintf(pBuf,sizeof(pBuf),"Sell value: %d G",c.shopSellValue);
        else if (c.shopCompareSlot >= 0) std::snprintf(pBuf, sizeof(pBuf), "Req Lv.%d", std::max(1, it.equipLevel));
        else std::snprintf(pBuf, sizeof(pBuf), "%s", "Inventory item");
        p.label({136,oy+266,338,28},pBuf,2,deck::gold);
        if (c.shopCompareSlot >= 0) {
            for (int row = 0; row < 3; ++row) {
                for (int x : {44,536})
                    drawBevelFrame(ren, {x, oy + 323 + row * 68, 444, 54}, kColSocket, false, false);
            }
            char st1[48], st2[48], st3[48];
            std::snprintf(st1, sizeof(st1), "DMG: %d", it.maxDmg);
            std::snprintf(st2, sizeof(st2), "DEF: %d", it.def);
            std::snprintf(st3, sizeof(st3), "M.DEF: %d", it.magDef);
            BitmapText::drawShadowed(ren, 52, oy + 340, 2, st1, kColText.r, kColText.g, kColText.b);
            BitmapText::drawShadowed(ren, 52, oy + 408, 2, st2, kColText.r, kColText.g, kColText.b);
            BitmapText::drawShadowed(ren, 52, oy + 476, 2, st3, kColText.r, kColText.g, kColText.b);
            BitmapText::drawShadowed(ren, 544, oy + 224, 2, "Compare vs Equipped", kColGold.r, kColGold.g, kColGold.b);
            const auto& eq = c.shopCompareEquipped;
            BitmapText::drawShadowed(ren, 544, oy + 264, 2, eq.present ? eq.name.substr(0, 24) : "Empty Slot",
                                     kColMuted.r, kColMuted.g, kColMuted.b);
            auto drawD = [&](int y, const char* lbl, int diff) {
                char b[32];
                std::snprintf(b, sizeof(b), "%s: %s%d", lbl, diff >= 0 ? "+" : "", diff);
                RgbaColor col = (diff > 0) ? RgbaColor{92, 230, 138, 255} : ((diff < 0) ? kColDanger : kColMuted);
                BitmapText::drawShadowed(ren, 544, y, 2, b, col.r, col.g, col.b);
            };
            drawD(oy + 340, "DMG", it.maxDmg - (eq.present ? eq.maxDmg : 0));
            drawD(oy + 408, "DEF", it.def - (eq.present ? eq.def : 0));
            drawD(oy + 476, "M.DEF", it.magDef - (eq.present ? eq.magDef : 0));
        } else {
            p.fill({50,oy+320,430,176},deck::rail);
            p.rim({50,oy+320,430,176},deck::brass);
            p.paragraph({66,oy+342,398,138},c.shopUse.empty()?"Consumable / Material":c.shopUse,2,kColText,false);
            p.label({540,oy+220,430,42},"Compare vs Equipped",2,deck::gold);
            BitmapText::drawCenteredShadowed(ren, 758, oy + 398, 2, "No equipment comparison",
                                             kColDimText.r, kColDimText.g, kColDimText.b);
        }
    }

    if (!c.shopIsStorage) {
        p.cta(shopAction(0,oy),c.shopTab==2?"Investigate (A)":c.shopTab?"Sell (A)":"Buy (A)",pressedId_==470,2);
        bool can=c.shopTab==2 && c.shopCanEnchant && c.shopCompareSlot>=0;
        p.iron(shopAction(1,oy),can && pressedId_==471);
        p.label(shopAction(1,oy),"Enchant (X)",2,can?deck::gold:kColDimText,true);
        p.iron(shopAction(2,oy),pressedId_==472);
        p.label(shopAction(2,oy),"Close (B)",2,kColText,true);
    } else {
        const char* actLbl = c.shopTab == 0 ? "Deposit (A)" : "Withdraw (A)";
        SDL_Rect b1{28, oy + 648, 476, 92};
        SDL_Rect b2{520, oy + 648, 476, 92};
        drawBevelFrame(ren, b1, pressedId_ == 470 ? kColPressed : kColHover, true, pressedId_ == 470, true);
        BitmapText::drawCenteredShadowed(ren, b1.x + b1.w / 2, b1.y + 34, 3, actLbl, kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        drawBevelFrame(ren, b2, pressedId_ == 472 ? kColPressed : RgbaColor{56, 36, 34, 255}, false, pressedId_ == 472, false);
        BitmapText::drawCenteredShadowed(ren, b2.x + b2.w / 2, b2.y + 34, 3, "Close (B)", kColText.r, kColText.g, kColText.b);
    }
}

void HudBottom::renderMixtureDeck(SDL_Renderer* ren, int oy, const LivePartyState& party,
                                  const UiAssets* uiAssets) const {
    const auto& c = party.companion;
    SDL_Rect hdr{28, oy + 24, 800, 60};
    drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
    BitmapText::drawShadowed(ren, 48, oy + 40, 3, "Fusion Machine", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    SDL_Rect cls{844, oy + 24, 152, 60};
    drawBevelFrame(ren, cls, pressedId_ == 480 ? kColPressed : RgbaColor{56, 36, 34, 255}, false, pressedId_ == 480, false);
    BitmapText::drawCenteredShadowed(ren, cls.x + cls.w / 2, cls.y + 22, 2, "Close (B)", kColText.r, kColText.g, kColText.b);

    SDL_Rect left{28, oy + 108, 420, 512};
    SDL_Rect right{468, oy + 108, 528, 512};
    drawBevelFrame(ren, left, kColSurface, false, false, true);
    drawBevelFrame(ren, right, kColSurface, false, false, true);

    if (c.mixCount <= 0) {
        BitmapText::drawCenteredShadowed(ren, 238, oy + 356, 2, "No recipes unlocked", kColMuted.r, kColMuted.g, kColMuted.b);
    } else {
        SDL_Rect well{178, oy + 180, 120, 120};
        drawBevelFrame(ren, well, kColSocket, c.mixCanCraft, false, false);
        if (uiAssets && c.mixResultIcon >= 0) uiAssets->drawItemIcon(ren, c.mixResultIcon, {well.x + 12, well.y + 12, 96, 96}, !c.mixCanCraft);
        BitmapText::drawCenteredShadowed(ren, 238, oy + 332, 2, c.mixResultName.substr(0, 22), kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
        BitmapText::drawCenteredShadowed(ren, 238, oy + 378, 2,
                                         c.mixCanCraft ? "READY TO CRAFT" : "MISSING MATERIALS",
                                         c.mixCanCraft ? 92 : kColDanger.r,
                                         c.mixCanCraft ? 230 : kColDanger.g,
                                         c.mixCanCraft ? 138 : kColDanger.b);
        BitmapText::drawShadowed(ren, 492, oy + 128, 2, "Required Ingredients", kColGold.r, kColGold.g, kColGold.b);
        for (int i = 0; i < c.mixIngCount; ++i) {
            const auto& ing = c.mixIngredients[static_cast<size_t>(i)];
            SDL_Rect row{488, oy + 174 + i * 82, 488, 68};
            bool ok = (ing.have >= ing.need);
            drawBevelFrame(ren, row, kColSocket, ok, false, false);
            if (uiAssets && ing.icon >= 0) uiAssets->drawItemIcon(ren, ing.icon, {row.x + 10, row.y + 10, 48, 48}, !ok);
            BitmapText::drawShadowed(ren, row.x + 70, row.y + 22, 2, ing.name.substr(0, 18), kColText.r, kColText.g, kColText.b);
            char cnt[24];
            std::snprintf(cnt, sizeof(cnt), "%d / %d", ing.have, ing.need);
            BitmapText::drawShadowed(ren, row.x + row.w - 18 - BitmapText::measureWidth(cnt, 2), row.y + 22, 2, cnt,
                                     ok ? 92 : kColDanger.r, ok ? 230 : kColDanger.g, ok ? 138 : kColDanger.b);
        }
    }

    SDL_Rect b1{28, oy + 648, 476, 92};
    SDL_Rect b2{520, oy + 648, 476, 92};
    drawBevelFrame(ren, b1, c.mixCanCraft ? (pressedId_ == 481 ? kColPressed : RgbaColor{38, 68, 44, 255}) : kColSocket,
                   c.mixCanCraft, pressedId_ == 481, c.mixCanCraft);
    BitmapText::drawCenteredShadowed(ren, b1.x + b1.w / 2, b1.y + 34, 3,
                                     c.mixCanCraft ? "Craft Item (A)" : "Missing Items",
                                     c.mixCanCraft ? kColGoldHi.r : kColDimText.r,
                                     c.mixCanCraft ? kColGoldHi.g : kColDimText.g,
                                     c.mixCanCraft ? kColGoldHi.b : kColDimText.b);
    drawBevelFrame(ren, b2, pressedId_ == 482 ? kColPressed : RgbaColor{56, 36, 34, 255}, false, pressedId_ == 482, false);
    BitmapText::drawCenteredShadowed(ren, b2.x + b2.w / 2, b2.y + 34, 3, "Close (B)", kColText.r, kColText.g, kColText.b);
}

void HudBottom::renderWorldMapDeck(SDL_Renderer* ren, int oy, const LivePartyState& party) const {
    const auto& c = party.companion;
    SDL_Rect hdr{28, oy + 24, 800, 60};
    drawBevelFrame(ren, hdr, kColHudHdr, false, false, true);
    BitmapText::drawShadowed(ren, 48, oy + 40, 3, "World Map Fast Travel", kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    SDL_Rect cls{844, oy + 24, 152, 60};
    drawBevelFrame(ren, cls, pressedId_ == 490 ? kColPressed : RgbaColor{56, 36, 34, 255}, false, pressedId_ == 490, false);
    BitmapText::drawCenteredShadowed(ren, cls.x + cls.w / 2, cls.y + 22, 2, "Close (B)", kColText.r, kColText.g, kColText.b);

    SDL_Rect listCard{28, oy + 108, 536, 580};
    drawBevelFrame(ren, listCard, kColSurface, false, false, true);
    const int visible = 7;
    const int maxScroll = std::max(0, static_cast<int>(c.worldRegions.size()) - visible);
    const int curScroll = std::clamp(worldListScroll_, 0, maxScroll);
    for (int row = 0; row < visible; ++row) {
        int idx = curScroll + row;
        if (idx >= static_cast<int>(c.worldRegions.size())) break;
        const auto& rg = c.worldRegions[static_cast<size_t>(idx)];
        bool sel = (rg.nodeId == c.worldFocusNode);
        SDL_Rect rr{36, oy + 128 + row * 68, 520, 58};
        drawBevelFrame(ren, rr, sel ? kColHover : kColElevated, sel, pressedId_ == 500 + row, false);
        BitmapText::drawShadowed(ren, rr.x + 16, rr.y + 20, 2, rg.name.substr(0, 22),
                                 sel ? kColGoldHi.r : kColText.r, sel ? kColGoldHi.g : kColText.g, sel ? kColGoldHi.b : kColText.b);
        const char* tag = rg.isCurrent ? "HERE" : (rg.visited ? "OPEN" : "LOCK");
        BitmapText::drawShadowed(ren, rr.x + rr.w - 16 - BitmapText::measureWidth(tag, 1), rr.y + 24, 1, tag,
                                 rg.visited ? 92 : kColDimText.r, rg.visited ? 230 : kColDimText.g, rg.visited ? 138 : kColDimText.b);
    }
    if (maxScroll > 0) {
        drawGrimoireButton(ren, pressedId_, 508, {36, oy + 614, 250, 54}, "Up", curScroll > 0 ? kColElevated : kColSocket, false, 2);
        drawGrimoireButton(ren, pressedId_, 509, {306, oy + 614, 250, 54}, "Down", curScroll < maxScroll ? kColElevated : kColSocket, false, 2);
    }

    SDL_Rect det{580, oy + 108, 416, 632};
    drawBevelFrame(ren, det, kColSurface, false, false, true);
    BitmapText::drawCenteredShadowed(ren, det.x + det.w / 2, oy + 188, 2, c.worldFocusName.substr(0, 22),
                                     kColGoldHi.r, kColGoldHi.g, kColGoldHi.b);
    BitmapText::drawCenteredShadowed(ren, det.x + det.w / 2, oy + 244, 2,
                                     c.worldCanWarp ? "Unlocked - Ready to Warp" : "Locked - Visit on foot first",
                                     c.worldCanWarp ? 92 : kColMuted.r,
                                     c.worldCanWarp ? 230 : kColMuted.g,
                                     c.worldCanWarp ? 138 : kColMuted.b);
    SDL_Rect wp{592, oy + 540, 396, 92};
    drawBevelFrame(ren, wp, c.worldCanWarp ? (pressedId_ == 510 ? kColPressed : kColHover) : kColSocket,
                   c.worldCanWarp, pressedId_ == 510, c.worldCanWarp);
    BitmapText::drawCenteredShadowed(ren, wp.x + wp.w / 2, wp.y + 34, 3,
                                     c.worldCanWarp ? "Warp Here (A)" : "Locked",
                                     c.worldCanWarp ? kColGoldHi.r : kColDimText.r,
                                     c.worldCanWarp ? kColGoldHi.g : kColDimText.g,
                                     c.worldCanWarp ? kColGoldHi.b : kColDimText.b);
    SDL_Rect bk{592, oy + 648, 396, 84};
    drawBevelFrame(ren, bk, pressedId_ == 511 ? kColPressed : RgbaColor{56, 36, 34, 255}, false, pressedId_ == 511, false);
    BitmapText::drawCenteredShadowed(ren, bk.x + bk.w / 2, bk.y + 30, 2, "Close (B)", kColText.r, kColText.g, kColText.b);
}

void HudBottom::renderGameOverDeck(SDL_Renderer* ren, int oy, const LivePartyState& party) const {
    const auto& c = party.companion;
    SDL_Rect hdr{64, oy + 54, 896, 120};
    drawBevelFrame(ren, hdr, {58, 22, 22, 255}, true, false, true);
    BitmapText::drawCenteredShadowed(ren, 512, oy + 82, 4, "PARTY WIPED OUT", kColDanger.r, kColDanger.g, kColDanger.b);
    char sBuf[48];
    std::snprintf(sBuf, sizeof(sBuf), "Resurrection Scrolls: %d", c.resurrectionScrolls);
    BitmapText::drawCenteredShadowed(ren, 512, oy + 138, 2, sBuf, kColText.r, kColText.g, kColText.b);

    const bool hasScroll = (c.resurrectionScrolls > 0);
    SDL_Rect rev{64, oy + 316, 896, 148};
    drawBevelFrame(ren, rev, hasScroll ? kColHover : kColSocket, hasScroll, pressedId_ == 520, hasScroll);
    BitmapText::drawCenteredShadowed(ren, 512, rev.y + 42, 3,
                                     hasScroll ? "Use Resurrection Scroll" : "No Scrolls Available",
                                     hasScroll ? kColGoldHi.r : kColDimText.r,
                                     hasScroll ? kColGoldHi.g : kColDimText.g,
                                     hasScroll ? kColGoldHi.b : kColDimText.b);
    BitmapText::drawCenteredShadowed(ren, 512, rev.y + 92, 2,
                                     hasScroll ? "Revive party right here" : "Return to Title to continue",
                                     kColMuted.r, kColMuted.g, kColMuted.b);

    SDL_Rect tit{64, oy + 500, 896, 148};
    drawBevelFrame(ren, tit, pressedId_ == 521 ? kColPressed : kColElevated, false, pressedId_ == 521, false);
    BitmapText::drawCenteredShadowed(ren, 512, tit.y + 56, 3, "Return to Title", kColText.r, kColText.g, kColText.b);
}

} // namespace inotia3
