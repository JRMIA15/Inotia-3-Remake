#pragma once

#include "gpu_2d_renderer.hpp"
#include "platform_ifaces.hpp"

#include <unordered_map>

namespace inotia3::android {

/// Implements IRender2D directly on OpenGL ES 2.0 for true widescreen 60 FPS Android rendering.
class AndroidRender2D final : public native::IRender2D {
public:
    explicit AndroidRender2D(Gpu2dRenderer& r) : r_(r) {}

    void setScale(float scaleX, float scaleY) { setTransform(0.0f, 0.0f, scaleX, scaleY); }
    void setTransform(float offsetX, float offsetY, float scaleX, float scaleY) {
        ox_ = offsetX; oy_ = offsetY; sx_ = scaleX; sy_ = scaleY;
    }
    void onContextLost() { texDims_.clear(); }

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
    struct Dim { int w = 1, h = 1; };
    Gpu2dRenderer& r_;
    float ox_ = 0.0f;
    float oy_ = 0.0f;
    float sx_ = 1.0f;
    float sy_ = 1.0f;
    std::unordered_map<native::TextureHandle, Dim> texDims_;
};

} // namespace inotia3::android
