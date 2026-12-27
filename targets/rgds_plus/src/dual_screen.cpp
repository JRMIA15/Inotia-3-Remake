#include "dual_screen.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#ifdef __linux__
#include <drm/drm.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace inotia3 {

namespace {

SDL_Renderer* createRendererWithFallback(SDL_Window* win, bool wantVsync, bool& usedVsync) {
    usedVsync = false;
    if (wantVsync) {
        if (SDL_Renderer* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)) {
            usedVsync = true;
            return r;
        }
    }
    if (SDL_Renderer* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED)) {
        return r;
    }
    return SDL_CreateRenderer(win, -1, 0);
}

void buildScaleLut(int dstW, int dstH, int srcW, int srcH, std::vector<int>& outX, std::vector<int>& outY) {
    outX.resize(static_cast<size_t>(std::max(0, dstW)));
    outY.resize(static_cast<size_t>(std::max(0, dstH)));
    for (int x = 0; x < dstW; ++x) outX[static_cast<size_t>(x)] = (x * srcW) / std::max(1, dstW);
    for (int y = 0; y < dstH; ++y) outY[static_cast<size_t>(y)] = (y * srcH) / std::max(1, dstH);
}

void buildBilinearLut(int dstW, int dstH, int srcW, int srcH,
                      std::vector<int>& x0, std::vector<int>& x1, std::vector<int>& wx,
                      std::vector<int>& y0, std::vector<int>& y1, std::vector<int>& wy) {
    auto fillAxis = [](int dst, int src, std::vector<int>& i0, std::vector<int>& i1, std::vector<int>& w) {
        const size_t n = static_cast<size_t>(std::max(0, dst));
        i0.resize(n); i1.resize(n); w.resize(n);
        for (int i = 0; i < dst; ++i) {
            float pos = ((static_cast<float>(i) + 0.5f) * static_cast<float>(src)) / static_cast<float>(std::max(1, dst)) - 0.5f;
            pos = std::clamp(pos, 0.0f, static_cast<float>(std::max(0, src - 1)));
            int a = static_cast<int>(std::floor(pos));
            int b = std::min(src - 1, a + 1);
            int frac = std::clamp(static_cast<int>(std::lround((pos - static_cast<float>(a)) * 256.0f)), 0, 256);
            i0[static_cast<size_t>(i)] = a;
            i1[static_cast<size_t>(i)] = b;
            w[static_cast<size_t>(i)] = frac;
        }
    };
    fillAxis(dstW, srcW, x0, x1, wx);
    fillAxis(dstH, srcH, y0, y1, wy);
}

void blitRgbaBilinearToXrgb(const uint8_t* rgba, int srcW,
                            uint8_t* dstBase, uint32_t dstPitch, int dstW, int dstH,
                            int dstX, int dstY,
                            const std::vector<int>& x0, const std::vector<int>& x1, const std::vector<int>& wx,
                            const std::vector<int>& y0, const std::vector<int>& y1, const std::vector<int>& wy) {
    if (!rgba || !dstBase || x0.empty() || y0.empty()) return;
    const int copyW = std::min(2048, std::min(static_cast<int>(x0.size()), std::max(0, dstW - dstX)));
    const int copyH = std::min(static_cast<int>(y0.size()), std::max(0, dstH - dstY));
    if (dstX < 0 || dstY < 0 || copyW <= 0 || copyH <= 0) return;

    uint32_t rowBuf[2048];
    const size_t rowBytes = static_cast<size_t>(copyW) * 4u;
    for (int dy = 0; dy < copyH; ++dy) {
        const size_t syi = static_cast<size_t>(dy);
        const uint8_t* r0 = rgba + static_cast<size_t>(y0[syi] * srcW) * 4u;
        const uint8_t* r1 = rgba + static_cast<size_t>(y1[syi] * srcW) * 4u;
        const int wy1 = wy[syi];
        const int wy0 = 256 - wy1;
        for (int dx = 0; dx < copyW; ++dx) {
            const size_t sxi = static_cast<size_t>(dx);
            const int ix0 = x0[sxi] * 4;
            const int ix1 = x1[sxi] * 4;
            const int wx1 = wx[sxi];
            const int wx0 = 256 - wx1;
            const int w00 = (wx0 * wy0) >> 8;
            const int w10 = (wx1 * wy0) >> 8;
            const int w01 = (wx0 * wy1) >> 8;
            const int w11 = 256 - w00 - w10 - w01;
            const uint32_t r = static_cast<uint32_t>(r0[ix0] * w00 + r0[ix1] * w10 + r1[ix0] * w01 + r1[ix1] * w11) >> 8;
            const uint32_t g = static_cast<uint32_t>(r0[ix0 + 1] * w00 + r0[ix1 + 1] * w10 + r1[ix0 + 1] * w01 + r1[ix1 + 1] * w11) >> 8;
            const uint32_t b = static_cast<uint32_t>(r0[ix0 + 2] * w00 + r0[ix1 + 2] * w10 + r1[ix0 + 2] * w01 + r1[ix1 + 2] * w11) >> 8;
            rowBuf[dx] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
        uint8_t* drow = dstBase + static_cast<size_t>(dstY + dy) * dstPitch + static_cast<size_t>(dstX) * 4u;
        std::memcpy(drow, rowBuf, rowBytes);
    }
}

inline void blitRgba2xSmoothToXrgb(const uint8_t* rgba, int srcW, int srcH,
                                   uint8_t* dstBase, uint32_t dstPitch, int dstW, int dstH,
                                   int dstX, int dstY) {
    if (!rgba || !dstBase || dstX < 0 || dstY < 0) return;
    const int outW = std::min(srcW * 2, dstW - dstX);
    const int outH = std::min(srcH * 2, dstH - dstY);
    if (outW <= 0 || outH <= 0) return;
    auto blend31 = [](uint32_t a, uint32_t b) -> uint32_t {
        return (a * 3u + b + 2u) >> 2;
    };
    auto pack = [](uint32_t r, uint32_t g, uint32_t b) -> uint32_t {
        return 0xff000000u | (r << 16) | (g << 8) | b;
    };
    for (int sy = 0; sy < srcH && sy * 2 < outH; ++sy) {
        const int sy2 = std::min(srcH - 1, sy + 1);
        const uint8_t* r0 = rgba + static_cast<size_t>(sy * srcW) * 4u;
        const uint8_t* r1 = rgba + static_cast<size_t>(sy2 * srcW) * 4u;
        uint32_t* d0 = reinterpret_cast<uint32_t*>(dstBase + static_cast<size_t>(dstY + sy * 2) * dstPitch) + dstX;
        uint32_t* d1 = (sy * 2 + 1 < outH)
            ? (reinterpret_cast<uint32_t*>(dstBase + static_cast<size_t>(dstY + sy * 2 + 1) * dstPitch) + dstX)
            : nullptr;
        for (int sx = 0; sx < srcW && sx * 2 < outW; ++sx) {
            const int sx2 = std::min(srcW - 1, sx + 1);
            const uint8_t* p00 = r0 + sx * 4;
            const uint8_t* p10 = r0 + sx2 * 4;
            const uint8_t* p01 = r1 + sx * 4;
            const uint8_t* p11 = r1 + sx2 * 4;
            const uint32_t r_00 = p00[0], g_00 = p00[1], b_00 = p00[2];
            const uint32_t r_a = blend31(r_00, p10[0]), g_a = blend31(g_00, p10[1]), b_a = blend31(b_00, p10[2]);
            d0[sx * 2] = pack(r_00, g_00, b_00);
            if (sx * 2 + 1 < outW) d0[sx * 2 + 1] = pack(r_a, g_a, b_a);
            if (d1) {
                const uint32_t r_b = blend31(r_00, p01[0]), g_b = blend31(g_00, p01[1]), b_b = blend31(b_00, p01[2]);
                d1[sx * 2] = pack(r_b, g_b, b_b);
                if (sx * 2 + 1 < outW) {
                    const uint32_t r_c = (r_00 * 9u + p10[0] * 3u + p01[0] * 3u + p11[0] + 8u) >> 4;
                    const uint32_t g_c = (g_00 * 9u + p10[1] * 3u + p01[1] * 3u + p11[1] + 8u) >> 4;
                    const uint32_t b_c = (b_00 * 9u + p10[2] * 3u + p01[2] * 3u + p11[2] + 8u) >> 4;
                    d1[sx * 2 + 1] = pack(r_c, g_c, b_c);
                }
            }
        }
    }
}

inline void convertRgbaRowToXrgb(const uint8_t* srow, uint32_t* dst, int count) {
    int x = 0;
#if defined(__aarch64__)
    const uint8x16_t kOpaque = vdupq_n_u8(0xffu);
    for (; x + 16 <= count; x += 16) {
        uint8x16x4_t px = vld4q_u8(srow + static_cast<size_t>(x) * 4u);
        uint8x16x4_t out;
        out.val[0] = px.val[2]; // B
        out.val[1] = px.val[1]; // G
        out.val[2] = px.val[0]; // R
        out.val[3] = kOpaque;   // X (little-endian XRGB8888)
        vst4q_u8(reinterpret_cast<uint8_t*>(dst + x), out);
    }
#endif
    for (; x < count; ++x) {
        uint32_t p = 0;
        std::memcpy(&p, srow + static_cast<size_t>(x) * 4u, 4);
        dst[x] = 0xff000000u | ((p & 0xffu) << 16) | (p & 0xff00u) | ((p >> 16) & 0xffu);
    }
}

void blitRgba2xToXrgb(const uint8_t* rgba, int srcW, int srcH,
                      uint8_t* dstBase, uint32_t dstPitch, int dstW, int dstH,
                      int dstX, int dstY) {
    if (!rgba || !dstBase || dstX < 0 || dstY < 0 || srcW <= 0 || srcH <= 0 ||
        srcW > 1024 ||
        dstX + srcW * 2 > dstW || dstY + srcH * 2 > dstH) {
        return;
    }
    uint32_t srcXrgb[1024];
    uint32_t rowBuf[2048];
    const size_t rowBytes = static_cast<size_t>(srcW) * 8u;
    for (int sy = 0; sy < srcH; ++sy) {
        const uint8_t* srow = rgba + static_cast<size_t>(sy * srcW) * 4u;
        convertRgbaRowToXrgb(srow, srcXrgb, srcW);
        int sx = 0;
#if defined(__aarch64__)
        for (; sx + 4 <= srcW; sx += 4) {
            uint32x4_t v = vld1q_u32(srcXrgb + sx);
            vst1q_u32(rowBuf + sx * 2,     vzip1q_u32(v, v));
            vst1q_u32(rowBuf + sx * 2 + 4, vzip2q_u32(v, v));
        }
#endif
        for (; sx < srcW; ++sx) {
            const size_t di = static_cast<size_t>(sx) * 2u;
            uint32_t px = srcXrgb[sx];
            rowBuf[di] = px;
            rowBuf[di + 1u] = px;
        }
        uint8_t* d0 = dstBase + static_cast<size_t>(dstY + sy * 2) * dstPitch + static_cast<size_t>(dstX) * 4u;
        uint8_t* d1 = d0 + dstPitch;
        std::memcpy(d0, rowBuf, rowBytes);
        std::memcpy(d1, rowBuf, rowBytes);
    }
}

void drawCursorOverlayXrgb(uint8_t* dstBase, uint32_t pitch, int dstW, int dstH,
                           const GameViewportTransform& vp,
                           const TopCursorOverlay& ov) {
    if (!dstBase || !ov.active || dstW <= 0 || dstH <= 0) return;
    const SDL_Rect r = vp.gameBoxToViewportRect(ov.cx, ov.cy, ov.bw, ov.bh, 2.0f);
    const int rx = r.x;
    const int ry = r.y;
    const int rw = std::max(8, r.w);
    const int rh = std::max(8, r.h);

    const int clipX0 = std::max(0, vp.vpX);
    const int clipY0 = std::max(0, vp.vpY);
    const int clipX1 = std::min(dstW, vp.vpX + vp.vpW);
    const int clipY1 = std::min(dstH, vp.vpY + vp.vpH);

    auto fillRect = [&](int x, int y, int w, int h, uint32_t argb) {
        int x0 = std::max(clipX0, x);
        int y0 = std::max(clipY0, y);
        int x1 = std::min(clipX1, x + w);
        int y1 = std::min(clipY1, y + h);
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = reinterpret_cast<uint32_t*>(dstBase + static_cast<size_t>(py) * pitch);
            for (int px = x0; px < x1; ++px) row[px] = argb;
        }
    };

    const int sx = std::max(1, static_cast<int>(std::lround(vp.scaleX())));
    const int sy = std::max(1, static_cast<int>(std::lround(vp.scaleY())));
    const int t = std::max(2, std::min(sx, sy) * 2);
    const int arm = std::max(6, std::min(8 * std::min(sx, sy), std::min(rw, rh) / 3));
    constexpr uint32_t kOut = 0xff120d0au;
    constexpr uint32_t kGold = 0xffd6a23eu;
    constexpr uint32_t kHi = 0xffffe488u;

    fillRect(rx - 1, ry - 1, arm + 2, t + 2, kOut);
    fillRect(rx - 1, ry - 1, t + 2, arm + 2, kOut);
    fillRect(rx + rw - arm - 1, ry - 1, arm + 2, t + 2, kOut);
    fillRect(rx + rw - t - 1, ry - 1, t + 2, arm + 2, kOut);
    fillRect(rx - 1, ry + rh - t - 1, arm + 2, t + 2, kOut);
    fillRect(rx - 1, ry + rh - arm - 1, t + 2, arm + 2, kOut);
    fillRect(rx + rw - arm - 1, ry + rh - t - 1, arm + 2, t + 2, kOut);
    fillRect(rx + rw - t - 1, ry + rh - arm - 1, t + 2, arm + 2, kOut);

    fillRect(rx, ry, arm, t, kGold);
    fillRect(rx, ry, t, arm, kGold);
    fillRect(rx + rw - arm, ry, arm, t, kGold);
    fillRect(rx + rw - t, ry, t, arm, kGold);
    fillRect(rx, ry + rh - t, arm, t, kGold);
    fillRect(rx, ry + rh - arm, t, arm, kGold);
    fillRect(rx + rw - arm, ry + rh - t, arm, t, kGold);
    fillRect(rx + rw - t, ry + rh - arm, t, arm, kGold);

    fillRect(rx, ry, t, t, kHi);
    fillRect(rx + rw - t, ry, t, t, kHi);
    fillRect(rx, ry + rh - t, t, t, kHi);
    fillRect(rx + rw - t, ry + rh - t, t, t, kHi);

    const int py = ry + rh / 2;
    if (rx >= clipX0 + 7 * sx) {
        const int px = rx - 6 * sx;
        fillRect(px - 1, py - 4 * sy, 2 * sx + 2, 8 * sy + 2, kOut);
        fillRect(px + 2 * sx, py - 2 * sy, 2 * sx + 1, 4 * sy + 2, kOut);
        fillRect(px, py - 3 * sy, sx, 6 * sy, kHi);
        fillRect(px + sx, py - 2 * sy, sx, 4 * sy, kHi);
        fillRect(px + 2 * sx, py - sy, sx, 2 * sy, kHi);
    } else if (rx + rw <= clipX1 - 7 * sx) {
        const int px = rx + rw + 5 * sx;
        fillRect(px - sx - 1, py - 4 * sy, 2 * sx + 2, 8 * sy + 2, kOut);
        fillRect(px - 2 * sx - 1, py - 2 * sy, 2 * sx + 1, 4 * sy + 2, kOut);
        fillRect(px, py - 3 * sy, sx, 6 * sy, kHi);
        fillRect(px - sx, py - 2 * sy, sx, 4 * sy, kHi);
        fillRect(px - 2 * sx, py - sy, sx, 2 * sy, kHi);
    }
}

void paintRpgBezelXrgb(uint8_t* dstBase, uint32_t pitch, int w, int h,
                       int vpX, int vpY, int vpW, int vpH) {
    if (!dstBase || w <= 0 || h <= 0) return;
    auto fillRect = [&](int x, int y, int rw, int rh, uint32_t argb) {
        int x0 = std::max(0, x);
        int y0 = std::max(0, y);
        int x1 = std::min(w, x + rw);
        int y1 = std::min(h, y + rh);
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = reinterpret_cast<uint32_t*>(dstBase + static_cast<size_t>(py) * pitch);
            for (int px = x0; px < x1; ++px) row[px] = argb;
        }
    };
    auto drawRect = [&](int x, int y, int rw, int rh, uint32_t argb) {
        if (rw <= 0 || rh <= 0) return;
        fillRect(x, y, rw, 1, argb);
        fillRect(x, y + rh - 1, rw, 1, argb);
        fillRect(x, y, 1, rh, argb);
        fillRect(x + rw - 1, y, 1, rh, argb);
    };

    constexpr uint32_t kWalnut   = 0xff18120du; // #18120D matching HudBottom kColBg
    constexpr uint32_t kOak      = 0xff2a2018u; // #2A2018 matching HudBottom kColSurface
    constexpr uint32_t kDarkLine = 0xff4a3a28u;
    constexpr uint32_t kBronze   = 0xff9e8460u; // #9E8460 matching HudBottom kColBrass
    constexpr uint32_t kGold     = 0xffd6a23eu; // #D6A23E matching HudBottom kColGold
    constexpr uint32_t kGoldHi   = 0xffffe488u; // #FFE488 matching HudBottom kColGoldHi
    constexpr uint32_t kIron     = 0xff120d0au; // #120D0A matching HudBottom kColSocket

    fillRect(0, 0, w, h, kWalnut);

    // Subtle oak header/footer strips in the top/bottom margins
    if (vpY >= 16) {
        fillRect(6, 6, w - 12, vpY - 10, kOak);
        fillRect(6, vpY + vpH + 4, w - 12, h - (vpY + vpH + 10), kOak);
        int midX = w / 2;
        int topMidY = 6 + (vpY - 10) / 2;
        int botMidY = vpY + vpH + 4 + (h - (vpY + vpH + 10)) / 2;
        fillRect(24, topMidY, midX - 44, 1, kDarkLine);
        fillRect(midX + 20, topMidY, w - midX - 44, 1, kDarkLine);
        fillRect(24, botMidY, midX - 44, 1, kDarkLine);
        fillRect(midX + 20, botMidY, w - midX - 44, 1, kDarkLine);
        for (int cy : {topMidY, botMidY}) {
            fillRect(midX - 3, cy - 1, 7, 3, kGold);
            fillRect(midX - 1, cy - 3, 3, 7, kGold);
            fillRect(midX - 1, cy - 1, 3, 3, kGoldHi);
        }
    }

    // Outer Carnia Grimoire carved bronze + gold corner bracket frame (matches HudBottom)
    if (w >= 40 && h >= 40) {
        drawRect(3, 3, w - 6, h - 6, kBronze);
        drawRect(5, 5, w - 10, h - 10, kDarkLine);
        constexpr int kArm = 12;
        fillRect(3, 3, kArm, 2, kGold);        fillRect(3, 3, 2, kArm, kGold);
        fillRect(w - 3 - kArm, 3, kArm, 2, kGold); fillRect(w - 5, 3, 2, kArm, kGold);
        fillRect(3, h - 5, kArm, 2, kGold);   fillRect(3, h - 3 - kArm, 2, kArm, kGold);
        fillRect(w - 3 - kArm, h - 5, kArm, 2, kGold); fillRect(w - 5, h - 3 - kArm, 2, kArm, kGold);
        fillRect(3, 3, 2, 2, kGoldHi);
        fillRect(w - 5, 3, 2, 2, kGoldHi);
        fillRect(3, h - 5, 2, 2, kGoldHi);
        fillRect(w - 5, h - 5, 2, 2, kGoldHi);
    }

    // Slim 3px inner bevel frame hugging the game viewport
    if (vpX >= 3 && vpY >= 3) {
        drawRect(vpX - 3, vpY - 3, vpW + 6, vpH + 6, kBronze);
        drawRect(vpX - 2, vpY - 2, vpW + 4, vpH + 4, kGold);
        drawRect(vpX - 1, vpY - 1, vpW + 2, vpH + 2, kIron);
    }
}

void blitRgbaLutToXrgb(const uint8_t* rgba, int srcW,
                       uint8_t* dstBase, uint32_t dstPitch, int dstW, int dstH,
                       int dstX, int dstY,
                       const std::vector<int>& sxLut, const std::vector<int>& syLut) {
    if (!rgba || !dstBase || sxLut.empty() || syLut.empty()) return;
    const int copyW = std::min(2048, std::min(static_cast<int>(sxLut.size()), std::max(0, dstW - dstX)));
    const int copyH = std::min(static_cast<int>(syLut.size()), std::max(0, dstH - dstY));
    if (dstX < 0 || dstY < 0 || copyW <= 0 || copyH <= 0) return;

    int prevSy = -1;
    uint32_t srcXrgb[1024];
    uint32_t rowBuf[2048];
    const size_t rowBytes = static_cast<size_t>(copyW) * 4u;

    for (int dy = 0; dy < copyH; ++dy) {
        int sy = syLut[static_cast<size_t>(dy)];
        if (sy != prevSy) {
            const uint8_t* srow = rgba + static_cast<size_t>(sy * srcW) * 4u;
            if (srcW <= 1024) {
                convertRgbaRowToXrgb(srow, srcXrgb, srcW);
                for (int dx = 0; dx < copyW; ++dx) {
                    rowBuf[dx] = srcXrgb[sxLut[static_cast<size_t>(dx)]];
                }
            } else {
                for (int dx = 0; dx < copyW; ++dx) {
                    uint32_t p = 0;
                    std::memcpy(&p, srow + static_cast<size_t>(sxLut[static_cast<size_t>(dx)]) * 4u, 4);
                    rowBuf[dx] = 0xff000000u | ((p & 0xffu) << 16) | (p & 0xff00u) | ((p >> 16) & 0xffu);
                }
            }
            prevSy = sy;
        }
        uint8_t* drowBytes = dstBase + static_cast<size_t>(dstY + dy) * dstPitch + static_cast<size_t>(dstX) * 4u;
        std::memcpy(drowBytes, rowBuf, rowBytes);
    }
}

#ifdef __linux__
int drmIoctl(int fd, unsigned long req, void* arg) {
    int ret = 0;
    int tries = 0;
    do {
        ret = ioctl(fd, req, arg);
        if (ret == -1 && errno == EAGAIN && tries >= 4) {
            usleep(1000);
        }
    } while (ret == -1 && (errno == EINTR || errno == EAGAIN) && ++tries < 64);
    return ret;
}

std::string drmConnName(uint32_t type, uint32_t typeId) {
    const char* prefix = "CONN";
    switch (type) {
        case DRM_MODE_CONNECTOR_DSI: prefix = "DSI"; break;
        case DRM_MODE_CONNECTOR_HDMIA:
        case DRM_MODE_CONNECTOR_HDMIB: prefix = "HDMI-A"; break;
        case DRM_MODE_CONNECTOR_eDP: prefix = "eDP"; break;
        case DRM_MODE_CONNECTOR_LVDS: prefix = "LVDS"; break;
        case DRM_MODE_CONNECTOR_DPI: prefix = "DPI"; break;
        case DRM_MODE_CONNECTOR_VIRTUAL: prefix = "Virtual"; break;
        default: break;
    }
    return std::string(prefix) + "-" + std::to_string(typeId);
}

void setConnectorDpmsOn(int drmFd, uint32_t connectorId, const std::string& name) {
    drm_mode_get_connector gc{};
    gc.connector_id = connectorId;
    if (drmIoctl(drmFd, DRM_IOCTL_MODE_GETCONNECTOR, &gc) != 0 || gc.count_props == 0) return;

    std::vector<drm_mode_modeinfo> modes(std::max(1u, gc.count_modes));
    std::vector<uint32_t> props(gc.count_props);
    std::vector<uint64_t> propVals(gc.count_props);
    std::vector<uint32_t> encs(std::max(1u, gc.count_encoders));
    gc.modes_ptr = reinterpret_cast<uint64_t>(modes.data());
    gc.props_ptr = reinterpret_cast<uint64_t>(props.data());
    gc.prop_values_ptr = reinterpret_cast<uint64_t>(propVals.data());
    gc.encoders_ptr = reinterpret_cast<uint64_t>(encs.data());
    if (drmIoctl(drmFd, DRM_IOCTL_MODE_GETCONNECTOR, &gc) != 0) return;

    for (uint32_t i = 0; i < gc.count_props; ++i) {
        drm_mode_get_property gp{};
        gp.prop_id = props[i];
        if (drmIoctl(drmFd, DRM_IOCTL_MODE_GETPROPERTY, &gp) != 0) continue;
        if (std::strcmp(gp.name, "DPMS") == 0) {
            drm_mode_connector_set_property sp{};
            sp.connector_id = connectorId;
            sp.prop_id = props[i];
            sp.value = DRM_MODE_DPMS_ON;
            int rc = drmIoctl(drmFd, DRM_IOCTL_MODE_SETPROPERTY, &sp);
            std::cout << "[DualScreen] Connector " << name << " DPMS " << propVals[i]
                      << " -> ON (rc=" << rc << ")\n";
            break;
        }
    }
}

bool readSysfsInt(const std::string& path, int& out) {
    std::ifstream ifs(path);
    if (!ifs) return false;
    ifs >> out;
    return static_cast<bool>(ifs);
}

bool writeSysfsInt(const std::string& path, int val) {
    std::ofstream ofs(path);
    if (!ofs) return false;
    ofs << val << "\n";
    return static_cast<bool>(ofs);
}

bool createDumbPanelBuffers(int drmFd, uint32_t w, uint32_t h,
                            uint32_t& outHandle0, uint32_t& outFb0, uint32_t& outPitch0, uint64_t& outSize0, uint8_t*& outMap0,
                            uint32_t& outHandle1, uint32_t& outFb1, uint32_t& outPitch1, uint64_t& outSize1, uint8_t*& outMap1) {
    auto allocOne = [&](uint32_t& handle, uint32_t& fbId, uint32_t& pitch, uint64_t& size, uint8_t*& mapPtr) -> bool {
        drm_mode_create_dumb creq{};
        creq.width = w;
        creq.height = h;
        creq.bpp = 32;
        if (drmIoctl(drmFd, DRM_IOCTL_MODE_CREATE_DUMB, &creq) != 0) return false;
        handle = creq.handle;
        pitch = creq.pitch;
        size = creq.size;

        drm_mode_fb_cmd fb{};
        fb.width = w;
        fb.height = h;
        fb.pitch = pitch;
        fb.bpp = 32;
        fb.depth = 24;
        fb.handle = handle;
        if (drmIoctl(drmFd, DRM_IOCTL_MODE_ADDFB, &fb) != 0) return false;
        fbId = fb.fb_id;

        drm_mode_map_dumb mreq{};
        mreq.handle = handle;
        if (drmIoctl(drmFd, DRM_IOCTL_MODE_MAP_DUMB, &mreq) != 0) return false;
        void* p = mmap(nullptr, static_cast<size_t>(size), PROT_READ | PROT_WRITE, MAP_SHARED, drmFd, static_cast<off_t>(mreq.offset));
        if (p == MAP_FAILED) return false;
        mapPtr = static_cast<uint8_t*>(p);
        std::memset(mapPtr, 0, static_cast<size_t>(size));
        return true;
    };
    return allocOne(outHandle0, outFb0, outPitch0, outSize0, outMap0) &&
           allocOne(outHandle1, outFb1, outPitch1, outSize1, outMap1);
}
#endif

} // namespace

int GameViewportTransform::gameToDisplayX(float gx) const {
    return vpX + static_cast<int>(std::lround(gx * scaleX()));
}

int GameViewportTransform::gameToDisplayY(float gy) const {
    return vpY + static_cast<int>(std::lround(gy * scaleY()));
}

SDL_Rect GameViewportTransform::gameBoxToViewportRect(float cx, float cy, float bw, float bh, float padGamePx) const {
    const float halfW = (bw > 0.0f ? bw : 40.0f) * 0.5f + padGamePx;
    const float halfH = (bh > 0.0f ? bh : 40.0f) * 0.5f + padGamePx;
    const float gx0 = std::clamp(cx - halfW, 0.0f, static_cast<float>(gameW));
    const float gx1 = std::clamp(cx + halfW, 0.0f, static_cast<float>(gameW));
    const float gy0 = std::clamp(cy - halfH, 0.0f, static_cast<float>(gameH));
    const float gy1 = std::clamp(cy + halfH, 0.0f, static_cast<float>(gameH));
    const int minDim = std::max(8, static_cast<int>(std::lround(std::min(scaleX(), scaleY()) * 4.0f)));
    const int maxX = vpX + vpW;
    const int maxY = vpY + vpH;
    int rx0 = std::clamp(gameToDisplayX(gx0), vpX, std::max(vpX, maxX - minDim));
    int rx1 = std::clamp(gameToDisplayX(gx1), std::min(maxX, rx0 + minDim), maxX);
    int ry0 = std::clamp(gameToDisplayY(gy0), vpY, std::max(vpY, maxY - minDim));
    int ry1 = std::clamp(gameToDisplayY(gy1), std::min(maxY, ry0 + minDim), maxY);
    return SDL_Rect{rx0, ry0, std::max(1, rx1 - rx0), std::max(1, ry1 - ry0)};
}

void GameViewportTransform::displayToGame(int dx, int dy, int& outGx, int& outGy) const {
    outGx = std::clamp((dx - vpX) * gameW / std::max(1, vpW), 0, gameW - 1);
    outGy = std::clamp((dy - vpY) * gameH / std::max(1, vpH), 0, gameH - 1);
}

DualScreen::~DualScreen() {
    shutdown();
}

#ifdef __linux__
void DualScreen::enableAllBacklights() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base("/sys/class/backlight");
    if (!fs::exists(base, ec)) return;

    struct NodeInfo {
        std::string dir;
        std::string name;
        int origPower = 0;
        int origBright = 0;
        int maxBright = 255;
        bool hasPower = false;
        bool hasBright = false;
    };
    std::vector<NodeInfo> nodes;
    int activeRefBright = 0;

    for (const auto& entry : fs::directory_iterator(base, ec)) {
        NodeInfo n;
        n.dir = entry.path().string();
        n.name = entry.path().filename().string();
        n.hasPower = readSysfsInt(n.dir + "/bl_power", n.origPower);
        n.hasBright = readSysfsInt(n.dir + "/brightness", n.origBright);
        readSysfsInt(n.dir + "/max_brightness", n.maxBright);
        if (n.hasBright && n.origBright > activeRefBright) {
            activeRefBright = n.origBright;
        }
        nodes.push_back(std::move(n));
    }

    savedBacklights_.clear();
    for (const auto& n : nodes) {
        SavedBacklight sb;
        sb.dir = n.dir;
        sb.origPower = n.origPower;
        sb.origBrightness = n.origBright;
        sb.hasPower = n.hasPower;
        sb.hasBrightness = n.hasBright;
        savedBacklights_.push_back(sb);

        int newPower = n.origPower;
        bool pOk = true;
        if (n.hasPower && n.origPower != 0) {
            pOk = writeSysfsInt(n.dir + "/bl_power", 0);
            if (pOk) newPower = 0;
        }

        int newBright = n.origBright;
        bool bOk = true;
        if (n.hasBright && n.origBright <= 0) {
            int fallback = std::max(1, (n.maxBright * 70) / 100);
            int target = std::clamp(activeRefBright > 0 ? activeRefBright : fallback, 1, std::max(1, n.maxBright));
            bOk = writeSysfsInt(n.dir + "/brightness", target);
            if (bOk) newBright = target;
        }

        std::cout << "[DualScreen] Backlight " << n.name
                  << ": bl_power=" << n.origPower << "->" << newPower << (pOk ? "" : "(err)")
                  << " brightness=" << n.origBright << "->" << newBright << "/" << n.maxBright
                  << (bOk ? "\n" : "(err)\n");
    }
}

void DualScreen::restoreBacklights() {
    for (const auto& sb : savedBacklights_) {
        if (sb.hasBrightness) writeSysfsInt(sb.dir + "/brightness", sb.origBrightness);
        if (sb.hasPower) writeSysfsInt(sb.dir + "/bl_power", sb.origPower);
    }
    savedBacklights_.clear();
}

void DualScreen::ensureBacklightsAwake(bool force) {
    if (!drmDual_ || savedBacklights_.empty()) return;
    int refBright = 0;
    bool anyDark = force;
    struct PanelCheck {
        const SavedBacklight* sb = nullptr;
        int curPower = 0;
        int curBright = 0;
        int maxBright = 255;
    };
    std::vector<PanelCheck> checks;
    checks.reserve(savedBacklights_.size());

    for (const auto& sb : savedBacklights_) {
        PanelCheck pc;
        pc.sb = &sb;
        if (sb.hasPower) readSysfsInt(sb.dir + "/bl_power", pc.curPower);
        if (sb.hasBrightness) readSysfsInt(sb.dir + "/brightness", pc.curBright);
        readSysfsInt(sb.dir + "/max_brightness", pc.maxBright);
        if (pc.curBright > refBright) refBright = pc.curBright;
        if ((sb.hasPower && pc.curPower != 0) || (sb.hasBrightness && pc.curBright <= 0)) {
            anyDark = true;
        }
        checks.push_back(pc);
    }

    if (!anyDark) return;
    for (const auto& pc : checks) {
        if (pc.sb->hasPower && pc.curPower != 0) {
            writeSysfsInt(pc.sb->dir + "/bl_power", 0);
        }
        if (pc.sb->hasBrightness && pc.curBright <= 0) {
            int fallback = std::max(1, (pc.maxBright * 70) / 100);
            int target = refBright > 0 ? refBright
                       : (pc.sb->origBrightness > 0 ? pc.sb->origBrightness : fallback);
            target = std::clamp(target, 1, std::max(1, pc.maxBright));
            writeSysfsInt(pc.sb->dir + "/brightness", target);
        }
    }
    if (force && drmFd_ >= 0) {
        if (topPanel_.connectorId != 0) setConnectorDpmsOn(drmFd_, topPanel_.connectorId, topPanel_.name);
        if (botPanel_.connectorId != 0) setConnectorDpmsOn(drmFd_, botPanel_.connectorId, botPanel_.name);
    }
}

void DualScreen::destroyDrmPanel(DrmPanel& panel) {
    if (drmFd_ >= 0 && panel.hasSavedCrtc && panel.connectorId != 0) {
        if (panel.savedCrtc.mode_valid) {
            drm_mode_crtc restore = panel.savedCrtc;
            uint32_t cid = panel.connectorId;
            restore.set_connectors_ptr = reinterpret_cast<uint64_t>(&cid);
            restore.count_connectors = 1;
            drmIoctl(drmFd_, DRM_IOCTL_MODE_SETCRTC, &restore);
        }
        panel.hasSavedCrtc = false;
    }
    for (int i = 0; i < 2; ++i) {
        DrmDumbBuffer& b = panel.bufs[i];
        if (b.map && b.size > 0) {
            munmap(b.map, static_cast<size_t>(b.size));
            b.map = nullptr;
        }
        if (drmFd_ >= 0 && b.fbId != 0) {
            uint32_t fb = b.fbId;
            drmIoctl(drmFd_, DRM_IOCTL_MODE_RMFB, &fb);
            b.fbId = 0;
        }
        if (drmFd_ >= 0 && b.handle != 0) {
            drm_mode_destroy_dumb dreq{};
            dreq.handle = b.handle;
            drmIoctl(drmFd_, DRM_IOCTL_MODE_DESTROY_DUMB, &dreq);
            b.handle = 0;
        }
    }
    panel = DrmPanel{};
}

void DualScreen::drainDrmFlipEvents(int timeoutMs) {
    if (drmFd_ < 0) return;
    struct pollfd pfd{drmFd_, POLLIN, 0};
    if (poll(&pfd, 1, timeoutMs) <= 0 || !(pfd.revents & POLLIN)) return;

    alignas(8) uint8_t evBuf[1024];
    ssize_t n = read(drmFd_, evBuf, sizeof(evBuf));
    if (n <= 0) return;

    ssize_t off = 0;
    while (off + static_cast<ssize_t>(sizeof(drm_event)) <= n) {
        drm_event ev{};
        std::memcpy(&ev, evBuf + off, sizeof(ev));
        if (ev.length == 0 || off + static_cast<ssize_t>(ev.length) > n) break;
        if (ev.type == DRM_EVENT_FLIP_COMPLETE && ev.length >= sizeof(drm_event_vblank)) {
            drm_event_vblank vb{};
            std::memcpy(&vb, evBuf + off, sizeof(vb));
            if (vb.user_data == 1u) topPanel_.flipPending = false;
            else if (vb.user_data == 2u) botPanel_.flipPending = false;
        }
        off += static_cast<ssize_t>(ev.length);
    }
}

bool DualScreen::waitPanelFlip(DrmPanel& panel, int maxWaitMs) {
    if (drmFd_ < 0 || !panel.flipPending) return true;
    const uint32_t startMs = SDL_GetTicks();
    while (panel.flipPending) {
        const uint32_t elapsed = SDL_GetTicks() - startMs;
        if (elapsed >= static_cast<uint32_t>(std::max(0, maxWaitMs))) break;
        const int remain = std::min(4, maxWaitMs - static_cast<int>(elapsed));
        drainDrmFlipEvents(remain > 0 ? remain : 1);
    }
    return !panel.flipPending;
}

void DualScreen::flushPanelToDrm(DrmPanel& panel, SDL_Surface* surf, const uint8_t* directRgba, uint64_t tag,
                                 const TopCursorOverlay* cursorOverlay) {
    if (drmFd_ < 0) return;

    const int bi = panel.back;
    DrmDumbBuffer& db = panel.bufs[bi];
    if (!db.map || db.fbId == 0) return;

    if (directRgba != nullptr) {
        if (panel.bezelDirty[bi]) {
            if (topViewport_.vpX != 0 || topViewport_.vpY != 0 ||
                topViewport_.vpW != panel.w || topViewport_.vpH != panel.h) {
                paintRpgBezelXrgb(db.map, db.pitch, panel.w, panel.h,
                                  topViewport_.vpX, topViewport_.vpY, topViewport_.vpW, topViewport_.vpH);
            }
            panel.bezelDirty[bi] = false;
        }
        if (topViewport_.vpW == gameW_ * 2 && topViewport_.vpH == gameH_ * 2) {
            if (scaleFilter_ == ScaleFilter::SoftSmooth) {
                blitRgba2xSmoothToXrgb(directRgba, gameW_, gameH_, db.map, db.pitch, panel.w, panel.h,
                                       topViewport_.vpX, topViewport_.vpY);
            } else {
                blitRgba2xToXrgb(directRgba, gameW_, gameH_, db.map, db.pitch, panel.w, panel.h,
                                 topViewport_.vpX, topViewport_.vpY);
            }
        } else if (scaleFilter_ == ScaleFilter::SoftSmooth && !topBilinX0_.empty()) {
            blitRgbaBilinearToXrgb(directRgba, gameW_, db.map, db.pitch, panel.w, panel.h,
                                   topViewport_.vpX, topViewport_.vpY, topBilinX0_, topBilinX1_, topBilinWx_,
                                   topBilinY0_, topBilinY1_, topBilinWy_);
        } else {
            blitRgbaLutToXrgb(directRgba, gameW_, db.map, db.pitch, panel.w, panel.h,
                              topViewport_.vpX, topViewport_.vpY, topSrcX_, topSrcY_);
        }
        if (cursorOverlay && cursorOverlay->active) {
            drawCursorOverlayXrgb(db.map, db.pitch, panel.w, panel.h, topViewport_, *cursorOverlay);
        }
    } else if (surf && surf->pixels) {
        if (surf->w == panel.w && surf->h == panel.h) {
            if (static_cast<uint32_t>(surf->pitch) == db.pitch) {
                std::memcpy(db.map, surf->pixels, static_cast<size_t>(panel.h) * static_cast<size_t>(db.pitch));
            } else {
                const size_t rowBytes = static_cast<size_t>(panel.w) * 4u;
                const uint8_t* sp = static_cast<const uint8_t*>(surf->pixels);
                for (int y = 0; y < panel.h; ++y) {
                    std::memcpy(db.map + static_cast<size_t>(y) * db.pitch,
                                sp + static_cast<size_t>(y) * static_cast<size_t>(surf->pitch),
                                rowBytes);
                }
            }
        } else {
            const uint8_t* sp = static_cast<const uint8_t*>(surf->pixels);
            for (int dy = 0; dy < panel.h; ++dy) {
                int sy = (dy * surf->h) / panel.h;
                const uint32_t* srow = reinterpret_cast<const uint32_t*>(
                    sp + static_cast<size_t>(sy) * static_cast<size_t>(surf->pitch));
                uint32_t* drow = reinterpret_cast<uint32_t*>(db.map + static_cast<size_t>(dy) * db.pitch);
                for (int dx = 0; dx < panel.w; ++dx) {
                    drow[dx] = srow[(dx * surf->w) / panel.w];
                }
            }
        }
    } else {
        return;
    }

    drm_mode_crtc_page_flip flip{};
    flip.crtc_id = panel.crtcId;
    flip.fb_id = db.fbId;
    flip.flags = DRM_MODE_PAGE_FLIP_EVENT;
    flip.user_data = tag;
    if (drmIoctl(drmFd_, DRM_IOCTL_MODE_PAGE_FLIP, &flip) == 0) {
        if (!panel.firstFlipLogged) {
            panel.firstFlipLogged = true;
            std::cout << "[DualScreen] First flip " << panel.name << ": PAGE_FLIP ok\n";
        }
        panel.flipPending = true;
        panel.back ^= 1;
        return;
    }
    int flipErr = errno;
    if (flipErr == EBUSY) {
        // Wait for the active vblank flip instead of stalling on synchronous SETCRTC
        waitPanelFlip(panel, 20);
        if (drmIoctl(drmFd_, DRM_IOCTL_MODE_PAGE_FLIP, &flip) == 0) {
            panel.flipPending = true;
            panel.back ^= 1;
            return;
        }
        // Still busy: drop this frame cleanly so VOP2 never stalls the 60 FPS loop
        if (errno == EBUSY) return;
        flipErr = errno;
    }

    drm_mode_crtc crtc{};
    crtc.crtc_id = panel.crtcId;
    crtc.fb_id = db.fbId;
    crtc.set_connectors_ptr = reinterpret_cast<uint64_t>(&panel.connectorId);
    crtc.count_connectors = 1;
    crtc.mode_valid = 1;
    crtc.mode = panel.mode;
    int setRc = drmIoctl(drmFd_, DRM_IOCTL_MODE_SETCRTC, &crtc);
    drainDrmFlipEvents(0);
    panel.flipPending = false;
    if (!panel.firstFlipLogged) {
        panel.firstFlipLogged = true;
        std::cout << "[DualScreen] First flip " << panel.name << ": PAGE_FLIP failed (errno=" << flipErr
                  << "), SETCRTC rc=" << setRc << " errno=" << errno << "\n";
    }
    panel.back ^= 1;
}

bool DualScreen::initDrmDualScreen() {
    const char* cardPaths[] = {"/dev/dri/card0", "/dev/dri/card1"};
    for (const char* path : cardPaths) {
        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;

        drmIoctl(fd, DRM_IOCTL_SET_MASTER, nullptr);

        drm_mode_card_res res{};
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0 || res.count_connectors < 2 || res.count_crtcs < 2) {
            drmIoctl(fd, DRM_IOCTL_DROP_MASTER, nullptr);
            close(fd);
            continue;
        }

        std::vector<uint32_t> fbIds(res.count_fbs);
        std::vector<uint32_t> crtcIds(res.count_crtcs);
        std::vector<uint32_t> connIds(res.count_connectors);
        std::vector<uint32_t> encIds(res.count_encoders);
        res.fb_id_ptr = reinterpret_cast<uint64_t>(fbIds.data());
        res.crtc_id_ptr = reinterpret_cast<uint64_t>(crtcIds.data());
        res.connector_id_ptr = reinterpret_cast<uint64_t>(connIds.data());
        res.encoder_id_ptr = reinterpret_cast<uint64_t>(encIds.data());
        if (drmIoctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) {
            drmIoctl(fd, DRM_IOCTL_DROP_MASTER, nullptr);
            close(fd);
            continue;
        }

        struct ConnCandidate {
            std::string name;
            uint32_t connId = 0;
            uint32_t curCrtcId = 0;
            uint32_t possibleCrtcs = 0;
            drm_mode_modeinfo mode{};
        };
        std::vector<ConnCandidate> connected;

        for (uint32_t cid : connIds) {
            drm_mode_get_connector gc{};
            gc.connector_id = cid;
            if (drmIoctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &gc) != 0) continue;
            if (gc.connection != 1 || gc.count_modes <= 0) continue;

            std::vector<drm_mode_modeinfo> modes(gc.count_modes);
            std::vector<uint32_t> props(std::max(1u, gc.count_props));
            std::vector<uint64_t> propVals(std::max(1u, gc.count_props));
            std::vector<uint32_t> cEncs(std::max(1u, gc.count_encoders));
            gc.modes_ptr = reinterpret_cast<uint64_t>(modes.data());
            gc.props_ptr = reinterpret_cast<uint64_t>(props.data());
            gc.prop_values_ptr = reinterpret_cast<uint64_t>(propVals.data());
            gc.encoders_ptr = reinterpret_cast<uint64_t>(cEncs.data());
            if (drmIoctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &gc) != 0) continue;

            ConnCandidate cand;
            cand.name = drmConnName(gc.connector_type, gc.connector_type_id);
            cand.connId = cid;
            cand.mode = modes[0];
            for (const auto& m : modes) {
                if (m.type & DRM_MODE_TYPE_PREFERRED) {
                    cand.mode = m;
                    break;
                }
            }
            if (gc.encoder_id != 0) {
                drm_mode_get_encoder enc{};
                enc.encoder_id = gc.encoder_id;
                if (drmIoctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0) {
                    cand.curCrtcId = enc.crtc_id;
                    cand.possibleCrtcs = enc.possible_crtcs;
                }
            }
            for (uint32_t i = 0; i < gc.count_encoders; ++i) {
                drm_mode_get_encoder enc{};
                enc.encoder_id = cEncs[i];
                if (drmIoctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0) {
                    cand.possibleCrtcs |= enc.possible_crtcs;
                }
            }
            connected.push_back(std::move(cand));
        }

        if (connected.size() < 2) {
            drmIoctl(fd, DRM_IOCTL_DROP_MASTER, nullptr);
            close(fd);
            continue;
        }

        const char* envTop = std::getenv("BANANA_TOP");
        std::string desiredTop = (envTop && envTop[0] != '\0') ? envTop : "DSI-2";
        int topIdx = -1;
        for (size_t i = 0; i < connected.size(); ++i) {
            if (connected[i].name == desiredTop) {
                topIdx = static_cast<int>(i);
                break;
            }
        }
        if (topIdx < 0) topIdx = 1;
        int botIdx = (topIdx == 0) ? 1 : 0;

        auto assignCrtc = [&](const ConnCandidate& c, uint32_t excludeCrtc) -> uint32_t {
            if (c.curCrtcId != 0 && c.curCrtcId != excludeCrtc) return c.curCrtcId;
            for (size_t k = 0; k < crtcIds.size(); ++k) {
                if ((c.possibleCrtcs & (1u << k)) != 0 && crtcIds[k] != excludeCrtc) {
                    return crtcIds[k];
                }
            }
            return 0u;
        };

        uint32_t topCrtc = assignCrtc(connected[static_cast<size_t>(topIdx)], 0u);
        uint32_t botCrtc = assignCrtc(connected[static_cast<size_t>(botIdx)], topCrtc);
        if (topCrtc == 0u || botCrtc == 0u || topCrtc == botCrtc) {
            drmIoctl(fd, DRM_IOCTL_DROP_MASTER, nullptr);
            close(fd);
            continue;
        }

        drmFd_ = fd;
        auto setupPanel = [&](DrmPanel& panel, const ConnCandidate& c, uint32_t crtcId) -> bool {
            panel.name = c.name;
            panel.connectorId = c.connId;
            panel.crtcId = crtcId;
            panel.mode = c.mode;
            panel.w = c.mode.hdisplay;
            panel.h = c.mode.vdisplay;

            panel.savedCrtc.crtc_id = crtcId;
            if (drmIoctl(drmFd_, DRM_IOCTL_MODE_GETCRTC, &panel.savedCrtc) == 0) {
                panel.hasSavedCrtc = true;
            }
            if (!createDumbPanelBuffers(
                    drmFd_, static_cast<uint32_t>(panel.w), static_cast<uint32_t>(panel.h),
                    panel.bufs[0].handle, panel.bufs[0].fbId, panel.bufs[0].pitch, panel.bufs[0].size, panel.bufs[0].map,
                    panel.bufs[1].handle, panel.bufs[1].fbId, panel.bufs[1].pitch, panel.bufs[1].size, panel.bufs[1].map)) {
                return false;
            }
            drm_mode_crtc set{};
            set.crtc_id = panel.crtcId;
            set.fb_id = panel.bufs[0].fbId;
            set.set_connectors_ptr = reinterpret_cast<uint64_t>(&panel.connectorId);
            set.count_connectors = 1;
            set.mode_valid = 1;
            set.mode = panel.mode;
            if (drmIoctl(drmFd_, DRM_IOCTL_MODE_SETCRTC, &set) != 0) return false;
            setConnectorDpmsOn(drmFd_, panel.connectorId, panel.name);
            panel.back = 1;
            return true;
        };

        if (!setupPanel(topPanel_, connected[static_cast<size_t>(topIdx)], topCrtc) ||
            !setupPanel(botPanel_, connected[static_cast<size_t>(botIdx)], botCrtc)) {
            destroyDrmPanel(topPanel_);
            destroyDrmPanel(botPanel_);
            drmIoctl(drmFd_, DRM_IOCTL_DROP_MASTER, nullptr);
            close(drmFd_);
            drmFd_ = -1;
            continue;
        }

        // Wake any sysfs backlight disabled by single-screen PortMaster launcher
        enableAllBacklights();

        SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) != 0) {
            restoreBacklights();
            destroyDrmPanel(topPanel_);
            destroyDrmPanel(botPanel_);
            drmIoctl(drmFd_, DRM_IOCTL_DROP_MASTER, nullptr);
            close(drmFd_);
            drmFd_ = -1;
            return false;
        }

        topW_ = topPanel_.w;
        topH_ = topPanel_.h;
        botW_ = botPanel_.w;
        botH_ = botPanel_.h;

        botSurf_ = SDL_CreateRGBSurfaceWithFormat(0, kScreenW, kScreenH, 32, SDL_PIXELFORMAT_XRGB8888);
        if (botSurf_) bottomRenderer_ = SDL_CreateSoftwareRenderer(botSurf_);
        if (!botSurf_ || !bottomRenderer_) {
            destroyWindowsAndRenderers();
            return false;
        }
        SDL_SetRenderDrawColor(bottomRenderer_, 20, 17, 15, 255);
        SDL_RenderClear(bottomRenderer_);

        const char* aspEnv = std::getenv("INOTIA3_ASPECT");
        if (aspEnv && std::strcmp(aspEnv, "stretch") == 0) {
            viewportPreset_ = ViewportPreset::NativeFull;
        } else if (aspEnv && std::strcmp(aspEnv, "integer") == 0) {
            viewportPreset_ = ViewportPreset::Classic32;
        } else if (aspEnv && std::strcmp(aspEnv, "smooth") == 0) {
            viewportPreset_ = ViewportPreset::NativeFull;
            scaleFilter_ = ScaleFilter::SoftSmooth;
        } else {
            viewportPreset_ = ViewportPreset::NativeFull;
            scaleFilter_ = ScaleFilter::PixelCrisp;
        }
        recomputeTopViewport();

        drmDual_ = true;
        dualWindow_ = true;
        vsyncEnabled_ = true;
        std::cout << "[DualScreen] Mode: NATIVE DRM/KMS DUAL PANEL (" << path << ")"
                  << " Top=" << topPanel_.name << "(" << topW_ << "x" << topH_ << " vp=" << topViewport_.vpW << "x" << topViewport_.vpH << ")"
                  << " Bottom=" << botPanel_.name << "(" << botW_ << "x" << botH_ << ")\n";
        return true;
    }
    return false;
}
#endif

void DualScreen::destroyWindowsAndRenderers() {
    if (bottomRenderer_ && bottomRenderer_ != topRenderer_) {
        SDL_DestroyRenderer(bottomRenderer_);
    }
    if (topRenderer_) {
        SDL_DestroyRenderer(topRenderer_);
    }
    if (bottomWin_) {
        SDL_DestroyWindow(bottomWin_);
    }
    if (topWin_) {
        SDL_DestroyWindow(topWin_);
    }
    bottomRenderer_ = nullptr;
    topRenderer_ = nullptr;
    bottomWin_ = nullptr;
    topWin_ = nullptr;
    topWindowId_ = 0;
    bottomWindowId_ = 0;
    dualWindow_ = false;
    vsyncEnabled_ = false;

#ifdef __linux__
    if (botSurf_) {
        SDL_FreeSurface(botSurf_);
        botSurf_ = nullptr;
    }
    if (drmFd_ >= 0) {
        restoreBacklights();
        destroyDrmPanel(topPanel_);
        destroyDrmPanel(botPanel_);
        drmIoctl(drmFd_, DRM_IOCTL_DROP_MASTER, nullptr);
        close(drmFd_);
        drmFd_ = -1;
    }
    drmDual_ = false;
#endif
}

bool DualScreen::init(const char* title) {
#ifdef __linux__
    if (initDrmDualScreen()) {
        return true;
    }
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) != 0) {
        return false;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    const char* drv = SDL_GetCurrentVideoDriver();
    int numDisplays = SDL_GetNumVideoDisplays();
    std::cout << "[DualScreen] Video driver=" << (drv ? drv : "unknown")
              << " displays=" << numDisplays << "\n";

    std::cout << "[DualScreen] Mode: SINGLE DISPLAY FALLBACK (stacked 640x960)\n";
    dualWindow_ = false;
    drmDual_ = false;
    topW_ = kScreenW;
    topH_ = kScreenH;
    botW_ = kScreenW;
    botH_ = kScreenH;

    topWin_ = SDL_CreateWindow(title,
                               SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED,
                               640, 960,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!topWin_) {
        shutdown();
        return false;
    }
    bool singleVsync = false;
    topRenderer_ = createRendererWithFallback(topWin_, true, singleVsync);
    if (!topRenderer_) {
        shutdown();
        return false;
    }
    vsyncEnabled_ = singleVsync;
    bottomRenderer_ = topRenderer_;
    SDL_RenderSetLogicalSize(topRenderer_, kGameW, kGameH * 2);
    topWindowId_ = SDL_GetWindowID(topWin_);
    bottomWindowId_ = topWindowId_;
    return true;
}

void DualScreen::shutdown() {
    destroyWindowsAndRenderers();
    if (SDL_WasInit(0) != 0) {
        SDL_Quit();
    }
}

#ifndef __linux__
void DualScreen::ensureBacklightsAwake(bool) {}
#endif

#ifdef __linux__
void DualScreen::recomputeTopViewport() {
    const int panelW = swapped_ ? botW_ : topW_;
    const int panelH = swapped_ ? botH_ : topH_;
    int vpX = 0, vpY = 0, vpW = panelW, vpH = panelH;
    if (viewportPreset_ == ViewportPreset::Classic32) {
        const int scale = std::max(1, std::min(panelW / std::max(1, gameW_), panelH / std::max(1, gameH_)));
        vpW = gameW_ * scale;
        vpH = gameH_ * scale;
        vpX = (panelW - vpW) / 2;
        vpY = (panelH - vpH) / 2;
    } else if (gameW_ * 2 == panelW && gameH_ * 2 == panelH) {
        vpX = 0;
        vpY = 0;
        vpW = panelW;
        vpH = panelH;
    } else {
        vpX = 0;
        vpY = 0;
        vpW = panelW;
        vpH = panelH;
    }
    topViewport_ = GameViewportTransform{vpX, vpY, vpW, vpH, gameW_, gameH_};

    buildScaleLut(topViewport_.vpW, topViewport_.vpH, gameW_, gameH_, topSrcX_, topSrcY_);
    if (scaleFilter_ == ScaleFilter::SoftSmooth &&
        !(topViewport_.vpW == gameW_ * 2 && topViewport_.vpH == gameH_ * 2)) {
        buildBilinearLut(topViewport_.vpW, topViewport_.vpH, gameW_, gameH_,
                         topBilinX0_, topBilinX1_, topBilinWx_,
                         topBilinY0_, topBilinY1_, topBilinWy_);
    }

    topPanel_.bezelDirty[0] = topPanel_.bezelDirty[1] = true;
    botPanel_.bezelDirty[0] = botPanel_.bezelDirty[1] = true;
}
#endif

void DualScreen::setGameResolution(int w, int h) {
    gameW_ = std::max(320, w);
    gameH_ = std::max(240, h);
    topViewport_.gameW = gameW_;
    topViewport_.gameH = gameH_;
#ifdef __linux__
    if (drmDual_) {
        recomputeTopViewport();
    }
#endif
}

void DualScreen::setViewportPreset(ViewportPreset preset) {
    if (viewportPreset_ == preset) return;
    viewportPreset_ = preset;
#ifdef __linux__
    if (drmDual_) {
        recomputeTopViewport();
    }
#endif
}

void DualScreen::setScaleFilter(ScaleFilter filter) {
    if (scaleFilter_ == filter) return;
    scaleFilter_ = filter;
#ifdef __linux__
    if (drmDual_) {
        recomputeTopViewport();
    }
#endif
}

void DualScreen::setSwapped(bool swapped) {
    if (swapped_ == swapped) return;
#ifdef __linux__
    if (drmDual_) {
        // Wait for BOTH CRTCs to retire any pending flip before changing ownership
        waitPanelFlip(topPanel_, 32);
        waitPanelFlip(botPanel_, 32);
        swapped_ = swapped;
        topPanel_.bezelDirty[0] = topPanel_.bezelDirty[1] = true;
        botPanel_.bezelDirty[0] = botPanel_.bezelDirty[1] = true;
        recomputeTopViewport();
        return;
    }
#endif
    swapped_ = swapped;
}

void DualScreen::beginFrame(bool clearTop, bool clearBot) {
#ifdef __linux__
    if (drmDual_) {
        (void)clearTop;
        if (clearBot && bottomRenderer_) {
            SDL_RenderSetViewport(bottomRenderer_, nullptr);
            SDL_SetRenderDrawColor(bottomRenderer_, 20, 17, 15, 255);
            SDL_RenderClear(bottomRenderer_);
        }
        return;
    }
#endif
    (void)clearTop;
    (void)clearBot;
    SDL_RenderSetViewport(topRenderer_, nullptr);
    SDL_SetRenderDrawColor(topRenderer_, 18, 15, 13, 255);
    SDL_RenderClear(topRenderer_);
}

void DualScreen::presentTop(const uint8_t* directTopRgba,
                            const TopCursorOverlay* cursorOverlay) {
#ifdef __linux__
    if (drmDual_) {
        drainDrmFlipEvents(0);
        DrmPanel& p = swapped_ ? botPanel_ : topPanel_;
        waitPanelFlip(p, 20);
        if (p.flipPending) return;
        flushPanelToDrm(p, nullptr, directTopRgba, swapped_ ? 2u : 1u, cursorOverlay);
        return;
    }
#endif
    (void)directTopRgba;
    (void)cursorOverlay;
}

bool DualScreen::canPresentBottom() {
#ifdef __linux__
    if (drmDual_) {
        drainDrmFlipEvents(0);
        const DrmPanel& p = swapped_ ? topPanel_ : botPanel_;
        return !p.flipPending;
    }
#endif
    return true;
}

void DualScreen::presentBottom(bool waitIfBusy) {
#ifdef __linux__
    if (drmDual_) {
        drainDrmFlipEvents(0);
        DrmPanel& p = swapped_ ? topPanel_ : botPanel_;
        if (p.flipPending) {
            if (!waitIfBusy) return;
            waitPanelFlip(p, 24);
            if (p.flipPending) return;
        }
        flushPanelToDrm(p, botSurf_, nullptr, swapped_ ? 1u : 2u, nullptr);
        return;
    }
#endif
    (void)waitIfBusy;
}

void DualScreen::present(bool topDirty, bool botDirty, const uint8_t* directTopRgba,
                         const TopCursorOverlay* cursorOverlay) {
#ifdef __linux__
    if (drmDual_) {
        if (topDirty) presentTop(directTopRgba, cursorOverlay);
        if (botDirty) presentBottom();
        return;
    }
#endif
    (void)topDirty;
    (void)botDirty;
    (void)directTopRgba;
    (void)cursorOverlay;
    SDL_RenderPresent(topRenderer_);
}

bool DualScreen::mapBottomTouchToGame(int tx, int ty, int& outGx, int& outGy) const {
    if (drmDual_) {
        topViewport_.displayToGame(tx, ty, outGx, outGy);
        return true;
    }
    GameViewportTransform fallback{0, 0, kScreenW, kScreenH, gameW_, gameH_};
    fallback.displayToGame(tx, ty, outGx, outGy);
    return true;
}

bool DualScreen::mapToBottomScreen(uint32_t windowId, float normX, float normY, int& outX, int& outY) const {
    if (dualWindow_) {
        (void)windowId;
        outX = std::clamp(static_cast<int>(normX * kScreenW), 0, kScreenW - 1);
        outY = std::clamp(static_cast<int>(normY * kScreenH), 0, kScreenH - 1);
        return true;
    }
    if (normY < 0.5f) return false;
    outX = std::clamp(static_cast<int>(normX * kScreenW), 0, kScreenW - 1);
    outY = std::clamp(static_cast<int>((normY - 0.5f) * 2.0f * kScreenH), 0, kScreenH - 1);
    return true;
}

bool DualScreen::mapMouseToBottomScreen(uint32_t windowId, int winX, int winY, int& outX, int& outY) const {
    SDL_Window* w = dualWindow_ ? bottomWin_ : topWin_;
    if (!w || windowId != bottomWindowId_) return false;
    int ww = 1, wh = 1;
    SDL_GetWindowSize(w, &ww, &wh);
    return mapToBottomScreen(windowId,
                             static_cast<float>(winX) / std::max(1, ww),
                             static_cast<float>(winY) / std::max(1, wh),
                             outX, outY);
}

} // namespace inotia3
