#pragma once

#include "platform_ifaces.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace inotia3::rgds {

/// Pure CPU RGBA8 framebuffer implementing IRender2D for RG DS Plus (512x384 -> NEON 2x 1024x768).
class RgdsRender2D final : public native::IRender2D {
public:
    RgdsRender2D(int w = 512, int h = 384);

    void resize(int w, int h);
    void clear(native::Color c = {20, 17, 15, 255});

    int width() const { return w_; }
    int height() const { return h_; }
    const uint8_t* rgbaData() const { return fb_.data(); }

    native::TextureHandle createTexture(int w, int h, const uint8_t* rgba, bool linearFilter = false) override;
    void destroyTexture(native::TextureHandle tex) override;
    void drawTexture(native::TextureHandle tex, const native::Rect& src, const native::Rect& dst,
                     bool flipH = false, native::Color tint = {255, 255, 255, 255},
                     bool additive = false) override;
    void drawTextureRotated(native::TextureHandle tex, const native::Rect& src,
                            float cx, float cy, float dstW, float dstH,
                            float angleRad, native::Color tint = {255, 255, 255, 255},
                            bool additive = false) override;
    void drawRect(const native::Rect& dst, native::Color c) override;
    void drawBorder(const native::Rect& dst, float thickness, native::Color c) override;
    void drawText(float x, float y, int scale, const std::string& text, native::Color c) override;
    void setClip(const native::Rect& clip) override;
    void clearClip() override;

private:
    struct Tex {
        int w = 0, h = 0;
        bool opaque = false;
        std::vector<uint8_t> rgba;
    };

    int w_ = 512;
    int h_ = 384;
    std::vector<uint8_t> fb_;
    native::TextureHandle nextTex_ = 1;
    std::unordered_map<native::TextureHandle, Tex> textures_;
    bool hasClip_ = false;
    int clipX0_ = 0, clipY0_ = 0, clipX1_ = 512, clipY1_ = 384;

    void blendPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
};

} // namespace inotia3::rgds
