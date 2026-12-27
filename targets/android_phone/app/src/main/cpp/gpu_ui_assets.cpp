#include "gpu_ui_assets.hpp"

#include <algorithm>
#include <cmath>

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

bool GpuUiAssets::init(const std::string& /*resDir*/,const native::SpritePack& pack) {
    pack_ = &pack;
    // Last row holds the bronze sockets and pressed / released attack frames.
    constexpr int kCell = 104;
    constexpr int kCols = 5;
    constexpr int kRows = 6;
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
    // Bake small pixel-art bezels once. They share the portrait atlas and nearest sampling.
    auto bezel=[&](int id,int n,bool lit,bool pressed) {
        auto& cell=cuts_[id];
        cell.x=(id%kCols)*kCell;
        cell.y=(id/kCols)*kCell;
        cell.w=cell.h=n;
        const int radius=n/2;
        auto paint=[&](int x,int y,unsigned rgb) {
            auto* px=atlas.rgba.data()+4*((cell.y+y)*atlas.w+cell.x+x);
            px[0]=rgb>>16; px[1]=rgb>>8; px[2]=rgb; px[3]=255;
        };
        for(int y=-radius;y<=radius;++y) for(int x=-radius;x<=radius;++x) {
            const int d=radius-int(std::round(std::sqrt(float(x*x+y*y))));
            if(d<0) continue;
            const bool shine=x+y<0;
            const bool attack=n>32;
            unsigned c=0x201214;
            if(d==1) c=shine ? (lit?0xffe598:0xd79c60) : 0x804324;
            if(d==2) c=shine ? (lit?0xe6a543:0x9d6441) : 0x5a2f1d;
            if(attack && d==3) c=shine ? 0x935327:0xc88844;
            if(attack && d==5) c=shine ? 0x694124:0xedb461;
            if(d>(attack?5:3)) c=attack ? (pressed?0x9a5122:(y<-1?0x6c3922:0x50271b))
                                         : (lit ? 0x321d19 : 0x211617);
            if(attack && d==7 && (x+y)%4==0) c=0xb97432;
            paint(x+radius,y+radius,c);
        }
        for(int axis=0;axis<2;++axis) for(int dir : {-1,1}) {
            const int reach=radius-2;
            const int u=radius+(axis?0:dir*reach),v=radius+(axis?dir*reach:0);
            for(int i=-2;i<=2;++i) for(int j=-2;j<=2;++j) {
                int d=std::abs(i)+std::abs(j);
                if(d>2) continue;
                paint(u+i,v+j,d==2?0x442319:d==0?0xffefb9:
                      (lit?(pressed?0xffbe46:0x3cad99):0xba753b));
            }
        }
    };
    bezel(25,31,true,false);
    bezel(26,31,false,false);
    bezel(27,53,true,false);
    bezel(28,53,true,true);
    // Share the attack rim. Keep the map visible inside the thumb track.
    bezel(29,75,true,false);
    const auto& track=cuts_[29];
    for(int y=-37;y<=37;++y) for(int x=-37;x<=37;++x) {
        const int radius=int(std::round(std::sqrt(float(x*x+y*y))));
        if(radius>=32) continue;
        const int u=std::abs(x),v=std::abs(y);
        const int arrow=u+v;
        const bool notch=std::min(u,v)<=3 && arrow>=27 && arrow<=28;
        const unsigned c=notch ? (arrow==28?0xffdf87:0xb56b32)
                         : radius==30 ? 0x9d6036 : radius<17 ? 0x180f10 : 0x301c17;
        auto* px=atlas.rgba.data()+4*((track.y+37+y)*atlas.w+track.x+37+x);
        px[0]=c>>16; px[1]=c>>8; px[2]=c;
        px[3]=notch || radius==30 ? 255 : 156;
    }
    // Two thumb states fit beside the 53px attack buttons in their 104px cells.
    for(int down=0;down<2;++down) {
        const auto& socket=cuts_[25];
        auto& knob=cuts_[30+down];
        knob=socket;
        knob.x=cuts_[27+down].x+60;
        for(int y=0;y<31;++y) for(int x=0;x<31;++x) {
            auto* dest=atlas.rgba.data()+4*((knob.y+y)*atlas.w+knob.x+x);
            const int d=std::abs(x-15)+std::abs(y-15);
            if(d>8) {
                std::copy_n(atlas.rgba.data()+4*((socket.y+y)*atlas.w+socket.x+x),4,dest);
                continue;
            }
            unsigned c=y<15 ? 0xffde8b : 0xb16730;
            if(d==6) c=0x113334;
            if(d<6) c=y<15 ? 0x4ebfa3 : 0x217d6f;
            if(d<5 && x<15) c=down ? 0xfff7b9 : 0x9eefcb;
            dest[0]=c>>16; dest[1]=c>>8; dest[2]=c; dest[3]=255;
        }
    }
    skill_.w = pack.skillIcons().width;
    skill_.h = pack.skillIcons().height;
    item1_.w = pack.itemIcons1().width;
    item1_.h = pack.itemIcons1().height;
    item2_.w = pack.itemIcons2().width;
    item2_.h = pack.itemIcons2().height;
    return cuts_[0].w || cuts_[2].w || pack.skillIcons().valid() || pack.itemIcons1().valid();
}

void GpuUiAssets::uploadToGpu() {
    if (!ornaments_.tex && !ornaments_.rgba.empty())
        ornaments_.tex = createTex(ornaments_.rgba, ornaments_.w, ornaments_.h);
    if (pack_) {
        auto uploadFromPack = [&](Sheet& s, const native::RgbaImage& img) {
            if (!s.tex && img.valid()) {
                s.w = img.width;
                s.h = img.height;
                s.tex = createTex(img.rgba, img.width, img.height);
            }
        };
        uploadFromPack(skill_, pack_->skillIcons());
        uploadFromPack(item1_, pack_->itemIcons1());
        uploadFromPack(item2_, pack_->itemIcons2());
    }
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
    const auto& b=cuts_[light?25:26];
    if(!ornaments_.tex || !b.w) return false;
    r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,x,y,size,size,{255,255,255,alpha});
    return true;
}

void GpuUiAssets::drawStick(Gpu2dRenderer& r,float cx,float cy,float radius,float dx,float dy,
                            bool down,uint8_t alpha) const {
    if(!ornaments_.tex) return;
    const float pitch=2*radius/75;
    const float step=std::abs(pitch-std::round(pitch))<.15f ? std::round(pitch) : pitch;
    auto draw=[&](int id,float x,float y) {
        const auto& b=cuts_[id];
        const float size=b.w*step;
        r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,
                            std::round(x-size*.5f),std::round(y-size*.5f),size,size,{255,255,255,alpha});
    };
    draw(29,cx,cy);
    const float x=cx+dx*19*step,y=cy+dy*19*step;
    draw(down?31:30,x,y);
}

bool GpuUiAssets::drawGear(Gpu2dRenderer& r,float x,float y,float size,uint8_t alpha) const {
    const auto& b=cuts_[2];
    if(!ornaments_.tex || !b.w) return false;
    r.drawTextureRegion(ornaments_.tex,ornaments_.w,ornaments_.h,b.x,b.y,b.w,b.h,x,y,size,size,{255,255,255,alpha});
    return true;
}

bool GpuUiAssets::drawAttackButton(Gpu2dRenderer& r, float x, float y, float size, bool pressed, uint8_t alpha) const {
    if (!ornaments_.tex) return false;
    const auto& b = cuts_[pressed?28:27];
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
                const auto wall=[&](int x,int y) {
                    return x<0 || y<0 || x>=map.width || y>=map.height ||
                        (layer0[size_t(y)*map.width+x]&0x8000u)!=0;
                };
                const bool edge=blocked && (!wall(tx-1,ty)||!wall(tx+1,ty)||!wall(tx,ty-1)||!wall(tx,ty+1));
                uint8_t cr = edge ? 111 : blocked ? 36 : 164;
                uint8_t cg = edge ? 74 : blocked ? 26 : 137;
                uint8_t cb = edge ? 43 : blocked ? 21 : 91;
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
