#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3 {

struct MapFeature {
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t layerOrFlags = 0;
    uint8_t featureId = 0;
};

struct MapSparseTile {
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t attr = 0;
    uint8_t tileId = 0;
};

struct MapSparseLayer {
    uint8_t tag = 0;
    std::vector<MapSparseTile> tiles;
};

struct MapPortal {
    uint8_t x = 0;
    uint8_t y = 0;
    uint16_t destMapId = 0;
    uint8_t destX = 0;
    uint8_t destY = 0;
    uint8_t flagsOrDir = 0;
};

struct MapLayerTile {
    uint8_t x = 0;
    uint8_t y = 0;
    uint16_t tileId = 0;
};

struct MapFeaturePlacement {
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t layer = 0;
    uint16_t featureId = 0;
    bool flipH = false;
};

struct MapNpcSpawn {
    uint8_t x = 0;
    uint8_t y = 0;
    uint16_t npcId = 0;
    uint8_t kind = 0; // 0=npc, 1=box (0xA0), 2=well (0x4A)
};

struct MapMonsterSpawn {
    uint8_t x = 0;
    uint8_t y = 0;
    uint16_t monsterId = 0;
};

struct MapWeatherSpawn {
    uint8_t x = 0;
    uint8_t y = 0;
    uint16_t weatherId = 0;
};

struct MapData {
    uint16_t flags = 0;
    uint8_t width = 0;
    uint8_t height = 0;
    std::vector<uint16_t> baseLayer; // width * height, high nibble flags | 12-bit tileId
    std::vector<uint8_t> attrGrid;   // parallel to baseLayer: (hi>>4) | 0x40 special | 0x80 portal
    std::array<uint16_t, 5> meta{};
    uint16_t totalLayers = 0;
    std::vector<MapFeature> features;
    std::vector<MapSparseLayer> sparseLayers;
    std::vector<MapPortal> portals;

    // 1:1 typed sparse layers decoded per MAP_LoadLayer (0x91574)
    std::vector<MapLayerTile> layerTiles;                 // entryType 0, subMode 0
    std::vector<MapLayerTile> shadowTiles1;               // entryType 0, subMode 1
    std::vector<MapLayerTile> shadowTiles2;               // entryType 0, subMode 2
    std::vector<MapLayerTile> topTiles;                   // entryType 0, subMode 3
    std::array<std::vector<MapFeaturePlacement>, 4> mapFeatures{}; // entryType 4, by subMode
    std::vector<MapNpcSpawn> mapNpcs;                     // entryType 1
    std::vector<MapMonsterSpawn> mapMonsterSpawns;        // entryType 2
    std::vector<MapWeatherSpawn> mapWeathers;             // entryType 5

    bool parse(const std::vector<uint8_t>& data);
    bool isBlocked(int x, int y) const;
    uint16_t baseTileWord(int x, int y) const;
    uint16_t baseTileId(int x, int y) const;
};

struct MemoryText {
    std::vector<std::string> strings;
    bool parse(const std::vector<uint8_t>& data);
    const std::string& get(size_t index) const;
};

struct GameTable {
    uint32_t rowCount = 0;
    uint16_t rowSize = 0;
    std::vector<uint8_t> data; // rowCount * rowSize bytes
};

struct GameDat {
    std::vector<GameTable> tables;
    bool parse(const std::vector<uint8_t>& data);
};

/// Decode raw bytes (Com2uS LZMA1 container or uncompressed) into `out`.
bool decodeAssetBuffer(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err = nullptr);

/// Extract a single map payload (`m*.dat`) from a decoded `map.dat.jpg` pack buffer.
bool extractMapFromPack(const std::vector<uint8_t>& packData, int mapId, std::vector<uint8_t>& outMapBytes);

/// Read raw bytes from disk and decode Com2uS LZMA1 container if compressed.
bool loadAssetFile(const std::string& path, std::vector<uint8_t>& out, std::string* err = nullptr);

/// Fold UTF-8 Latin-1/French accented letters & typographic punctuation to plain ASCII.
std::string foldLatin1Utf8ToAscii(const std::string& raw);

} // namespace inotia3
