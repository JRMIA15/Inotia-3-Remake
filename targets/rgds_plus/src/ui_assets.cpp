#include "ui_assets.hpp"
#include "png_decoder.hpp"

#include <algorithm>
#include <iostream>
#include <vector>

namespace inotia3 {

namespace {

SDL_Texture* createTexFromRgba(SDL_Renderer* ren, int w, int h, const std::vector<uint8_t>& rgba) {
    if (!ren || w <= 0 || h <= 0 || rgba.size() < static_cast<size_t>(w) * static_cast<size_t>(h) * 4u) {
        return nullptr;
    }
    SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!tex) return nullptr;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_UpdateTexture(tex, nullptr, rgba.data(), w * 4);
    return tex;
}

struct DecodedSheet {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> rgba;
    bool loaded = false;
};

DecodedSheet loadSheet(const std::string& resDir, const char* filename) {
    DecodedSheet s;
    std::string path = resolveCaseInsensitivePath(resDir, filename);
    s.loaded = decodePngRgba(path, s.w, s.h, s.rgba);
    if (!s.loaded) {
        std::cerr << "[UiAssets] Warning: could not decode " << path << "\n";
    }
    return s;
}

} // namespace

bool UiAssets::init(const std::string& resDir, SDL_Renderer* botRen) {
    shutdown();
    botRen_ = botRen;

    DecodedSheet skill = loadSheet(resDir, "skillicon.png.jpg");
    DecodedSheet item1 = loadSheet(resDir, "Item1.png.jpg");
    DecodedSheet item2 = loadSheet(resDir, "Item2.png.jpg");
    DecodedSheet wm = loadSheet(resDir, "worldmap.png.jpg");

    if (botRen_) {
        if (skill.loaded) botSkill_ = createTexFromRgba(botRen_, skill.w, skill.h, skill.rgba);
        if (item1.loaded) botItem1_ = createTexFromRgba(botRen_, item1.w, item1.h, item1.rgba);
        if (item2.loaded) botItem2_ = createTexFromRgba(botRen_, item2.w, item2.h, item2.rgba);
        if (wm.loaded) {
            botWorldMap_ = createTexFromRgba(botRen_, wm.w, wm.h, wm.rgba);
            wmW_ = wm.w;
            wmH_ = wm.h;
        }
    }

    return hasSkillIcons() || hasItemIcons();
}

void UiAssets::shutdown() {
    auto destroyTex = [](SDL_Texture*& t) {
        if (t) {
            SDL_DestroyTexture(t);
            t = nullptr;
        }
    };
    destroyTex(botSkill_);
    destroyTex(botItem1_);
    destroyTex(botItem2_);
    destroyTex(botWorldMap_);
    wmW_ = wmH_ = 0;
    botRen_ = nullptr;
}

SDL_Texture* UiAssets::itemTexFor(SDL_Renderer* ren, int itemIconId) const {
    if (!ren || itemIconId < 0 || itemIconId >= 450) return nullptr;
    return (itemIconId >= 225) ? botItem2_ : botItem1_;
}

bool UiAssets::copyWithTint(SDL_Renderer* ren, SDL_Texture* tex,
                            const SDL_Rect& src, const SDL_Rect& dst, bool dimmed) {
    if (!ren || !tex || dst.w <= 0 || dst.h <= 0) return false;
    if (dimmed) {
        SDL_SetTextureColorMod(tex, 130, 120, 110);
        SDL_SetTextureAlphaMod(tex, 175);
    }
    SDL_RenderCopy(ren, tex, &src, &dst);
    if (dimmed) {
        SDL_SetTextureColorMod(tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(tex, 255);
    }
    return true;
}

bool UiAssets::drawSkillIconByIndex(SDL_Renderer* ren, int iconIdx,
                                    const SDL_Rect& dst, bool dimmed) const {
    if (!ren || !botSkill_ || iconIdx < 0 || iconIdx >= 96) return false;
    int col = iconIdx & 7;
    int row = iconIdx >> 3;
    SDL_Rect src{col * 39 + 1, row * 39, 38, 38};
    return copyWithTint(ren, botSkill_, src, dst, dimmed);
}

bool UiAssets::drawItemIcon(SDL_Renderer* ren, int itemIconId,
                            const SDL_Rect& dst, bool dimmed) const {
    SDL_Texture* tex = itemTexFor(ren, itemIconId);
    if (!tex || itemIconId < 0 || itemIconId >= 450) return false;
    int local = (itemIconId >= 225) ? (itemIconId - 225) : itemIconId;
    int col = local % 15;
    int row = local / 15;
    SDL_Rect src{col * 33, row * 33, 33, 33};
    return copyWithTint(ren, tex, src, dst, dimmed);
}

bool UiAssets::drawMiniPortrait(SDL_Renderer* ren, int portraitIdx, bool activeColor,
                                const SDL_Rect& dst) const {
    if (!ren || !botSkill_) return false;
    int clamped = std::clamp(portraitIdx, 0, 19);
    int row = clamped % 10;
    int col = clamped / 10;
    int baseX = activeColor ? 323 : 405;
    SDL_Rect src{baseX + col * 41, 2 + row * 46, 40, 45};
    return copyWithTint(ren, botSkill_, src, dst, false);
}

bool UiAssets::drawWorldMap(SDL_Renderer* ren, const SDL_Rect& dst) const {
    if (!ren || !botWorldMap_ || wmW_ <= 0 || wmH_ <= 0) return false;
    SDL_Rect src{0, 0, wmW_, wmH_};
    return copyWithTint(ren, botWorldMap_, src, dst, false);
}

} // namespace inotia3
