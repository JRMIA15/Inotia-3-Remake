#include "gpu_ui_assets.hpp"
#include "png_decoder.hpp"

#include <algorithm>

namespace inotia3::android {

GLuint GpuUiAssets::createTex(const std::vector<uint8_t>& rgba, int w, int h, bool linear) {
    if (w <= 0 || h <= 0 || rgba.size() < static_cast<size_t>(w) * static_cast<size_t>(h) * 4u) return 0;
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
    return tex;
}

bool GpuUiAssets::init(const std::string& resDir) {
    auto load = [&](const char* name, Sheet& s) {
        std::string path = resolveCaseInsensitivePath(resDir, name);
        decodePngRgba(path, s.w, s.h, s.rgba);
    };
    load("skillicon.png.jpg", skill_);
    load("Item1.png.jpg", item1_);
    load("Item2.png.jpg", item2_);
    return !skill_.rgba.empty() || !item1_.rgba.empty();
}

void GpuUiAssets::uploadToGpu() {
    if (!skill_.tex && !skill_.rgba.empty()) skill_.tex = createTex(skill_.rgba, skill_.w, skill_.h);
    if (!item1_.tex && !item1_.rgba.empty()) item1_.tex = createTex(item1_.rgba, item1_.w, item1_.h);
    if (!item2_.tex && !item2_.rgba.empty()) item2_.tex = createTex(item2_.rgba, item2_.w, item2_.h);
}

void GpuUiAssets::shutdown() {
    if (skill_.tex) { glDeleteTextures(1, &skill_.tex); skill_.tex = 0; }
    if (item1_.tex) { glDeleteTextures(1, &item1_.tex); item1_.tex = 0; }
    if (item2_.tex) { glDeleteTextures(1, &item2_.tex); item2_.tex = 0; }
    if (minimapTex_) { glDeleteTextures(1, &minimapTex_); minimapTex_ = 0; }
    cachedTilesPtr_ = nullptr;
}

void GpuUiAssets::onContextLost() {
    skill_.tex = 0;
    item1_.tex = 0;
    item2_.tex = 0;
    minimapTex_ = 0;
    cachedTilesPtr_ = nullptr;
}

bool GpuUiAssets::drawSkillIcon(Gpu2dRenderer& r, int iconIdx, float x, float y, float w, float h, bool dimmed) const {
    if (!skill_.tex || iconIdx < 0 || iconIdx >= 96) return false;
    int col = iconIdx & 7;
    int row = iconIdx >> 3;
    Color4 tint = dimmed ? Color4{130, 120, 110, 175} : Color4{255, 255, 255, 255};
    r.drawTextureRegion(skill_.tex, skill_.w, skill_.h, col * 39 + 1, row * 39, 38, 38, x, y, w, h, tint);
    return true;
}

bool GpuUiAssets::drawItemIcon(Gpu2dRenderer& r, int itemIconId, float x, float y, float w, float h, bool dimmed) const {
    if (itemIconId < 0 || itemIconId >= 450) return false;
    const Sheet& s = (itemIconId >= 225) ? item2_ : item1_;
    if (!s.tex) return false;
    int local = (itemIconId >= 225) ? (itemIconId - 225) : itemIconId;
    int col = local % 15;
    int row = local / 15;
    Color4 tint = dimmed ? Color4{130, 120, 110, 175} : Color4{255, 255, 255, 255};
    r.drawTextureRegion(s.tex, s.w, s.h, col * 33, row * 33, 33, 33, x, y, w, h, tint);
    return true;
}

bool GpuUiAssets::drawMiniPortrait(Gpu2dRenderer& r, int portraitIdx, bool activeColor,
                                   float x, float y, float w, float h) const {
    if (!skill_.tex) return false;
    int clamped = std::clamp(portraitIdx, 0, 19);
    int row = clamped % 10;
    int col = clamped / 10;
    int baseX = activeColor ? 323 : 405;
    r.drawTextureRegion(skill_.tex, skill_.w, skill_.h, baseX + col * 41, 2 + row * 46, 40, 45, x, y, w, h);
    return true;
}

void GpuUiAssets::drawMinimapTerrain(Gpu2dRenderer& r, const MapData& map, float x, float y, float w, float h) {
    if (map.width <= 0 || map.height <= 0 || map.baseLayer.empty()) {
        r.drawRect(x, y, w, h, {26, 21, 18, 230});
        return;
    }
    const auto& layer0 = map.baseLayer;

    if (!minimapTex_ || cachedTilesPtr_ != layer0.data() || minimapW_ != map.width || minimapH_ != map.height) {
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

    if (minimapTex_) {
        r.drawTextureRegion(minimapTex_, minimapW_, minimapH_, 0, 0, minimapW_, minimapH_, x, y, w, h);
    }
}

} // namespace inotia3::android
