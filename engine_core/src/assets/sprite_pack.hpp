#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace inotia3::native {

// 1:1 GRP_FilterAlpha25 @ 0x06bce2 & GRP_FilterAlpha50 @ 0x06bcf0
inline uint8_t grpFilterAlpha25(uint8_t dst, uint8_t src) {
    return static_cast<uint8_t>((static_cast<uint32_t>(dst) * 192u + static_cast<uint32_t>(src) * 64u) >> 8);
}
inline uint8_t grpFilterAlpha50(uint8_t dst, uint8_t src) {
    return static_cast<uint8_t>((static_cast<uint32_t>(dst) + static_cast<uint32_t>(src)) >> 1);
}

struct PngiRecord {
    uint16_t x = 0;
    uint16_t y = 0;
    uint16_t w = 0;
    uint16_t h = 0;
    int16_t anchorX = 0;
    int16_t anchorY = 0;
};

// Shared verified source rectangles. UI3 busts are indexed through PNGI.
namespace carnia {
inline constexpr PngiRecord tree{0,0,480,320}, gear{243,331,45,45};
inline constexpr PngiRecord wood{4,312,283,77}, stone{4,395,283,77};
inline constexpr PngiRecord light{455,389,50,51}, dark{455,453,51,51};
inline constexpr PngiRecord paper{6,158,376,228}, pile{3,36,17,11};
inline constexpr PngiRecord speech{188,429,32,31}, coin{303,429,12,12};
inline constexpr PngiRecord corners[] = {{2,245,38,38}, {2,288,38,38}, {3,329,38,38}, {3,372,38,38}};
}

struct RgbaImage {
    int width = 0;
    int height = 0;
    int16_t anchorX = 0;
    int16_t anchorY = 0;
    bool isAdditive = false;
    std::vector<uint8_t> rgba;

    bool valid() const { return width > 0 && height > 0 && !rgba.empty(); }
};

struct PortraitAtlas {
    RgbaImage img;
    std::vector<PngiRecord> rects;
};

struct CostumeSelection {
    std::array<int16_t, 20> slotVariant;
    std::array<int16_t, 20> slotPalette;
    CostumeSelection() {
        slotVariant.fill(-1);
        slotPalette.fill(-1);
    }
};

struct CostumeGroup {
    std::vector<std::vector<uint16_t>> variants;
};

struct RawSpritePack {
    uint32_t totalCount = 0;
    uint16_t counts[6]{};
    std::vector<uint32_t> offsets;
    std::vector<bool> isLzma;
    std::vector<uint8_t> raw;
    std::vector<CostumeGroup> sec1Groups;

    bool load(const std::string& path);
    bool extractChunk(uint32_t index, std::vector<uint8_t>& out) const;
    bool decodePaletteRgb565(uint32_t chunkIdx, std::vector<uint16_t>& outPal) const;
    bool decodePackPalette(uint32_t palOffset, std::vector<uint16_t>& outPal) const;
    bool decodePaletteById(int16_t palId, std::vector<uint16_t>& outPal) const;
    bool decodeBitmapRgba(uint32_t chunkIdx, const std::vector<uint16_t>* externalPal, RgbaImage& out) const;
    bool decodeCompositeFrame(uint32_t frameIdxOffset, RgbaImage& out,
                              int canvasW = 48, int canvasH = 56,
                              int footX = 24, int footY = 48,
                              const std::vector<uint16_t>* externalPal = nullptr,
                              const CostumeSelection* costume = nullptr,
                              bool entityFlipH = false,
                              int frameDx = 0,
                              int frameDy = 0,
                              bool negateFrameDxOnFlip = false) const;
    bool decodeAnimationFrame(uint32_t animIdxOffset, uint32_t stepIdx, RgbaImage& out,
                              const std::vector<uint16_t>* externalPal = nullptr,
                              int canvasW = 56, int canvasH = 64,
                              int footX = 28, int footY = 54,
                              const CostumeSelection* costume = nullptr,
                              bool entityFlipH = false,
                              bool isGlobalChunkIdx = false,
                              bool negateFrameDxOnFlip = false) const;
    uint32_t animationFrameCount(uint32_t animIdxOffset, bool isGlobalChunkIdx = false) const;
    bool decodeFirstValidBitmap(RgbaImage& out, uint32_t startIdx = 0) const;
};

/// Cleanroom loader for original Inotia 3 sprite/tile packs and UI PNG sheets.
class SpritePack {
public:
    bool loadAll(const std::string& resDir);

    bool isLoaded() const { return loaded_; }
    const RawSpritePack& tiles() const { return tilePack_; }
    const RawSpritePack& features() const { return featurePack_; }
    const RawSpritePack& characters() const { return charPack_; }
    const RawSpritePack& npcs() const { return npcPack_; }
    const RawSpritePack& effects() const { return effectPack_; }
    const RawSpritePack& imgFont() const { return imgFontPack_; }
    const RawSpritePack& uiPack() const { return uiPack_; }
    const RawSpritePack& monsterPack(int idx) const {
        return monsterPacks_[(idx >= 0 && idx < 5) ? idx : 0];
    }
    const RawSpritePack* packByName(const std::string& name) const;
    const RawSpritePack* packById(uint8_t packId) const;

    const RgbaImage& titleBg() const { return titleBg_; }
    const RgbaImage& titleSheet() const { return titleSheet_; }
    const RgbaImage& mainMenuSheet() const { return mainMenuSheet_; }
    const RgbaImage& optionSheet() const { return optionSheet_; }
    const RgbaImage& shadowSprite() const { return shadowSprite_; }
    const RgbaImage& ui0Sheet() const { return ui0_; }
    const RgbaImage& ui1Sheet() const { return ui1_; }
    const RgbaImage& ui2Sheet() const { return ui2_; }
    const RgbaImage& ui3Sheet() const { return ui3_; }
    const RgbaImage& questSheet() const { return questSheet_; }
    const std::vector<PngiRecord>& ui3Rects() const { return ui3Rects_; }
    const RgbaImage& skillIcons() const { return skillIcons_; }
    const RgbaImage& itemIcons1() const { return itemIcons1_; }
    const RgbaImage& itemIcons2() const { return itemIcons2_; }
    const RgbaImage& worldMap() const { return worldMap_; }
    const RgbaImage& worldMapFocusSheet() const { return worldMapFocusSheet_; }
    const std::vector<PngiRecord>& worldMapFocusRects() const { return worldMapFocus_; }
    const PngiRecord* worldMapFocusRect(size_t nodeId) const {
        return (nodeId < worldMapFocus_.size()) ? &worldMapFocus_[nodeId] : nullptr;
    }

    /// Single Source of Truth atlas grid slicing (matches original PNG sheets).
    static bool skillIconRect(int iconIdx, float& outX, float& outY, float& outW, float& outH) {
        if (iconIdx < 0 || iconIdx >= 96) return false;
        const int col = iconIdx & 7;
        const int row = iconIdx >> 3;
        outX = static_cast<float>(col * 39 + 1);
        outY = static_cast<float>(row * 39);
        outW = 38.0f;
        outH = 38.0f;
        return true;
    }
    static bool itemIconRect(int itemIconId, int& outSheetIdx, float& outX, float& outY, float& outW, float& outH) {
        if (itemIconId < 0 || itemIconId >= 450) return false;
        outSheetIdx = (itemIconId >= 225) ? 1 : 0;
        const int local = (itemIconId >= 225) ? (itemIconId - 225) : itemIconId;
        outX = static_cast<float>((local % 15) * 33);
        outY = static_cast<float>((local / 15) * 33);
        outW = 33.0f;
        outH = 33.0f;
        return true;
    }

    /// Decodes a 16x16 tile RGBA using a palette chunk index from MAPCOLORBASE.
    bool decodeTile(uint32_t tileChunkIdx, uint32_t palChunkIdx, RgbaImage& out) const;
    bool decodeFeature(uint32_t featureChunkIdx, uint32_t palChunkIdx, RgbaImage& out) const;
    bool decodeEffectFrame(uint32_t effectAnimIdx, uint32_t stepIdx, RgbaImage& out) const;
    bool decodeEffectChunk(uint16_t globalChunkIdx, uint32_t stepIdx, RgbaImage& out, uint8_t packId = 1, bool flipH = false) const;
    uint32_t effectFrameCount(uint16_t globalChunkIdx, uint8_t packId = 1) const;
    bool decodeUiSprite(uint16_t chunkIdx, RgbaImage& out) const;
    static int infoStateSpriteId(uint8_t infoState);
    bool decodeImgFontDigit(int digit0to9, bool crit, RgbaImage& out) const;
    /// 1:1 IMGFONT_GetCombatNumberSY/BY/SR (@0xaacac/@0xaac98/@0xaacc0, 24B Sprite stride):
    /// style 0 = Small Yellow (104..113), style 1 = Big Yellow Crit (84..93), style 2 = Small Red Party Hit (94..103).
    bool decodeCombatDigit(int digit0to9, int style0to2, RgbaImage& out) const;
    bool getPortraitSlice(int portraitIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const;
    bool getPortraitPiece(int sheetIdx, int pieceIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const;
    bool getMiniPortraitSlice(int portraitIdx, const RgbaImage*& outSheet, PngiRecord& outRect) const;
    uint8_t tileGroup(uint16_t tileId) const;
    uint8_t featureGroup(uint16_t featId) const;
    static bool parsePngi(const std::vector<uint8_t>& data, std::vector<PngiRecord>& out);

private:
    bool loaded_ = false;
    RawSpritePack tilePack_;
    RawSpritePack featurePack_;
    RawSpritePack charPack_;
    RawSpritePack npcPack_;
    RawSpritePack effectPack_;
    RawSpritePack imgFontPack_;
    RawSpritePack uiPack_;
    RawSpritePack monsterPacks_[5];

    RgbaImage titleBg_;
    RgbaImage titleSheet_;
    RgbaImage mainMenuSheet_;
    RgbaImage optionSheet_;
    RgbaImage shadowSprite_;
    RgbaImage ui0_;
    RgbaImage ui1_;
    RgbaImage ui2_;
    RgbaImage ui3_;
    RgbaImage questSheet_;
    std::vector<PngiRecord> ui3Rects_;
    RgbaImage skillIcons_;
    RgbaImage itemIcons1_;
    RgbaImage itemIcons2_;
    RgbaImage worldMap_;
    RgbaImage worldMapFocusSheet_;
    std::array<PortraitAtlas, 9> portraits_{};
    std::vector<PngiRecord> worldMapFocus_;
    std::unordered_map<uint16_t, uint8_t> tileGroupOf_;
    std::unordered_map<uint16_t, uint8_t> featGroupOf_;
};

} // namespace inotia3::native
