#include "asset_formats.hpp"
#include "lzma_com2us.hpp"

#include <cstring>
#include <fstream>

namespace inotia3 {

namespace {

inline uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t readU24LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16);
}

inline uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

} // namespace

bool decodeAssetBuffer(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err) {
    if (!data || len == 0) {
        if (err) *err = "Empty asset buffer";
        return false;
    }
    std::vector<uint8_t> raw(data, data + len);
    return Com2usLzma::decodeAssetContainer(raw, out, err);
}

bool loadAssetFile(const std::string& path, std::vector<uint8_t>& out, std::string* err) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        if (err) *err = "Failed to open file: " + path;
        return false;
    }
    std::streamsize sz = ifs.tellg();
    if (sz <= 0) {
        if (err) *err = "Empty file: " + path;
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(raw.data()), sz)) {
        if (err) *err = "Failed to read file: " + path;
        return false;
    }
    return Com2usLzma::decodeAssetContainer(raw, out, err);
}

std::string foldLatin1Utf8ToAscii(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c < 0x80u) {
            out.push_back(static_cast<char>(c));
            continue;
        }
        if (c == 0xE2u && i + 2 < raw.size()) {
            unsigned char b1 = static_cast<unsigned char>(raw[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(raw[i + 2]);
            if (b1 == 0x80u) {
                if (b2 == 0x98u || b2 == 0x99u) { out.push_back('\''); i += 2; continue; }
                if (b2 == 0x9Cu || b2 == 0x9Du) { out.push_back('"'); i += 2; continue; }
                if (b2 == 0x93u || b2 == 0x94u) { out.push_back('-'); i += 2; continue; }
                if (b2 == 0xA6u) { out += "..."; i += 2; continue; }
            }
            i += 2;
            continue;
        }
        if (c == 0xC2u && i + 1 < raw.size()) {
            unsigned char b1 = static_cast<unsigned char>(raw[i + 1]);
            if (b1 == 0xA0u) out.push_back(' ');
            else if (b1 == 0xABu || b1 == 0xBBu) out.push_back('"');
            else if (b1 == 0xB0u) out.push_back('o');
            i += 1;
            continue;
        }
        if (c == 0xC3u && i + 1 < raw.size()) {
            unsigned char b1 = static_cast<unsigned char>(raw[i + 1]);
            if (b1 >= 0x80u && b1 <= 0x85u) out.push_back('A');
            else if (b1 == 0x86u) out += "AE";
            else if (b1 == 0x87u) out.push_back('C');
            else if (b1 >= 0x88u && b1 <= 0x8Bu) out.push_back('E');
            else if (b1 >= 0x8Cu && b1 <= 0x8Fu) out.push_back('I');
            else if (b1 == 0x91u) out.push_back('N');
            else if (b1 >= 0x92u && b1 <= 0x96u) out.push_back('O');
            else if (b1 >= 0x99u && b1 <= 0x9Cu) out.push_back('U');
            else if (b1 == 0x9Du) out.push_back('Y');
            else if (b1 == 0x9Fu) out += "ss";
            else if (b1 >= 0xA0u && b1 <= 0xA5u) out.push_back('a');
            else if (b1 == 0xA6u) out += "ae";
            else if (b1 == 0xA7u) out.push_back('c');
            else if (b1 >= 0xA8u && b1 <= 0xABu) out.push_back('e');
            else if (b1 >= 0xACu && b1 <= 0xAFu) out.push_back('i');
            else if (b1 == 0xB1u) out.push_back('n');
            else if (b1 >= 0xB2u && b1 <= 0xB6u) out.push_back('o');
            else if (b1 >= 0xB9u && b1 <= 0xBCu) out.push_back('u');
            else if (b1 == 0xBDu || b1 == 0xBFu) out.push_back('y');
            i += 1;
            continue;
        }
        if (c == 0xC5u && i + 1 < raw.size()) {
            unsigned char b1 = static_cast<unsigned char>(raw[i + 1]);
            if (b1 == 0x92u) out += "OE";
            else if (b1 == 0x93u) out += "oe";
            else if (b1 == 0xB8u) out.push_back('Y');
            i += 1;
            continue;
        }
        // Skip unknown multi-byte UTF-8 continuation bytes cleanly
        if ((c & 0xE0u) == 0xC0u) { i += 1; }
        else if ((c & 0xF0u) == 0xE0u) { i += 2; }
        else if ((c & 0xF8u) == 0xF0u) { i += 3; }
    }
    return out;
}

bool MapData::parse(const std::vector<uint8_t>& data) {
    if (data.size() < 15) return false;
    MapData parsed;
    size_t p = 0;
    parsed.flags = readU16LE(&data[p]); p += 2;
    parsed.width = data[p++];
    parsed.height = data[p++];
    const size_t cellCount = static_cast<size_t>(parsed.width) * parsed.height;
    if (p + cellCount * 2 + 11 > data.size()) return false;

    // 1:1 MAP_LoadBase (0x9182c): 12-bit tileId clamped to <= 0x05B2, attr4 = hi >> 4
    parsed.baseLayer.resize(cellCount);
    parsed.attrGrid.resize(cellCount);
    for (size_t i = 0; i < cellCount; ++i) {
        const uint8_t hi = data[p];
        const uint8_t lo = data[p + 1];
        p += 2;
        uint16_t tileId12 = static_cast<uint16_t>(((hi & 0x0Fu) << 8) | lo);
        if (tileId12 > 0x05B2u) tileId12 = 0u;
        uint8_t attr = static_cast<uint8_t>(hi >> 4);
        if (tileId12 <= 0x0Eu ||
            (tileId12 >= 0x10u && tileId12 <= 0x1Bu) ||
            tileId12 == 0x9Cu || tileId12 == 0x9Du ||
            (tileId12 >= 0xADu && tileId12 <= 0xB4u)) {
            attr |= 0x40u;
        }
        parsed.baseLayer[i] = static_cast<uint16_t>((static_cast<uint16_t>(hi & 0xF0u) << 8) | tileId12);
        parsed.attrGrid[i] = attr;
    }

    // 1:1 MAP_LoadLayer (0x91574): 5x u16 feature counts, then u8 layerCount (NOT u16!)
    for (int i = 0; i < 5; ++i) {
        parsed.meta[i] = readU16LE(&data[p]);
        p += 2;
    }
    if (p >= data.size()) return false;
    const uint8_t layerCount = data[p++];
    parsed.totalLayers = layerCount;

    for (uint8_t l = 0; l < layerCount; ++l) {
        if (p + 3 > data.size()) return false;
        MapSparseLayer layer;
        layer.tag = data[p];
        const uint8_t subMode = static_cast<uint8_t>((layer.tag >> 4) & 0x03u);
        uint16_t cnt = readU16LE(&data[p + 1]);
        p += 3;
        if (p + static_cast<size_t>(cnt) * 4 > data.size()) return false;
        layer.tiles.resize(cnt);
        for (uint16_t j = 0; j < cnt; ++j) {
            const uint8_t tx = data[p];
            const uint8_t ty = data[p + 1];
            const uint8_t attr = data[p + 2];
            const uint8_t lo = data[p + 3];
            p += 4;
            layer.tiles[j] = {tx, ty, attr, lo};

            const uint16_t val12 = static_cast<uint16_t>(((attr & 0x0Fu) << 8) | lo);
            const uint8_t entryType = static_cast<uint8_t>(attr >> 4);
            switch (entryType) {
                case 0: // i_tile.dat overlay routed by subMode
                    if (val12 <= 0x05B2u) {
                        if (subMode == 0) parsed.layerTiles.push_back({tx, ty, val12});
                        else if (subMode == 1) parsed.shadowTiles1.push_back({tx, ty, val12});
                        else if (subMode == 2) parsed.shadowTiles2.push_back({tx, ty, val12});
                        else parsed.topTiles.push_back({tx, ty, val12});
                    }
                    break;
                case 1: // Map object / NPC
                    if (val12 == 0x00A0u) parsed.mapNpcs.push_back({tx, ty, val12, 1});
                    else if (val12 == 0x004Au) parsed.mapNpcs.push_back({tx, ty, val12, 2});
                    else if (val12 != 0x0074u) parsed.mapNpcs.push_back({tx, ty, val12, 0});
                    break;
                case 2: // Monster spawner (GENSYSTEM_Add)
                    parsed.mapMonsterSpawns.push_back({tx, ty, val12});
                    break;
                case 4: { // i_mapfeature.dat placement
                    const uint16_t featId = val12 & 0x07FFu;
                    const bool flipH = (val12 & 0x0800u) != 0;
                    parsed.mapFeatures[subMode].push_back({tx, ty, subMode, featId, flipH});
                    break;
                }
                case 5: // Weather
                    parsed.mapWeathers.push_back({tx, ty, val12});
                    break;
                default:
                    break;
            }
        }
        parsed.sparseLayers.push_back(std::move(layer));
    }

    if (p >= data.size()) return false;
    const uint8_t portalCount = data[p++];
    if (p + static_cast<size_t>(portalCount) * 6 > data.size()) return false;
    const uint8_t cappedPortals = (portalCount > 32) ? 32 : portalCount;
    parsed.portals.resize(cappedPortals);
    for (uint8_t i = 0; i < portalCount; ++i) {
        const uint8_t px = data[p];
        const uint8_t py = data[p + 1];
        const uint8_t dx = data[p + 2];
        const uint8_t dy = data[p + 3];
        const uint16_t packed = static_cast<uint16_t>((static_cast<uint16_t>(data[p + 4]) << 8) | data[p + 5]);
        p += 6;
        if (i < cappedPortals) {
            parsed.portals[i] = {
                px, py,
                static_cast<uint16_t>(packed & 0x03FFu),
                dx, dy,
                static_cast<uint8_t>(packed >> 10)
            };
            if (px < parsed.width && py < parsed.height) {
                parsed.attrGrid[static_cast<size_t>(py) * parsed.width + px] |= 0x80u;
            }
        }
    }
    *this = std::move(parsed);
    return true;
}

bool MapData::isBlocked(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return true;
    const size_t idx = static_cast<size_t>(y) * width + x;
    if (idx < attrGrid.size()) {
        return (attrGrid[idx] & 0x08u) != 0;
    }
    return (baseLayer[idx] & 0x8000u) != 0;
}

uint16_t MapData::baseTileWord(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return 0;
    return baseLayer[static_cast<size_t>(y) * width + x];
}

uint16_t MapData::baseTileId(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return 0;
    const uint16_t tid = static_cast<uint16_t>(baseLayer[static_cast<size_t>(y) * width + x] & 0x0FFFu);
    return (tid <= 0x05B2u) ? tid : 0u;
}

bool MemoryText::parse(const std::vector<uint8_t>& data) {
    if (data.size() < 4) return false;
    uint32_t count = readU32LE(data.data());
    if (data.size() < 4 + static_cast<size_t>(count) * 3) return false;
    strings.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t start = readU24LE(&data[4 + i * 3]);
        uint32_t end = (i + 1 < count) ? readU24LE(&data[4 + (i + 1) * 3])
                                       : static_cast<uint32_t>(data.size());
        if (start > data.size() || end > data.size() || end < start) return false;
        while (end > start && data[end - 1] == 0) end--;
        strings[i].assign(reinterpret_cast<const char*>(&data[start]), end - start);
    }
    return true;
}

const std::string& MemoryText::get(size_t index) const {
    static const std::string kEmpty;
    return index < strings.size() ? strings[index] : kEmpty;
}

bool extractMapFromPack(const std::vector<uint8_t>& packData, int mapId, std::vector<uint8_t>& outMapBytes) {
    outMapBytes.clear();
    if (mapId < 0 || packData.size() < 5) return false;
    const uint32_t count = readU32LE(packData.data());
    if (static_cast<uint32_t>(mapId) >= count) return false;
    const size_t base = 5 + static_cast<size_t>(count) * 3;
    if (base > packData.size()) return false;
    const uint32_t start = (mapId == 0) ? 0u : readU24LE(&packData[5 + static_cast<size_t>(mapId - 1) * 3]);
    const uint32_t end = readU24LE(&packData[5 + static_cast<size_t>(mapId) * 3]);
    if (end < start || base + end > packData.size()) return false;
    const uint8_t* ptr = &packData[base + start];
    const size_t len = end - start;
    if (len == 0) return false;
    if (len > 1 && ptr[0] == 0x00) {
        outMapBytes.assign(ptr + 1, ptr + len);
    } else {
        outMapBytes.assign(ptr, ptr + len);
    }
    return !outMapBytes.empty();
}

bool GameDat::parse(const std::vector<uint8_t>& data) {
    if (data.size() < 5) return false;
    uint32_t count = readU32LE(data.data());
    size_t base = 5 + static_cast<size_t>(count) * 3;
    if (base > data.size()) return false;

    tables.resize(count);
    uint32_t prevEnd = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t end = readU24LE(&data[5 + i * 3]);
        if (end < prevEnd || base + end > data.size()) return false;
        const uint8_t* tbl = &data[base + prevEnd];
        size_t tblLen = end - prevEnd;
        if (tblLen < 6) return false;

        GameTable& gt = tables[i];
        gt.rowCount = readU32LE(tbl);
        gt.rowSize = readU16LE(tbl + 4);
        if (6 + static_cast<size_t>(gt.rowCount) * gt.rowSize != tblLen) return false;
        gt.data.assign(tbl + 6, tbl + tblLen);
        prevEnd = end;
    }
    return true;
}

} // namespace inotia3
