#include "android_render2d.hpp"

#include <algorithm>

namespace inotia3::android {

native::TextureHandle AndroidRender2D::createTexture(int w, int h, const uint8_t* rgba, bool linearFilter) {
    if (w <= 0 || h <= 0 || !rgba) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    GLenum f = linearFilter ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    texDims_[tex] = {w, h};
    return tex;
}

void AndroidRender2D::destroyTexture(native::TextureHandle tex) {
    if (tex) {
        GLuint id = tex;
        glDeleteTextures(1, &id);
        texDims_.erase(tex);
    }
}

void AndroidRender2D::drawTexture(native::TextureHandle tex, const native::Rect& src, const native::Rect& dst,
                                  bool flipH, native::Color tint, bool additive) {
    auto it = texDims_.find(tex);
    if (it == texDims_.end()) return;
    int sx = flipH ? static_cast<int>(src.x + src.w) : static_cast<int>(src.x);
    int sw = flipH ? -static_cast<int>(src.w) : static_cast<int>(src.w);
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    r_.drawTextureRegion(tex, it->second.w, it->second.h,
                         sx, static_cast<int>(src.y), sw, static_cast<int>(src.h),
                         ox_ + dst.x * sx_, oy_ + dst.y * sy_, dst.w * sx_, dst.h * sy_,
                         {tint.r, tint.g, tint.b, tint.a});
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void AndroidRender2D::drawTextureRotated(native::TextureHandle tex, const native::Rect& src,
                                         float cx, float cy, float dstW, float dstH,
                                         float angleRad, native::Color tint, bool additive) {
    auto it = texDims_.find(tex);
    if (it == texDims_.end()) return;
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    r_.drawTextureRegionRotated(tex, it->second.w, it->second.h,
                                static_cast<int>(src.x), static_cast<int>(src.y),
                                static_cast<int>(src.w), static_cast<int>(src.h),
                                ox_ + cx * sx_, oy_ + cy * sy_, dstW * sx_, dstH * sy_,
                                angleRad, {tint.r, tint.g, tint.b, tint.a});
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void AndroidRender2D::drawRect(const native::Rect& dst, native::Color c) {
    r_.drawRect(ox_ + dst.x * sx_, oy_ + dst.y * sy_, dst.w * sx_, dst.h * sy_, {c.r, c.g, c.b, c.a});
}

void AndroidRender2D::drawBorder(const native::Rect& dst, float t, native::Color c) {
    r_.drawBorder(ox_ + dst.x * sx_, oy_ + dst.y * sy_, dst.w * sx_, dst.h * sy_, t * std::max(1.0f, sx_ * 0.5f),
                  {c.r, c.g, c.b, c.a});
}

void AndroidRender2D::drawText(float x, float y, int scale, const std::string& text, native::Color c) {
    const float sc = static_cast<float>(std::max(1, scale));
    r_.drawTextScaled(ox_ + x * sx_, oy_ + y * sy_, sc * sx_, sc * sy_, text, {c.r, c.g, c.b, c.a});
}

void AndroidRender2D::setClip(const native::Rect& clip) {
    r_.setScissor(static_cast<int>(ox_ + clip.x * sx_), static_cast<int>(oy_ + clip.y * sy_),
                  static_cast<int>(clip.w * sx_), static_cast<int>(clip.h * sy_));
}

void AndroidRender2D::clearClip() {
    r_.clearScissor();
}

} // namespace inotia3::android
