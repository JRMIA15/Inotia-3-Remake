#include "ui_assets.hpp"
#include "sprite_pack.hpp"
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

void UiAssets::cacheGrimoire(const native::SpritePack& pack) {
    if (!botRen_) return;
    // Copy only the requested subimages, using the original atlas row pitch.
    auto cache = [&](SDL_Texture*& tex, const native::RgbaImage& image, native::PngiRecord src, Uint8 opacity) {
        if (tex || !image.valid() || !src.w || !src.h ||
            src.x + src.w > image.width || src.y + src.h > image.height ||
            image.rgba.size() < size_t(image.width) * image.height * 4) return;
        tex = SDL_CreateTexture(botRen_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, src.w, src.h);
        if (!tex) return;
        const auto* pixel = image.rgba.data() + (size_t(src.y) * image.width + src.x) * 4;
        if (SDL_UpdateTexture(tex, nullptr, pixel, image.width * 4) != 0) {
            SDL_DestroyTexture(tex);
            tex = nullptr;
            return;
        }
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(tex, opacity);
    };
    auto add = [&](Ornament id, const native::RgbaImage& sheet, native::PngiRecord src, Uint8 opacity = 255) {
        cache(ornaments_[static_cast<size_t>(id)], sheet, src, opacity);
    };
    using namespace native::carnia;
    add(Ornament::GearSlot,pack.ui1Sheet(),{101,2,37,34});
    add(Ornament::GearFocus,pack.ui1Sheet(),{464,2,37,34});
    add(Ornament::BagActive,pack.ui1Sheet(),{3,4,27,28});
    add(Ornament::Bag,pack.ui1Sheet(),{37,5,27,26});
    add(Ornament::QuestBag,pack.ui1Sheet(),{70,4,26,27});
    add(Ornament::Bar,pack.ui2Sheet(),{102,2,39,36});
    add(Ornament::BarFocus,pack.ui2Sheet(),{144,2,39,36});
    for (int i=0;i<8;++i)
        add(static_cast<Ornament>(int(Ornament::Empty0)+i),pack.ui1Sheet(),
            {uint16_t(394+35*(i%2)),uint16_t(2+35*(i/2)),32,32},195);
    add(Ornament::Wood, pack.titleSheet(), wood);
    add(Ornament::Stone, pack.titleSheet(), stone);
    add(Ornament::Light, pack.ui0Sheet(), light);
    add(Ornament::Dark, pack.ui0Sheet(), dark);
    add(Ornament::Pile, pack.ui1Sheet(), pile);
    add(Ornament::Gear, pack.mainMenuSheet(), gear);
    add(Ornament::Speech, pack.questSheet(), speech);
    add(Ornament::Coin, pack.questSheet(), coin);
    add(Ornament::Signpost,pack.questSheet(),{142,428,39,39});
    add(Ornament::Question,pack.questSheet(),{376,389,12,15});
    add(Ornament::Exclamation,pack.questSheet(),{356,389,10,15});
    for (int i = 0; i < 4; ++i)
        add(static_cast<Ornament>(int(Ornament::TL) + i), pack.ui2Sheet(), corners[i], 199);
    for (int i = 0; i < int(busts_.size()); ++i) {
        const native::RgbaImage* sheet = nullptr;
        native::PngiRecord piece{};
        if (pack.getMiniPortraitSlice(i, sheet, piece) && sheet)
            cache(busts_[i], *sheet, piece, 255);
    }
}

bool UiAssets::drawOrnament(SDL_Renderer* ren, Ornament id, const SDL_Rect& dst) const {
    const auto i = static_cast<size_t>(id);
    return ren && ren == botRen_ && i < ornaments_.size() && ornaments_[i] &&
           SDL_RenderCopy(ren, ornaments_[i], nullptr, &dst) == 0;
}

bool UiAssets::drawBust(SDL_Renderer* ren, int index, const SDL_Rect& dst) const {
    if (!ren || ren != botRen_ || index < 0 || index >= int(busts_.size()) || !busts_[index]) return false;
    int w = 0, h = 0;
    if (SDL_QueryTexture(busts_[index], nullptr, nullptr, &w, &h) != 0 || w <= 0 || h <= 0) return false;
    const float scale = std::min(float(dst.w) / w, float(dst.h) / h);
    const int width = int(w * scale), height = int(h * scale);
    SDL_Rect fit{dst.x + (dst.w - width) / 2, dst.y + dst.h - height, width, height};
    return SDL_RenderCopy(ren, busts_[index], nullptr, &fit) == 0;
}

void UiAssets::shutdown() {
    auto destroyTex = [](SDL_Texture*& t) {
        if (t) {
            SDL_DestroyTexture(t);
            t = nullptr;
        }
    };
    for (auto& tex : ornaments_) destroyTex(tex);
    for (auto& tex : busts_) destroyTex(tex);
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
