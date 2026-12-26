#include "gpu_ui_assets.hpp"
#include "png_decoder.hpp"

#include <algorithm>

namespace inotia3::android {

GLuint GpuUiAssets::createTex(const std::vector<uint8_t>& rgba, int w, int h, bool linear) {
    if (w <= 0 || h <= 0 || rgba.size() < static_cast<size_t>(w) * static_cast<size_t>(h) * 4u) return 0;
    GLint previousTexture=0,previousAlignment=4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousTexture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&previousAlignment);
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    GLenum f = linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,previousAlignment);
    glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(previousTexture));
    return tex;
}

bool GpuUiAssets::init(const std::string& resDir,const native::SpritePack& pack) {
    auto load = [&](const char* name, Sheet& s) {
        std::string path = resolveCaseInsensitivePath(resDir, name);
        decodePngRgba(path, s.w, s.h, s.rgba);
    };
    // Pack verified HUD regions + original Attack rune/glow sprites (104px cells, 5x5 = 520x520).
    constexpr int kCell = 104;
    constexpr int kCols = 5;
    constexpr int kRows = 5;
    auto& atlas=ornaments_;
    atlas.w=kCols*kCell;
    atlas.h=kRows*kCell;
    atlas.rgba.assign(atlas.w*atlas.h*4,0);
    cuts_={};
    auto copy=[&](int index,const native::RgbaImage& src,native::PngiRecord cut) {
        if(!src.valid() || !cut.w || !cut.h || cut.w>kCell || cut.h>kCell ||
           unsigned(cut.x)+cut.w>unsigned(src.width) || unsigned(cut.y)+cut.h>unsigned(src.height) ||
           src.rgba.size()<size_t(src.width)*src.height*4) return;
        auto dst=cut;
        dst.x=(index%kCols)*kCell;
        dst.y=(index/kCols)*kCell;
        for(int row=0;row<cut.h;++row)
            std::copy_n(src.rgba.data()+4*((cut.y+row)*src.width+cut.x),4*cut.w,
                        atlas.rgba.data()+4*((dst.y+row)*atlas.w+dst.x));
        cuts_[index]=dst;
    };
    copy(0,pack.ui0Sheet(),native::carnia::light);
    copy(1,pack.ui0Sheet(),native::carnia::dark);
    copy(2,pack.mainMenuSheet(),native::carnia::gear);
    for(int i=0;i<20;++i) {
        const native::RgbaImage* src=nullptr;
        native::PngiRecord rect{};
        if(pack.getMiniPortraitSlice(i,src,rect) && src) copy(3+i,*src,rect);
    }
    copy(23,pack.ui0Sheet(),{434,104,76,76}); // Original circular Attack rune button
    copy(24,pack.ui0Sheet(),{411,2,99,99});   // Original Attack press glow
    load("skillicon.png.jpg", skill_);
    load("Item1.png.jpg", item1_);
    load("Item2.png.jpg", item2_);
    return cuts_[0].w || cuts_[2].w || !skill_.rgba.empty() || !item1_.rgba.empty();
}

void GpuUiAssets::uploadToGpu() {
    for(auto* s:{&skill_,&item1_,&item2_,&ornaments_})
        if(!s->tex && !s->rgba.empty()) s->tex=createTex(s->rgba,s->w,s->h);
}

void GpuUiAssets::shutdown() {
    for(auto* s:{&skill_,&item1_,&item2_,&ornaments_}) {
        if(s->tex) glDeleteTextures(1,&s->tex);
        s->tex=0;
    }
    if (minimapTex_) { glDeleteTextures(1, &minimapTex_); minimapTex_ = 0; }
    cachedTilesPtr_ = nullptr;
}

void GpuUiAssets::onContextLost() {
    for(auto* s:{&skill_,&item1_,&item2_,&ornaments_}) s->tex=0;
    minimapTex_ = 0;
    cachedTilesPtr_ = nullptr;
}

bool GpuUiAssets::drawSocket(Gpu2dRenderer& r,bool light,float x,float y,float size,uint8_t alpha) const {
    const auto& b=cuts_[light?0:1];
    if(!ornaments_.tex || !b.w) return false;
    r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,x,y,size,size,{255,255,255,alpha});
    return true;
}

bool GpuUiAssets::drawGear(Gpu2dRenderer& r,float x,float y,float size,uint8_t alpha) const {
    const auto& b=cuts_[2];
    if(!ornaments_.tex || !b.w) return false;
    r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,x,y,size,size,{255,255,255,alpha});
    return true;
}

bool GpuUiAssets::drawAttackButton(Gpu2dRenderer& r, float x, float y, float size, bool pressed, uint8_t alpha) const {
    if (!ornaments_.tex) return false;
    const auto& b = cuts_[23];
    if (!b.w) return false;
    if (pressed && cuts_[24].w) {
        const auto& g = cuts_[24];
        const float gs = size * 1.24f;
        const float off = (gs - size) * 0.5f;
        r.drawTextureRegion(ornaments_.tex, ornaments_.w, ornaments_.h, g.x, g.y, g.w, g.h,
                            x - off, y - off, gs, gs, {255, 232, 168, alpha});
    }
    r.drawTextureRegion(ornaments_.tex, ornaments_.w, ornaments_.h, b.x, b.y, b.w, b.h,
                        x, y, size, size, pressed ? Color4{255, 240, 200, alpha} : Color4{255, 255, 255, alpha});
    return true;
}

bool GpuUiAssets::drawSkillIcon(Gpu2dRenderer& r, int iconIdx, float x, float y, float w, float h, bool dimmed,uint8_t opacity) const {
    if (!skill_.tex || iconIdx < 0 || iconIdx >= 96) return false;
    int col = iconIdx & 7;
    int row = iconIdx >> 3;
    Color4 tint = dimmed ? Color4{130,120,110,uint8_t(175*opacity/255)} : Color4{255,255,255,opacity};
    r.drawTextureRegion(skill_.tex, skill_.w, skill_.h, col * 39 + 1, row * 39, 38, 38, x, y, w, h, tint);
    return true;
}

bool GpuUiAssets::drawItemIcon(Gpu2dRenderer& r, int itemIconId, float x, float y, float w, float h, bool dimmed,uint8_t opacity) const {
    if (itemIconId < 0 || itemIconId >= 450) return false;
    const Sheet& s = (itemIconId >= 225) ? item2_ : item1_;
    if (!s.tex) return false;
    int local = (itemIconId >= 225) ? (itemIconId - 225) : itemIconId;
    int col = local % 15;
    int row = local / 15;
    Color4 tint = dimmed ? Color4{130,120,110,uint8_t(175*opacity/255)} : Color4{255,255,255,opacity};
    r.drawTextureRegion(s.tex, s.w, s.h, col * 33, row * 33, 33, 33, x, y, w, h, tint);
    return true;
}

bool GpuUiAssets::drawMiniPortrait(Gpu2dRenderer& r, int portraitIdx, bool activeColor,
                                   float x, float y, float w, float h,uint8_t opacity) const {
    int clamped = std::clamp(portraitIdx, 0, 19);
    const auto& b=cuts_[3+clamped];
    if(ornaments_.tex && b.w && b.h) {
        const float fit = std::min(w / static_cast<float>(b.w), h / static_cast<float>(b.h));
        const float dw = static_cast<float>(b.w) * fit;
        const float dh = static_cast<float>(b.h) * fit;
        const float dx = x + (w - dw) * 0.5f;
        const float dy = y + (h - dh) * 0.5f;
        r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,dx,dy,dw,dh,{255,255,255,opacity});
        return true;
    }
    if (!skill_.tex) return false;
    int row = clamped % 10;
    int col = clamped / 10;
    int baseX = activeColor ? 323 : 405;
    const float fit = std::min(w / 40.0f, h / 45.0f);
    const float dw = 40.0f * fit;
    const float dh = 45.0f * fit;
    r.drawTextureRegion(skill_.tex, skill_.w, skill_.h, baseX + col * 41, 2 + row * 46, 40, 45,
                        x + (w - dw) * 0.5f, y + (h - dh) * 0.5f, dw, dh,{255,255,255,opacity});
    return true;
}

void GpuUiAssets::prepareMinimap(const MapData& map,int mapId) {
    const auto& layer0=map.baseLayer;
    if(map.width<=0 || map.height<=0 || layer0.size()<size_t(map.width)*map.height) {
        cachedTilesPtr_=nullptr;
        return;
    }
    if(minimapId_!=mapId || cachedTilesPtr_!=layer0.data() || minimapW_!=map.width || minimapH_!=map.height) {
        minimapId_=mapId;
        if (minimapTex_) { glDeleteTextures(1, &minimapTex_); minimapTex_ = 0; }
        std::vector<uint8_t> rgba(static_cast<size_t>(map.width) * static_cast<size_t>(map.height) * 4u);
        for (int ty = 0; ty < map.height; ++ty) {
            for (int tx = 0; tx < map.width; ++tx) {
                size_t idx = static_cast<size_t>(ty * map.width + tx);
                uint16_t raw = layer0[idx];
                bool blocked = (raw & 0x8000u) != 0;
                uint8_t cr = blocked ? 34 : 86;
                uint8_t cg = blocked ? 28 : 98;
                uint8_t cb = blocked ? 22 : 70;
                rgba[idx * 4u + 0] = cr;
                rgba[idx * 4u + 1] = cg;
                rgba[idx * 4u + 2] = cb;
                rgba[idx * 4u + 3] = 240;
            }
        }
        minimapTex_ = createTex(rgba, map.width, map.height, false);
        minimapW_ = map.width;
        minimapH_ = map.height;
        cachedTilesPtr_ = layer0.data();
    }

}

void GpuUiAssets::computeMinimapFitRect(float x, float y, float w, float h,
                                        float& outX, float& outY, float& outW, float& outH) const {
    if (minimapW_ > 0 && minimapH_ > 0) {
        const float fit = std::min(w / static_cast<float>(minimapW_), h / static_cast<float>(minimapH_));
        outW = static_cast<float>(minimapW_) * fit;
        outH = static_cast<float>(minimapH_) * fit;
        outX = x + (w - outW) * 0.5f;
        outY = y + (h - outH) * 0.5f;
    } else {
        outX = x; outY = y; outW = w; outH = h;
    }
}

void GpuUiAssets::drawMinimapTerrain(Gpu2dRenderer& r,float x,float y,float w,float h,uint8_t opacity) const {
    r.drawRect(x,y,w,h,{18,14,12,opacity});
    if(minimapTex_ && cachedTilesPtr_ && minimapW_ > 0 && minimapH_ > 0) {
        float dx, dy, dw, dh;
        computeMinimapFitRect(x, y, w, h, dx, dy, dw, dh);
        r.drawTextureRegion(minimapTex_,minimapW_,minimapH_,0,0,minimapW_,minimapH_,dx,dy,dw,dh,{255,255,255,opacity});
    }
}

} // namespace inotia3::android
