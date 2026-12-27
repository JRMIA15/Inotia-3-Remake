#include "rgds_render2d.hpp"
#include "bitmap_font_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace inotia3::rgds {

RgdsRender2D::RgdsRender2D(int w, int h) {
    resize(w, h);
}

void RgdsRender2D::resize(int w, int h) {
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    fb_.assign(static_cast<size_t>(w_) * static_cast<size_t>(h_) * 4u, 255);
    clearClip();
}

void RgdsRender2D::clear(native::Color c) {
    uint32_t px = static_cast<uint32_t>(c.r) | (static_cast<uint32_t>(c.g) << 8) |
                  (static_cast<uint32_t>(c.b) << 16) | (static_cast<uint32_t>(c.a) << 24);
    std::fill_n(reinterpret_cast<uint32_t*>(fb_.data()), fb_.size() / 4u, px);
}

void RgdsRender2D::blendPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0 || x < clipX0_ || y < clipY0_ || x >= clipX1_ || y >= clipY1_) return;
    size_t off = static_cast<size_t>(y * w_ + x) * 4u;
    if (a == 255) {
        fb_[off] = r; fb_[off + 1] = g; fb_[off + 2] = b; fb_[off + 3] = 255;
        return;
    }
    uint32_t inv = 255u - a;
    fb_[off]     = static_cast<uint8_t>((r * a + fb_[off] * inv) / 255u);
    fb_[off + 1] = static_cast<uint8_t>((g * a + fb_[off + 1] * inv) / 255u);
    fb_[off + 2] = static_cast<uint8_t>((b * a + fb_[off + 2] * inv) / 255u);
    fb_[off + 3] = 255;
}

native::TextureHandle RgdsRender2D::createTexture(int w, int h, const uint8_t* rgba, bool) {
    if (w <= 0 || h <= 0 || !rgba) return 0;
    native::TextureHandle id = nextTex_++;
    Tex t;
    t.w = w; t.h = h;
    size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    t.rgba.assign(rgba, rgba + bytes);
    bool allOpaque = true;
    for (size_t i = 3; i < bytes; i += 4u) {
        if (t.rgba[i] != 255u) { allOpaque = false; break; }
    }
    t.opaque = allOpaque;
    textures_[id] = std::move(t);
    return id;
}

void RgdsRender2D::destroyTexture(native::TextureHandle tex) {
    textures_.erase(tex);
}

void RgdsRender2D::drawTexture(native::TextureHandle tex, const native::Rect& src, const native::Rect& dst,
                               bool flipH, native::Color tint, bool additive) {
    auto it = textures_.find(tex);
    if (it == textures_.end() || dst.w <= 0 || dst.h <= 0 || src.w <= 0 || src.h <= 0) return;
    const Tex& t = it->second;
    const int dstX = static_cast<int>(std::floor(dst.x));
    const int dstY = static_cast<int>(std::floor(dst.y));
    const int dstW = std::max(1, static_cast<int>(dst.w));
    const int dstH = std::max(1, static_cast<int>(dst.h));
    const int srcX = static_cast<int>(src.x);
    const int srcY = static_cast<int>(src.y);
    const int srcW = std::max(1, static_cast<int>(src.w));
    const int srcH = std::max(1, static_cast<int>(src.h));

    const int x0 = std::max(clipX0_, dstX);
    const int y0 = std::max(clipY0_, dstY);
    const int x1 = std::min(clipX1_, dstX + dstW);
    const int y1 = std::min(clipY1_, dstY + dstH);
    if (x0 >= x1 || y0 >= y1) return;

    const bool whiteTint = (tint.r == 255 && tint.g == 255 && tint.b == 255 && tint.a == 255);

    // Fast Path A: 1:1 unscaled, unflipped, untinted integer blit (baked map & sprites)
    if (!flipH && !additive && whiteTint && srcW == dstW && srcH == dstH) {
        const int offX = srcX - dstX;
        const int offY = srcY - dstY;
        const int rx0 = std::max(x0, -offX);
        const int rx1 = std::min(x1, t.w - offX);
        if (rx0 >= rx1) return;
        const size_t copyBytes = static_cast<size_t>(rx1 - rx0) * 4u;
        for (int y = y0; y < y1; ++y) {
            const int sy = y + offY;
            if (sy < 0 || sy >= t.h) continue;
            const uint8_t* srcRow = &t.rgba[static_cast<size_t>(sy) * t.w * 4u];
            uint8_t* dstRow = &fb_[static_cast<size_t>(y) * w_ * 4u];
            if (t.opaque) {
                std::memcpy(dstRow + static_cast<size_t>(rx0) * 4u,
                            srcRow + static_cast<size_t>(rx0 + offX) * 4u,
                            copyBytes);
                continue;
            }
            for (int x = rx0; x < rx1; ++x) {
                const int sx = x + offX;
                const uint8_t* sp = srcRow + static_cast<size_t>(sx) * 4u;
                const uint8_t sa = sp[3];
                if (sa == 0) continue;
                uint8_t* dp = dstRow + static_cast<size_t>(x) * 4u;
                if (sa == 255) {
                    std::memcpy(dp, sp, 4);
                } else {
                    const uint32_t inv = 255u - sa;
                    dp[0] = static_cast<uint8_t>((sp[0] * sa + dp[0] * inv) / 255u);
                    dp[1] = static_cast<uint8_t>((sp[1] * sa + dp[1] * inv) / 255u);
                    dp[2] = static_cast<uint8_t>((sp[2] * sa + dp[2] * inv) / 255u);
                    dp[3] = 255u;
                }
            }
        }
        return;
    }

    // Fast Path B: 16.16 fixed-point scaled blit with sub-pixel source precision
    const int32_t srcXFixed = static_cast<int32_t>(std::lround(src.x * 65536.0f));
    const int32_t srcYFixed = static_cast<int32_t>(std::lround(src.y * 65536.0f));
    const int32_t du = static_cast<int32_t>(std::lround((src.w * 65536.0f) / static_cast<float>(dstW)));
    const int32_t dv = static_cast<int32_t>(std::lround((src.h * 65536.0f) / static_cast<float>(dstH)));
    int32_t vFixed = (y0 - dstY) * dv + srcYFixed;

    // Ultra-fast opaque scaled ground blit (scanline dedup cuts 37.5% work on 320x240 -> 512x384!)
    if (!flipH && !additive && whiteTint && t.opaque) {
        const int32_t uStart = srcXFixed + (x0 - dstX) * du;
        const int maxSy = t.h - 1;
        const int maxSx = t.w - 1;
        const size_t copyBytes = static_cast<size_t>(x1 - x0) * 4u;
        int prevSy = -1;
        const uint32_t* prevDstRow = nullptr;
        for (int y = y0; y < y1; ++y, vFixed += dv) {
            int sy = vFixed >> 16;
            if (sy < 0) sy = 0; else if (sy > maxSy) sy = maxSy;
            uint32_t* dstRow32 = reinterpret_cast<uint32_t*>(&fb_[static_cast<size_t>(y) * w_ * 4u]);
            if (sy == prevSy && prevDstRow != nullptr) {
                std::memcpy(dstRow32 + x0, prevDstRow + x0, copyBytes);
                continue;
            }
            const uint32_t* srcRow32 = reinterpret_cast<const uint32_t*>(&t.rgba[static_cast<size_t>(sy) * t.w * 4u]);
            int32_t uFixed = uStart;
            if (du == 32768 && (uStart & 0xFFFF) == 0 && uStart >= 0 && (uStart + (x1 - x0) * du) < (t.w << 16)) {
                // Exact 2x horizontal zoom fast loop
                int x = x0;
                for (; x + 1 < x1; x += 2, uFixed += 65536) {
                    const uint32_t px = srcRow32[uFixed >> 16];
                    dstRow32[x] = px;
                    dstRow32[x + 1] = px;
                }
                if (x < x1) dstRow32[x] = srcRow32[uFixed >> 16];
            } else {
                for (int x = x0; x < x1; ++x, uFixed += du) {
                    int sx = uFixed >> 16;
                    if (sx < 0) sx = 0; else if (sx > maxSx) sx = maxSx;
                    dstRow32[x] = srcRow32[sx];
                }
            }
            prevSy = sy;
            prevDstRow = dstRow32;
        }
        return;
    }

    // Ultra-fast unflipped untinted non-additive path (eliminates blendPixel/clamp overhead on ground layer)
    if (!flipH && !additive && whiteTint) {
        const int32_t uStart = srcXFixed + (x0 - dstX) * du;
        const int maxSy = t.h - 1;
        const int maxSx = t.w - 1;
        for (int y = y0; y < y1; ++y, vFixed += dv) {
            int sy = vFixed >> 16;
            if (sy < 0) sy = 0; else if (sy > maxSy) sy = maxSy;
            const uint32_t* srcRow32 = reinterpret_cast<const uint32_t*>(&t.rgba[static_cast<size_t>(sy) * t.w * 4u]);
            uint32_t* dstRow32 = reinterpret_cast<uint32_t*>(&fb_[static_cast<size_t>(y) * w_ * 4u]);
            int32_t uFixed = uStart;
            for (int x = x0; x < x1; ++x, uFixed += du) {
                int sx = uFixed >> 16;
                if (sx < 0) sx = 0; else if (sx > maxSx) sx = maxSx;
                const uint32_t px = srcRow32[sx];
                const uint32_t sa = px >> 24;
                if (sa == 0u) continue;
                if (sa == 255u) {
                    dstRow32[x] = px;
                } else {
                    const uint8_t* sp = reinterpret_cast<const uint8_t*>(&px);
                    uint8_t* dp = reinterpret_cast<uint8_t*>(&dstRow32[x]);
                    const uint32_t inv = 255u - sa;
                    dp[0] = static_cast<uint8_t>((sp[0] * sa + dp[0] * inv) / 255u);
                    dp[1] = static_cast<uint8_t>((sp[1] * sa + dp[1] * inv) / 255u);
                    dp[2] = static_cast<uint8_t>((sp[2] * sa + dp[2] * inv) / 255u);
                    dp[3] = 255u;
                }
            }
        }
        return;
    }

    const int minSx = std::clamp(static_cast<int>(std::floor(src.x)), 0, t.w - 1);
    const int maxSx = std::clamp(static_cast<int>(std::ceil(src.x + src.w)) - 1, minSx, t.w - 1);
    const int32_t uStep = flipH ? -du : du;
    const int32_t uStartBase = flipH
        ? (static_cast<int32_t>(std::lround((src.x + src.w) * 65536.0f)) - du - (x0 - dstX) * du)
        : (srcXFixed + (x0 - dstX) * du);
    for (int y = y0; y < y1; ++y, vFixed += dv) {
        const int sy = std::clamp(vFixed >> 16, 0, t.h - 1);
        const uint8_t* srcRow = &t.rgba[static_cast<size_t>(sy) * t.w * 4u];
        int32_t uFixed = uStartBase;
        for (int x = x0; x < x1; ++x, uFixed += uStep) {
            const int sx = std::clamp(uFixed >> 16, minSx, maxSx);
            const uint8_t* sp = srcRow + static_cast<size_t>(sx) * 4u;
            if (sp[3] == 0) continue;
            uint8_t r = whiteTint ? sp[0] : static_cast<uint8_t>((sp[0] * tint.r) / 255u);
            uint8_t g = whiteTint ? sp[1] : static_cast<uint8_t>((sp[1] * tint.g) / 255u);
            uint8_t b = whiteTint ? sp[2] : static_cast<uint8_t>((sp[2] * tint.b) / 255u);
            uint8_t a = whiteTint ? sp[3] : static_cast<uint8_t>((sp[3] * tint.a) / 255u);
            if (additive) {
                if (a == 0) continue;
                size_t off = static_cast<size_t>(y * w_ + x) * 4u;
                fb_[off]     = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off] + (r * a) / 255u));
                fb_[off + 1] = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off + 1] + (g * a) / 255u));
                fb_[off + 2] = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off + 2] + (b * a) / 255u));
                fb_[off + 3] = 255u;
            } else {
                blendPixel(x, y, r, g, b, a);
            }
        }
    }
}

void RgdsRender2D::drawTextureRotated(native::TextureHandle tex, const native::Rect& src,
                                      float cx, float cy, float dstW, float dstH,
                                      float angleRad, native::Color tint, bool additive) {
    auto it = textures_.find(tex);
    if (it == textures_.end() || dstW <= 0.0f || dstH <= 0.0f || src.w <= 0.0f || src.h <= 0.0f) return;
    const Tex& t = it->second;
    const float ca = std::cos(angleRad);
    const float sa = std::sin(angleRad);
    const float hw = dstW * 0.5f;
    const float hh = dstH * 0.5f;
    const float bx = std::abs(ca) * hw + std::abs(sa) * hh + 1.0f;
    const float by = std::abs(sa) * hw + std::abs(ca) * hh + 1.0f;
    const int x0 = std::max(clipX0_, static_cast<int>(std::floor(cx - bx)));
    const int y0 = std::max(clipY0_, static_cast<int>(std::floor(cy - by)));
    const int x1 = std::min(clipX1_, static_cast<int>(std::ceil(cx + bx)));
    const int y1 = std::min(clipY1_, static_cast<int>(std::ceil(cy + by)));
    if (x0 >= x1 || y0 >= y1) return;

    const float invSx = src.w / dstW;
    const float invSy = src.h / dstH;
    const float srcCx = src.x + src.w * 0.5f;
    const float srcCy = src.y + src.h * 0.5f;
    const int sxMin = std::max(0, static_cast<int>(std::floor(src.x)));
    const int syMin = std::max(0, static_cast<int>(std::floor(src.y)));
    const int sxMax = std::min(t.w, static_cast<int>(std::ceil(src.x + src.w)));
    const int syMax = std::min(t.h, static_cast<int>(std::ceil(src.y + src.h)));
    const bool whiteTint = (tint.r == 255 && tint.g == 255 && tint.b == 255 && tint.a == 255);

    for (int y = y0; y < y1; ++y) {
        const float dy = (static_cast<float>(y) + 0.5f) - cy;
        for (int x = x0; x < x1; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - cx;
            const float lx = dx * ca + dy * sa;
            const float ly = -dx * sa + dy * ca;
            const int sx = static_cast<int>(std::floor(srcCx + lx * invSx));
            const int sy = static_cast<int>(std::floor(srcCy + ly * invSy));
            if (sx < sxMin || sx >= sxMax || sy < syMin || sy >= syMax) continue;
            const uint8_t* sp = &t.rgba[(static_cast<size_t>(sy) * t.w + sx) * 4u];
            if (sp[3] == 0) continue;
            const uint8_t r = whiteTint ? sp[0] : static_cast<uint8_t>((sp[0] * tint.r) / 255u);
            const uint8_t g = whiteTint ? sp[1] : static_cast<uint8_t>((sp[1] * tint.g) / 255u);
            const uint8_t b = whiteTint ? sp[2] : static_cast<uint8_t>((sp[2] * tint.b) / 255u);
            const uint8_t a = whiteTint ? sp[3] : static_cast<uint8_t>((sp[3] * tint.a) / 255u);
            if (additive) {
                if (a == 0) continue;
                const size_t off = (static_cast<size_t>(y) * w_ + x) * 4u;
                fb_[off]     = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off] + (r * a) / 255u));
                fb_[off + 1] = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off + 1] + (g * a) / 255u));
                fb_[off + 2] = static_cast<uint8_t>(std::min<uint32_t>(255u, fb_[off + 2] + (b * a) / 255u));
                fb_[off + 3] = 255u;
            } else {
                blendPixel(x, y, r, g, b, a);
            }
        }
    }
}

void RgdsRender2D::drawRect(const native::Rect& dst, native::Color c) {
    if (c.a == 0) return;
    int x0 = std::max(clipX0_, static_cast<int>(dst.x));
    int y0 = std::max(clipY0_, static_cast<int>(dst.y));
    int x1 = std::min(clipX1_, static_cast<int>(dst.x + dst.w));
    int y1 = std::min(clipY1_, static_cast<int>(dst.y + dst.h));
    if (x0 >= x1 || y0 >= y1) return;
    if (c.a == 255) {
        const uint32_t px = static_cast<uint32_t>(c.r) | (static_cast<uint32_t>(c.g) << 8) |
                            (static_cast<uint32_t>(c.b) << 16) | 0xFF000000u;
        const size_t count = static_cast<size_t>(x1 - x0);
        for (int y = y0; y < y1; ++y) {
            uint32_t* row = reinterpret_cast<uint32_t*>(&fb_[static_cast<size_t>(y * w_ + x0) * 4u]);
            std::fill_n(row, count, px);
        }
        return;
    }
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            blendPixel(x, y, c.r, c.g, c.b, c.a);
        }
    }
}

void RgdsRender2D::drawBorder(const native::Rect& dst, float t, native::Color c) {
    drawRect({dst.x, dst.y, dst.w, t}, c);
    drawRect({dst.x, dst.y + dst.h - t, dst.w, t}, c);
    drawRect({dst.x, dst.y, t, dst.h}, c);
    drawRect({dst.x + dst.w - t, dst.y, t, dst.h}, c);
}

void RgdsRender2D::drawText(float x, float y, int scale, const std::string& text, native::Color c) {
    if (text.empty() || scale <= 0) return;
    int cx = static_cast<int>(x);
    int cy = static_cast<int>(y);
    for (char ch : text) {
        const uint8_t* cols = glyphColumns5x8(ch);
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = cols[col];
            for (int row = 0; row < 8; ++row) {
                if ((bits >> row) & 1u) {
                    drawRect({static_cast<float>(cx + col * scale), static_cast<float>(cy + row * scale),
                              static_cast<float>(scale), static_cast<float>(scale)}, c);
                }
            }
        }
        cx += 6 * scale;
    }
}

void RgdsRender2D::setClip(const native::Rect& clip) {
    clipX0_ = std::max(0, static_cast<int>(clip.x));
    clipY0_ = std::max(0, static_cast<int>(clip.y));
    clipX1_ = std::min(w_, static_cast<int>(clip.x + clip.w));
    clipY1_ = std::min(h_, static_cast<int>(clip.y + clip.h));
}

void RgdsRender2D::clearClip() {
    clipX0_ = 0; clipY0_ = 0; clipX1_ = w_; clipY1_ = h_;
}

} // namespace inotia3::rgds
