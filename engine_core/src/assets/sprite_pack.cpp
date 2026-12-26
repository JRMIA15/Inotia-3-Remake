#include "sprite_pack.hpp"
#include "asset_formats.hpp"
#include "lzma_com2us.hpp"
#include "png_decoder.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace inotia3::native {

namespace {

inline uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

inline int16_t readI16(const uint8_t* p) {
    return static_cast<int16_t>(readU16(p));
}

inline uint32_t readU24(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16);
}

inline uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline void rgb565ToRgba(uint16_t px, uint8_t* out, bool transparentKey) {
    if (transparentKey && px == 0x2484u) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return;
    }
    uint32_t r = (px >> 11) & 0x1fu;
    uint32_t g = (px >> 5) & 0x3fu;
    uint32_t b = px & 0x1fu;
    out[0] = static_cast<uint8_t>((r << 3) | (r >> 2));
    out[1] = static_cast<uint8_t>((g << 2) | (g >> 4));
    out[2] = static_cast<uint8_t>((b << 3) | (b >> 2));
    out[3] = 255u;
}

bool loadPngImage(const std::string& resDir, const char* name, RgbaImage& out) {
    std::string path = resolveCaseInsensitivePath(resDir, name);
    return decodePngRgba(path, out.width, out.height, out.rgba);
}

} // namespace

bool RawSpritePack::load(const std::string& path) {
    if (!loadAssetFile(path, raw) || raw.size() < 16) {
        return false;
    }
    totalCount = readU32(raw.data());
    for (int i = 0; i < 6; ++i) {
        counts[i] = readU16(raw.data() + 4 + i * 2);
    }
    size_t tableBytes = static_cast<size_t>(totalCount + 1u) * 3u;
    if (16u + tableBytes > raw.size() || totalCount == 0 || totalCount > 200000u) {
        return false;
    }
    offsets.resize(totalCount + 1u);
    isLzma.resize(totalCount + 1u);
    for (uint32_t i = 0; i <= totalCount; ++i) {
        uint32_t entry = readU24(raw.data() + 16 + i * 3u);
        offsets[i] = entry & 0x7fffffu;
        isLzma[i] = (entry & 0x800000u) != 0;
    }

    // Parse sec[1] costume-slot indirection tables (used by composite frame parts with fl & 0x01)
    sec1Groups.clear();
    sec1Groups.resize(counts[1]);
    for (uint32_t g = 0; g < counts[1]; ++g) {
        std::vector<uint8_t> chunk;
        if (!extractChunk(static_cast<uint32_t>(counts[0]) + g, chunk) || chunk.empty()) continue;
        uint8_t vc = chunk[0];
        size_t pos = 1;
        sec1Groups[g].variants.reserve(vc);
        for (uint8_t v = 0; v < vc; ++v) {
            if (pos >= chunk.size()) break;
            uint8_t fc = chunk[pos++];
            std::vector<uint16_t> list;
            list.reserve(fc);
            for (uint8_t f = 0; f < fc && pos + 2u <= chunk.size(); ++f) {
                list.push_back(readU16(chunk.data() + pos));
                pos += 2u;
            }
            sec1Groups[g].variants.push_back(std::move(list));
        }
    }
    return true;
}

bool RawSpritePack::extractChunk(uint32_t index, std::vector<uint8_t>& out) const {
    if (index >= totalCount || offsets.size() <= index + 1u) return false;
    uint32_t start = offsets[index];
    uint32_t end = offsets[index + 1u];
    if (start > end || end > raw.size()) return false;
    size_t len = end - start;
    if (len == 0) {
        out.clear();
        return false;
    }
    if (isLzma[index]) {
        if (len < 15) return false;
        const uint8_t* p = raw.data() + start;
        uint32_t outSize = readU32(p + 6);
        return Com2usLzma::decodeRaw(p + 14, len - 14, p + 1, outSize, out, nullptr);
    }
    out.assign(raw.begin() + start, raw.begin() + end);
    return true;
}

bool RawSpritePack::decodePaletteRgb565(uint32_t chunkIdx, std::vector<uint16_t>& outPal) const {
    std::vector<uint8_t> chunk;
    if (!extractChunk(chunkIdx, chunk) || chunk.size() < 3) return false;
    size_t declared = static_cast<size_t>(chunk[0]) + 1u;
    size_t avail = (chunk.size() - 1u) / 2u;
    size_t n = std::min(declared, avail);
    if (n == 0) return false;
    outPal.resize(n);
    for (size_t i = 0; i < n; ++i) {
        outPal[i] = readU16(chunk.data() + 1u + i * 2u);
    }
    return true;
}

bool RawSpritePack::decodePackPalette(uint32_t palOffset, std::vector<uint16_t>& outPal) const {
    if (counts[5] == 0) return false;
    uint32_t base = static_cast<uint32_t>(counts[0]) + counts[1] + counts[2] + counts[3] + counts[4];
    uint32_t idx = base + (palOffset % counts[5]);
    return decodePaletteRgb565(idx, outPal);
}

bool RawSpritePack::decodePaletteById(int16_t palId, std::vector<uint16_t>& outPal) const {
    if (palId < 0 || counts[5] == 0) return false;
    uint32_t base5 = static_cast<uint32_t>(counts[0]) + counts[1] + counts[2] + counts[3] + counts[4];
    uint32_t pid = static_cast<uint32_t>(palId);
    if (pid >= base5 && pid < totalCount) {
        return decodePaletteRgb565(pid, outPal);
    }
    return decodePaletteRgb565(base5 + (pid % counts[5]), outPal);
}

bool RawSpritePack::decodeBitmapRgba(uint32_t chunkIdx, const std::vector<uint16_t>* externalPal, RgbaImage& out) const {
    std::vector<uint8_t> chunk;
    if (!extractChunk(chunkIdx, chunk) || chunk.size() < 8) return false;

    uint8_t fmt = chunk[0];
    int w = chunk[1];
    int h = chunk[2];
    if (w <= 0 || h <= 0) return false;

    const bool useTransKey = (fmt & 0x80u) != 0u;
    out.width = w;
    out.height = h;
    out.anchorX = readI16(chunk.data() + 3);
    out.anchorY = readI16(chunk.data() + 5);
    out.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);

    if (fmt == 0x01u || fmt == 0x81u) {
        size_t numColors = static_cast<size_t>(chunk[7]) + 1u;
        size_t palStart = 8u;
        size_t pixStart = palStart + numColors * 2u;
        if (pixStart > chunk.size()) return false;

        int bpp = 8;
        int rowBytes = w;
        if (numColors <= 2u) {
            bpp = 1;
            rowBytes = (w + 7) / 8;
        } else if (numColors <= 4u) {
            bpp = 2;
            rowBytes = (w + 3) / 4;
        } else if (numColors <= 16u) {
            bpp = 4;
            rowBytes = (w + 1) / 2;
        }

        for (int y = 0; y < h; ++y) {
            size_t rowOff = pixStart + static_cast<size_t>(y) * static_cast<size_t>(rowBytes);
            if (rowOff >= chunk.size()) break;
            for (int x = 0; x < w; ++x) {
                uint8_t idx = 0;
                if (bpp == 1) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 3);
                    if (bi >= chunk.size()) break;
                    idx = static_cast<uint8_t>((chunk[bi] >> (7 - (x & 7))) & 0x01u);
                } else if (bpp == 2) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 2);
                    if (bi >= chunk.size()) break;
                    idx = static_cast<uint8_t>((chunk[bi] >> (6 - (x & 3) * 2)) & 0x03u);
                } else if (bpp == 4) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 1);
                    if (bi >= chunk.size()) break;
                    idx = ((x & 1) == 0) ? static_cast<uint8_t>((chunk[bi] >> 4) & 0x0fu)
                                         : static_cast<uint8_t>(chunk[bi] & 0x0fu);
                } else {
                    size_t bi = rowOff + static_cast<size_t>(x);
                    if (bi >= chunk.size()) break;
                    idx = chunk[bi];
                }
                if (idx < numColors) {
                    uint16_t c = readU16(chunk.data() + palStart + idx * 2u);
                    rgb565ToRgba(c, &out.rgba[(static_cast<size_t>(y) * w + x) * 4u], useTransKey);
                }
            }
        }
        return true;
    }

    if ((fmt == 0x03u || fmt == 0x83u) && externalPal && !externalPal->empty()) {
        // 1:1 with SPR_Create: 0x03/0x83 supports 1/2/4/8 bpp indexed by chunk[7]+1!
        size_t numColors = static_cast<size_t>(chunk[7]) + 1u;
        size_t pixStart = 8u;
        int bpp = 8;
        int rowBytes = w;
        if (numColors <= 2u) {
            bpp = 1;
            rowBytes = (w + 7) / 8;
        } else if (numColors <= 4u) {
            bpp = 2;
            rowBytes = (w + 3) / 4;
        } else if (numColors <= 16u) {
            bpp = 4;
            rowBytes = (w + 1) / 2;
        }
        for (int y = 0; y < h; ++y) {
            size_t rowOff = pixStart + static_cast<size_t>(y) * static_cast<size_t>(rowBytes);
            if (rowOff >= chunk.size()) break;
            for (int x = 0; x < w; ++x) {
                uint8_t idx = 0;
                if (bpp == 1) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 3);
                    if (bi >= chunk.size()) break;
                    idx = static_cast<uint8_t>((chunk[bi] >> (7 - (x & 7))) & 0x01u);
                } else if (bpp == 2) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 2);
                    if (bi >= chunk.size()) break;
                    idx = static_cast<uint8_t>((chunk[bi] >> (6 - (x & 3) * 2)) & 0x03u);
                } else if (bpp == 4) {
                    size_t bi = rowOff + static_cast<size_t>(x >> 1);
                    if (bi >= chunk.size()) break;
                    idx = ((x & 1) == 0) ? static_cast<uint8_t>((chunk[bi] >> 4) & 0x0fu)
                                         : static_cast<uint8_t>(chunk[bi] & 0x0fu);
                } else {
                    size_t bi = rowOff + static_cast<size_t>(x);
                    if (bi >= chunk.size()) break;
                    idx = chunk[bi];
                }
                if (idx < externalPal->size()) {
                    rgb565ToRgba((*externalPal)[idx], &out.rgba[(static_cast<size_t>(y) * w + x) * 4u], useTransKey);
                }
            }
        }
        return true;
    }
    return false;
}

bool RawSpritePack::decodeCompositeFrame(uint32_t frameIdxOffset, RgbaImage& out,
                                         int canvasW, int canvasH,
                                         int footX, int footY,
                                         const std::vector<uint16_t>* externalPal,
                                         const CostumeSelection* costume,
                                         bool entityFlipH,
                                         int frameDx,
                                         int frameDy,
                                         bool negateFrameDxOnFlip) const {
    if (counts[2] == 0) return false;
    uint32_t chunkIdx = static_cast<uint32_t>(counts[0]) + static_cast<uint32_t>(counts[1]) +
                        (frameIdxOffset % counts[2]);
    std::vector<uint8_t> chunk;
    if (!extractChunk(chunkIdx, chunk) || chunk.empty()) return false;
    uint8_t partCount = chunk[0];
    if (partCount == 0 || 1u + static_cast<size_t>(partCount) * 10u > chunk.size()) return false;

    out.width = canvasW;
    out.height = canvasH;
    out.anchorX = static_cast<int16_t>(footX);
    out.anchorY = static_cast<int16_t>(footY);
    out.isAdditive = false;
    out.rgba.assign(static_cast<size_t>(canvasW) * static_cast<size_t>(canvasH) * 4u, 0);

    // 1:1 CHAR_DrawEx @0x077d20 vs SNASYS_DrawAnimationEx @0x0a5d06: effects negate dx when flipped
    const int effFrameDx = (negateFrameDxOnFlip && entityFlipH) ? -frameDx : frameDx;
    bool drawnAny = false;
    // The additive renderer multiplies RGB by texture alpha. Screen parts
    // already include their opacity in RGB, so use binary coverage for pure
    // Screen frames. Keep the original alpha for mixed-mode composites.
    bool allScreenBlend = true;
    for (uint8_t i = 0; i < partCount; ++i) {
        const auto* layer = chunk.data() + 1u + static_cast<size_t>(i) * 10u;
        if (layer[2] && (layer[9] & 0xe0u) != 0x80u) {
            allScreenBlend = false;
            break;
        }
    }
    for (uint8_t i = 0; i < partCount; ++i) {
        const uint8_t* p = chunk.data() + 1u + static_cast<size_t>(i) * 10u;
        uint8_t fl = p[0];
        int angleDeg = static_cast<int>(p[1]) * 10;
        if (entityFlipH && angleDeg != 0) angleDeg = 360 - angleDeg;
        // 1:1 SNAFRAME_Create @0x09ffe2 / FRAMELAYER_DrawEx @0x09ff04:
        // p[2] = opacity (0..99), p[9]&0x1F = scale*10%, p[9]&0xE0 = blend (0x80 Screen, 0x40 Multiply, 0x20 HardLight)
        uint32_t alphaPct = static_cast<uint32_t>(p[2]);
        if (alphaPct == 0u) continue;
        if (alphaPct > 100u) alphaPct = 100u;
        int16_t ox = readI16(p + 5);
        int16_t oy = readI16(p + 7);
        const uint8_t blendBits = p[9] & 0xE0u;
        const bool partScreen = (blendBits == 0x80u);
        const bool partMultiply = (blendBits == 0x40u);
        const bool partHardLight = (blendBits == 0x20u);
        uint32_t scalePct = static_cast<uint32_t>(p[9] & 0x1Fu) * 10u;
        if (scalePct == 0u) scalePct = 100u;
        const float partScale = static_cast<float>(scalePct) / 100.0f;

        uint16_t bmpId = 0;
        int16_t slotPalId = -1;
        if ((fl & 0x01u) != 0u) {
            uint8_t localFrame = p[3];
            uint8_t slotGroup = p[4];
            if (slotGroup >= sec1Groups.size() || sec1Groups[slotGroup].variants.empty()) continue;
            int varIdx = (costume && slotGroup < 20) ? costume->slotVariant[slotGroup] : 0;
            if (varIdx < 0) continue; // Slot intentionally unequipped
            if (costume && slotGroup < 20) slotPalId = costume->slotPalette[slotGroup];
            const auto& vlist = sec1Groups[slotGroup].variants[static_cast<size_t>(varIdx) % sec1Groups[slotGroup].variants.size()];
            if (localFrame >= vlist.size()) continue;
            bmpId = vlist[localFrame];
        } else {
            bmpId = readU16(p + 3);
        }
        if (bmpId >= counts[0]) continue;

        std::vector<uint16_t> slotPal;
        const std::vector<uint16_t>* usePal = externalPal;
        if (slotPalId >= 0 && decodePaletteById(slotPalId, slotPal)) {
            usePal = &slotPal;
        }

        RgbaImage part;
        if (!decodeBitmapRgba(bmpId, usePal, part) || !part.valid()) continue;

        const bool partFlipH = ((fl & 0x40u) != 0u) ^ entityFlipH;
        const bool partFlipV = (fl & 0x80u) != 0u;
        const int effOx = entityFlipH ? -ox : ox;
        const int cx = footX + effFrameDx + effOx;
        const int cy = footY + frameDy + oy;

        auto compositePx = [&](int dx, int dy, const uint8_t* sp) {
            if (dx < 0 || dy < 0 || dx >= canvasW || dy >= canvasH) return;
            uint8_t sa = static_cast<uint8_t>((static_cast<uint32_t>(sp[3]) * alphaPct) / 100u);
            if (sa == 0) return;
            size_t doff = (static_cast<size_t>(dy) * canvasW + dx) * 4u;
            uint8_t da = out.rgba[doff + 3u];
            if (partScreen) {
                uint32_t sr = (static_cast<uint32_t>(sp[0]) * sa) / 255u;
                uint32_t sg = (static_cast<uint32_t>(sp[1]) * sa) / 255u;
                uint32_t sb = (static_cast<uint32_t>(sp[2]) * sa) / 255u;
                if (sr == 0u && sg == 0u && sb == 0u) return; // Skip black halo pixels
                out.rgba[doff]     = static_cast<uint8_t>(std::min<uint32_t>(255u, out.rgba[doff] + sr));
                out.rgba[doff + 1] = static_cast<uint8_t>(std::min<uint32_t>(255u, out.rgba[doff + 1] + sg));
                out.rgba[doff + 2] = static_cast<uint8_t>(std::min<uint32_t>(255u, out.rgba[doff + 2] + sb));
                out.rgba[doff + 3] = allScreenBlend ? 255u : std::max(da, sa);
            } else if (partMultiply && da > 0u) {
                uint32_t mr = (static_cast<uint32_t>(out.rgba[doff]) * sp[0]) / 255u;
                uint32_t mg = (static_cast<uint32_t>(out.rgba[doff + 1]) * sp[1]) / 255u;
                uint32_t mb = (static_cast<uint32_t>(out.rgba[doff + 2]) * sp[2]) / 255u;
                uint32_t inv = 255u - sa;
                out.rgba[doff]     = static_cast<uint8_t>((mr * sa + out.rgba[doff] * inv) / 255u);
                out.rgba[doff + 1] = static_cast<uint8_t>((mg * sa + out.rgba[doff + 1] * inv) / 255u);
                out.rgba[doff + 2] = static_cast<uint8_t>((mb * sa + out.rgba[doff + 2] * inv) / 255u);
            } else if (partHardLight && da > 0u) {
                auto hl = [](uint32_t d, uint32_t s) -> uint32_t {
                    return (s < 128u) ? ((2u * d * s) / 255u) : (255u - (2u * (255u - d) * (255u - s)) / 255u);
                };
                uint32_t inv = 255u - sa;
                out.rgba[doff]     = static_cast<uint8_t>((hl(out.rgba[doff], sp[0]) * sa + out.rgba[doff] * inv) / 255u);
                out.rgba[doff + 1] = static_cast<uint8_t>((hl(out.rgba[doff + 1], sp[1]) * sa + out.rgba[doff + 1] * inv) / 255u);
                out.rgba[doff + 2] = static_cast<uint8_t>((hl(out.rgba[doff + 2], sp[2]) * sa + out.rgba[doff + 2] * inv) / 255u);
            } else if (sa == 255u || da == 0u) {
                out.rgba[doff]     = sp[0];
                out.rgba[doff + 1] = sp[1];
                out.rgba[doff + 2] = sp[2];
                out.rgba[doff + 3] = sa;
            } else {
                uint32_t inv = 255u - sa;
                out.rgba[doff]     = static_cast<uint8_t>((sp[0] * sa + out.rgba[doff] * inv) / 255u);
                out.rgba[doff + 1] = static_cast<uint8_t>((sp[1] * sa + out.rgba[doff + 1] * inv) / 255u);
                out.rgba[doff + 2] = static_cast<uint8_t>((sp[2] * sa + out.rgba[doff + 2] * inv) / 255u);
                out.rgba[doff + 3] = static_cast<uint8_t>(std::min<uint32_t>(255u, sa + (da * inv) / 255u));
            }
            drawnAny = true;
        };

        if (angleDeg == 0 && scalePct == 100u) {
            // 1:1 SPR_DrawFlip @0x0a0b76..0x0a0b90
            int drawX = cx - (partFlipH ? (part.width - 1 - part.anchorX) : part.anchorX);
            int drawY = cy - (partFlipV ? (part.height - 1 - part.anchorY) : part.anchorY);
            for (int py = 0; py < part.height; ++py) {
                int dy = drawY + py;
                if (dy < 0 || dy >= canvasH) continue;
                int sy = partFlipV ? (part.height - 1 - py) : py;
                for (int px = 0; px < part.width; ++px) {
                    int dx = drawX + px;
                    if (dx < 0 || dx >= canvasW) continue;
                    int sx = partFlipH ? (part.width - 1 - px) : px;
                    compositePx(dx, dy, &part.rgba[(static_cast<size_t>(sy) * part.width + sx) * 4u]);
                }
            }
        } else {
            const float rad = static_cast<float>(angleDeg) * 3.14159265f / 180.0f;
            const float cs = std::cos(rad) / partScale;
            const float sn = std::sin(rad) / partScale;
            const int rSpan = static_cast<int>(std::ceil(std::max(part.width, part.height) * partScale)) + 4;
            for (int oyPx = -rSpan; oyPx <= rSpan; ++oyPx) {
                int dy = cy + oyPx;
                if (dy < 0 || dy >= canvasH) continue;
                for (int oxPx = -rSpan; oxPx <= rSpan; ++oxPx) {
                    int dx = cx + oxPx;
                    if (dx < 0 || dx >= canvasW) continue;
                    int rx = static_cast<int>(std::lround(oxPx * cs + oyPx * sn));
                    int ry = static_cast<int>(std::lround(-oxPx * sn + oyPx * cs));
                    int sx = part.anchorX + (partFlipH ? -rx : rx);
                    int sy = part.anchorY + (partFlipV ? -ry : ry);
                    if (sx < 0 || sy < 0 || sx >= part.width || sy >= part.height) continue;
                    compositePx(dx, dy, &part.rgba[(static_cast<size_t>(sy) * part.width + sx) * 4u]);
                }
            }
        }
    }
    // Only mark the whole composite frame additive if every drawn part uses Screen (0x80).
    out.isAdditive = drawnAny && allScreenBlend;
    return drawnAny;
}

bool RawSpritePack::decodeAnimationFrame(uint32_t animIdxOffset, uint32_t stepIdx, RgbaImage& out,
                                         const std::vector<uint16_t>* externalPal,
                                         int canvasW, int canvasH,
                                         int footX, int footY,
                                         const CostumeSelection* costume,
                                         bool entityFlipH,
                                         bool isGlobalChunkIdx,
                                         bool negateFrameDxOnFlip) const {
    if (counts[2] == 0) return false;
    const uint32_t base2 = static_cast<uint32_t>(counts[0]) + counts[1];
    const uint32_t base3 = base2 + counts[2];
    if (counts[3] > 0) {
        uint32_t animChunk = base3 + (animIdxOffset % counts[3]);
        if (isGlobalChunkIdx) {
            if (animIdxOffset >= base3 && animIdxOffset < base3 + counts[3]) {
                animChunk = animIdxOffset;
            } else if (animIdxOffset >= base2 && animIdxOffset < base3) {
                return decodeCompositeFrame(animIdxOffset - base2, out, canvasW, canvasH, footX, footY,
                                            externalPal, costume, entityFlipH, 0, 0, negateFrameDxOnFlip);
            }
        }
        std::vector<uint8_t> chunk;
        if (extractChunk(animChunk, chunk) && !chunk.empty()) {
            uint8_t frameCount = chunk[0];
            if (frameCount > 0 && 1u + static_cast<size_t>(frameCount) * 7u <= chunk.size()) {
                uint32_t f = stepIdx % frameCount;
                const uint8_t* entry = chunk.data() + 1u + f * 7u;
                // 1:1 SNAANI_Create (0x9fd26): [0]=flags, [1..2]=u16 compChunkIdx, [3..4]=i16 dx, [5..6]=i16 dy
                uint8_t frameFlags = entry[0];
                uint16_t compChunkIdx = readU16(entry + 1);
                int16_t frameDx = readI16(entry + 3);
                int16_t frameDy = readI16(entry + 5);
                bool effFlipH = entityFlipH ^ ((frameFlags & 0x40u) != 0u);
                if (compChunkIdx >= base2 && compChunkIdx < base3) {
                    if (decodeCompositeFrame(compChunkIdx - base2, out, canvasW, canvasH, footX, footY,
                                             externalPal, costume, effFlipH, frameDx, frameDy, negateFrameDxOnFlip)) {
                        return true;
                    }
                }
            }
        }
    }
    if (isGlobalChunkIdx && animIdxOffset >= base2 && animIdxOffset < base3) {
        return decodeCompositeFrame(animIdxOffset - base2, out, canvasW, canvasH, footX, footY,
                                    externalPal, costume, entityFlipH, 0, 0, negateFrameDxOnFlip);
    }
    return decodeCompositeFrame(animIdxOffset % counts[2], out, canvasW, canvasH, footX, footY,
                                externalPal, costume, entityFlipH, 0, 0, negateFrameDxOnFlip);
}

uint32_t RawSpritePack::animationFrameCount(uint32_t animIdxOffset, bool isGlobalChunkIdx) const {
    if (counts[3] == 0) return 1u;
    const uint32_t base3 = static_cast<uint32_t>(counts[0]) + counts[1] + counts[2];
    uint32_t animChunk = base3 + (animIdxOffset % counts[3]);
    if (isGlobalChunkIdx && animIdxOffset >= base3 && animIdxOffset < base3 + counts[3]) {
        animChunk = animIdxOffset;
    }
    std::vector<uint8_t> chunk;
    if (extractChunk(animChunk, chunk) && !chunk.empty() && chunk[0] > 0) {
        return static_cast<uint32_t>(chunk[0]);
    }
    return 1u;
}

bool RawSpritePack::decodeFirstValidBitmap(RgbaImage& out, uint32_t startIdx) const {
    if (totalCount == 0) return false;
    uint32_t limit = counts[0] ? counts[0] : totalCount;
    uint32_t end = std::min<uint32_t>(limit, startIdx + 128u);
    for (uint32_t i = startIdx; i < end; ++i) {
        if (decodeBitmapRgba(i, nullptr, out) && out.valid()) return true;
    }
    std::vector<uint16_t> fallbackPal;
    for (uint32_t p = totalCount; p > 0; --p) {
        if (decodePaletteRgb565(p - 1u, fallbackPal) && fallbackPal.size() >= 16u) break;
        fallbackPal.clear();
    }
    if (!fallbackPal.empty()) {
        for (uint32_t i = startIdx; i < end; ++i) {
            if (decodeBitmapRgba(i, &fallbackPal, out) && out.valid()) return true;
        }
    }
    return false;
}

bool SpritePack::parsePngi(const std::vector<uint8_t>& data, std::vector<PngiRecord>& out) {
    out.clear();
    if (data.size() < 6) return false;
    uint32_t count = readU32(data.data());
    uint16_t recSize = readU16(data.data() + 4);
    if (recSize < 12 || recSize > 64 || 6u + static_cast<size_t>(count) * recSize > data.size()) return false;
    out.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* p = data.data() + 6u + static_cast<size_t>(i) * recSize;
        out[i] = PngiRecord{readU16(p), readU16(p + 2), readU16(p + 4), readU16(p + 6), readI16(p + 8), readI16(p + 10)};
    }
    return true;
}

bool SpritePack::loadAll(const std::string& resDir) {
    loaded_ = false;
    bool okTiles = tilePack_.load(resDir + "/i_tile.dat.jpg");
    featurePack_.load(resDir + "/i_mapfeature.dat.jpg");
    charPack_.load(resDir + "/i_character.dat.jpg");
    npcPack_.load(resDir + "/i_npc.dat.jpg");
    effectPack_.load(resDir + "/i_effect.dat.jpg");
    imgFontPack_.load(resDir + "/i_imgfont.dat.jpg");
    if (uiPack_.load(resDir + "/i_ui.dat.jpg")) {
        // 1:1 MAP_DrawLayer @0x09090a: shadow sprite chunk 154 (16x12, ax=7, ay=6)
        uiPack_.decodeBitmapRgba(154u, nullptr, shadowSprite_);
    }
    for (int i = 0; i < 5; ++i) {
        monsterPacks_[i].load(resDir + "/i_monster" + std::to_string(i) + ".dat.jpg");
    }

    loadPngImage(resDir, "Default.png.jpg", titleBg_);
    loadPngImage(resDir, "Title.png.jpg", titleSheet_);
    loadPngImage(resDir, "MainMenu.png.jpg", mainMenuSheet_);
    loadPngImage(resDir, "Option.png.jpg", optionSheet_);
    loadPngImage(resDir, "UI.png.jpg", ui0_);
    loadPngImage(resDir, "UI1.png.jpg", ui1_);
    // Key out solid opaque white background inside the 8 equip silhouette tiles (394/429, 2/37/72/107, 32x32).
    if (ui1_.valid() && ui1_.width >= 461 && ui1_.height >= 139 &&
        ui1_.rgba.size() >= static_cast<size_t>(ui1_.width) * static_cast<size_t>(ui1_.height) * 4u) {
        for (int i = 0; i < 8; ++i) {
            const int bx = 394 + 35 * (i % 2);
            const int by = 2 + 35 * (i / 2);
            for (int dy = 0; dy < 32; ++dy) {
                for (int dx = 0; dx < 32; ++dx) {
                    uint8_t* p = ui1_.rgba.data() + (static_cast<size_t>(by + dy) * static_cast<size_t>(ui1_.width) + static_cast<size_t>(bx + dx)) * 4u;
                    if (p[0] >= 240 && p[1] >= 240 && p[2] >= 240) {
                        p[0] = p[1] = p[2] = p[3] = 0;
                    } else if (p[3] > 0) {
                        p[0] = p[1] = p[2] = 255;
                    }
                }
            }
        }
    }
    loadPngImage(resDir, "UI2.png.jpg", ui2_);
    loadPngImage(resDir, "UI3.png.jpg", ui3_);
    loadPngImage(resDir, "Quest.png.jpg", questSheet_);
    loadPngImage(resDir, "skillicon.png.jpg", skillIcons_);
    loadPngImage(resDir, "Item1.png.jpg", itemIcons1_);
    loadPngImage(resDir, "Item2.png.jpg", itemIcons2_);
    loadPngImage(resDir, "worldmap.png.jpg", worldMap_);
    loadPngImage(resDir, "worldmap_focus.png.jpg", worldMapFocusSheet_);

    std::vector<uint8_t> ui3Bytes;
    if (loadAssetFile(resDir + "/UI3.pngi.jpg", ui3Bytes)) {
        parsePngi(ui3Bytes, ui3Rects_);
    }

    std::vector<uint8_t> focusBytes;
    if (loadAssetFile(resDir + "/worldmap_focus.pngi.jpg", focusBytes)) {
        parsePngi(focusBytes, worldMapFocus_);
    }

    for (int i = 0; i < 9; ++i) {
        std::string pngName = "portrait" + std::to_string(i) + ".png.jpg";
        std::string pngiName = "portrait" + std::to_string(i) + ".pngi.jpg";
        loadPngImage(resDir, pngName.c_str(), portraits_[i].img);
        std::vector<uint8_t> pBytes;
        if (loadAssetFile(resDir + "/" + pngiName, pBytes)) {
            parsePngi(pBytes, portraits_[i].rects);
        }
    }

    loaded_ = okTiles && (skillIcons_.valid() || itemIcons1_.valid());

    tileGroupOf_.clear();
    for (uint8_t g = 0; g < 6 && g < tilePack_.counts[4]; ++g) {
        std::vector<uint8_t> grp;
        if (!tilePack_.extractChunk(tilePack_.counts[0] + g, grp) || grp.size() < 2) continue;
        uint16_t n = readU16(grp.data());
        for (uint16_t k = 0; k < n && 2u + static_cast<size_t>(k + 1u) * 2u <= grp.size(); ++k) {
            tileGroupOf_[readU16(grp.data() + 2u + static_cast<size_t>(k) * 2u)] = g;
        }
    }
    featGroupOf_.clear();
    for (uint8_t g = 0; g < 2 && g < featurePack_.counts[4]; ++g) {
        std::vector<uint8_t> grp;
        if (!featurePack_.extractChunk(featurePack_.counts[0] + g, grp) || grp.size() < 2) continue;
        uint16_t n = readU16(grp.data());
        for (uint16_t k = 0; k < n && 2u + static_cast<size_t>(k + 1u) * 2u <= grp.size(); ++k) {
            featGroupOf_[readU16(grp.data() + 2u + static_cast<size_t>(k) * 2u)] = g;
        }
    }
    return loaded_;
}

uint8_t SpritePack::tileGroup(uint16_t tileId) const {
    auto it = tileGroupOf_.find(tileId);
    return (it != tileGroupOf_.end()) ? it->second : 0u;
}

uint8_t SpritePack::featureGroup(uint16_t featId) const {
    auto it = featGroupOf_.find(featId);
    return (it != featGroupOf_.end()) ? it->second : 0u;
}

const RawSpritePack* SpritePack::packByName(const std::string& name) const {
    std::string lower;
    lower.reserve(name.size());
    for (char ch : name) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    if (lower.find("character") != std::string::npos) return &charPack_;
    if (lower.find("npc") != std::string::npos) return &npcPack_;
    if (lower.find("monster0") != std::string::npos) return &monsterPacks_[0];
    if (lower.find("monster1") != std::string::npos) return &monsterPacks_[1];
    if (lower.find("monster2") != std::string::npos) return &monsterPacks_[2];
    if (lower.find("monster3") != std::string::npos) return &monsterPacks_[3];
    if (lower.find("monster4") != std::string::npos) return &monsterPacks_[4];
    if (lower.find("effect") != std::string::npos) return &effectPack_;
    if (lower.find("mapfeature") != std::string::npos) return &featurePack_;
    if (lower.find("tile") != std::string::npos) return &tilePack_;
    if (lower.find("imgfont") != std::string::npos) return &imgFontPack_;
    return nullptr;
}

const RawSpritePack* SpritePack::packById(uint8_t packId) const {
    // 1:1 T36 IMAGEFILEBASE
    switch (packId) {
        case 0: return &charPack_;
        case 1: return &effectPack_;
        case 2: return &monsterPacks_[0];
        case 3: return &monsterPacks_[1];
        case 4: return &monsterPacks_[2];
        case 5: return &monsterPacks_[3];
        case 6: return &monsterPacks_[4];
        case 7: return &npcPack_;
        case 9: return &uiPack_;
        default: return &effectPack_;
    }
}

bool SpritePack::decodeTile(uint32_t tileChunkIdx, uint32_t palChunkIdx, RgbaImage& out) const {
    std::vector<uint16_t> pal;
    if (!tilePack_.decodePaletteRgb565(palChunkIdx, pal)) return false;
    return tilePack_.decodeBitmapRgba(tileChunkIdx, &pal, out);
}

bool SpritePack::decodeFeature(uint32_t featureChunkIdx, uint32_t palChunkIdx, RgbaImage& out) const {
    std::vector<uint16_t> pal;
    if (!featurePack_.decodePaletteRgb565(palChunkIdx, pal)) return false;
    return featurePack_.decodeBitmapRgba(featureChunkIdx, &pal, out);
}

bool SpritePack::decodeEffectFrame(uint32_t effectAnimIdx, uint32_t stepIdx, RgbaImage& out) const {
    return decodeEffectChunk(static_cast<uint16_t>(effectAnimIdx), stepIdx, out, 1);
}

bool SpritePack::decodeEffectChunk(uint16_t globalChunkIdx, uint32_t stepIdx, RgbaImage& out, uint8_t packId, bool flipH) const {
    const RawSpritePack* packPtr = packById(packId);
    if (!packPtr) return false;
    const RawSpritePack& pack = *packPtr;
    std::vector<uint16_t> pal;
    if (pack.counts[5] > 0) pack.decodePackPalette(0, pal);
    const uint32_t base3 = static_cast<uint32_t>(pack.counts[0]) + pack.counts[1] + pack.counts[2];
    if (globalChunkIdx >= base3 && globalChunkIdx < base3 + pack.counts[3]) {
        return pack.decodeAnimationFrame(globalChunkIdx, stepIdx, out, pal.empty() ? nullptr : &pal,
                                         320, 320, 160, 192, nullptr, flipH, true, true);
    }
    if (globalChunkIdx < pack.counts[0]) {
        return pack.decodeBitmapRgba(globalChunkIdx, pal.empty() ? nullptr : &pal, out);
    }
    return pack.decodeAnimationFrame(globalChunkIdx, stepIdx, out, pal.empty() ? nullptr : &pal,
                                     320, 320, 160, 192, nullptr, flipH, false, true);
}

uint32_t SpritePack::effectFrameCount(uint16_t globalChunkIdx, uint8_t packId) const {
    const RawSpritePack* packPtr = packById(packId);
    if (!packPtr) return 1u;
    const RawSpritePack& pack = *packPtr;
    const uint32_t base3 = static_cast<uint32_t>(pack.counts[0]) + pack.counts[1] + pack.counts[2];
    const bool isGlobal = (globalChunkIdx >= base3 && globalChunkIdx < base3 + pack.counts[3]);
    return pack.animationFrameCount(globalChunkIdx, isGlobal);
}

int SpritePack::infoStateSpriteId(uint8_t infoState) {
    // 1:1 UI_GetInfoStateSpriteID @ 0x0a76c8 (.rodata table @ 0x11fd20)
    static constexpr int8_t kTable[4] = {72, 70, 73, 71};
    if (infoState < 2 || infoState > 5) return -1;
    return static_cast<int>(kTable[infoState - 2]);
}

bool SpritePack::decodeUiSprite(uint16_t chunkIdx, RgbaImage& out) const {
    std::vector<uint16_t> pal;
    if (uiPack_.counts[5] > 0) uiPack_.decodePackPalette(0, pal);
    if (chunkIdx < uiPack_.counts[0]) {
        return uiPack_.decodeBitmapRgba(chunkIdx, pal.empty() ? nullptr : &pal, out);
    }
    return uiPack_.decodeAnimationFrame(chunkIdx, 0, out, pal.empty() ? nullptr : &pal,
                                        48, 48, 24, 36, nullptr, false, true);
}

bool SpritePack::decodeImgFontDigit(int digit0to9, bool crit, RgbaImage& out) const {
    return decodeCombatDigit(digit0to9, crit ? 1 : 0, out);
}

bool SpritePack::decodeCombatDigit(int digit0to9, int style0to2, RgbaImage& out) const {
    if (digit0to9 < 0 || digit0to9 > 9) return false;
    // 1:1 IMGFONT_GetCombatNumberSY/BY/SR (@0xaacac/@0xaac98/@0xaacc0): 24B sprite stride
    static constexpr uint32_t kBase[3] = {104u, 84u, 94u};
    const uint32_t idx = kBase[std::clamp(style0to2, 0, 2)] + static_cast<uint32_t>(digit0to9);
    if (idx >= imgFontPack_.counts[0]) return false;
    std::vector<uint16_t> pal;
    if (imgFontPack_.counts[5] > 0) imgFontPack_.decodePackPalette(0, pal);
    return imgFontPack_.decodeBitmapRgba(idx, pal.empty() ? nullptr : &pal, out);
}

bool SpritePack::getPortraitSlice(int portraitIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const {
    if (portraitIdx < 0) return false;
    int cursor = portraitIdx;
    for (int i = 0; i < 9; ++i) {
        const auto& atlas = portraits_[i];
        if (!atlas.img.valid() || atlas.rects.empty()) continue;
        if (cursor < static_cast<int>(atlas.rects.size())) {
            outSheet = &atlas.img;
            outRect = atlas.rects[cursor];
            return true;
        }
        cursor -= static_cast<int>(atlas.rects.size());
    }
    return false;
}

bool SpritePack::getPortraitPiece(int sheetIdx, int pieceIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const {
    if (sheetIdx < 0 || sheetIdx >= 9) return false;
    const auto& atlas = portraits_[sheetIdx];
    if (!atlas.img.valid() || pieceIdx < 0 || static_cast<size_t>(pieceIdx) >= atlas.rects.size()) return false;
    outSheet = &atlas.img;
    outRect = atlas.rects[static_cast<size_t>(pieceIdx)];
    return outRect.w > 0 && outRect.h > 0;
}

bool SpritePack::getMiniPortraitSlice(int portraitIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const {
    if (portraitIdx < 0 || portraitIdx >= 20 || !ui3_.valid()) return false;
    if (static_cast<size_t>(portraitIdx) >= ui3Rects_.size()) return false;
    outSheet = &ui3_;
    outRect = ui3Rects_[static_cast<size_t>(portraitIdx)];
    return outRect.w > 0 && outRect.h > 0 &&
           outRect.x + outRect.w <= ui3_.width && outRect.y + outRect.h <= ui3_.height;
}

} // namespace inotia3::native
