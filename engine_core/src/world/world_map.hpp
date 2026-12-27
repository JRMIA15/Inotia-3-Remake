#pragma once

#include "asset_formats.hpp"
#include "collision.hpp"
#include "engine_types.hpp"
#include "game_database.hpp"
#include "platform_ifaces.hpp"
#include "sprite_pack.hpp"

#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace inotia3::native {

struct DrawableProp {
    float sortY = 0.0f;
    int sortKey = 0;
    float srcW = 0.0f;
    float srcH = 0.0f;
    float dstX = 0.0f;
    float dstY = 0.0f;
    float dstW = 0.0f;
    float dstH = 0.0f;
    TextureHandle tex = 0;
    bool flipH = false;
};

struct WorldView {
    float camX = 0.0f;
    float camY = 0.0f;
    float viewW = 320.0f;
    float viewH = 240.0f;
    float scale = 1.0f; // Logical units per world pixel.
    float pixelsX = 1.f, pixelsY = 1.f;
    float snapX(float x) const { return std::round(x * pixelsX) / pixelsX; }
    float snapY(float y) const { return std::round(y * pixelsY) / pixelsY; }
    // Snap the foot first so varying frame anchors cannot move a centered actor.
    float spriteX(float x, float ax) const { return snapX((pixelsX == 1.f ? x : snapX(x)) - ax * scale); }
    float spriteY(float y, float ay) const { return snapY((pixelsY == 1.f ? y : snapY(y)) - ay * scale); }
};

class WorldMap {
public:
    bool loadMap(const std::string& resDir, int mapId, const GameDatabase& db, IAudioSink* audio = nullptr);
    void refreshMapName(const GameDatabase& db);
    void setViewHeight(float h);
    void setPixelScale(int factor) { pixelScale_=factor; }
    int pixelScale() const { return pixelScale_; }
    void setExtendEdges(bool enabled) { extendEdges_ = enabled; }
    float viewHeight() const { return viewHeight_; }
    WorldView computeWorldView(const ViewportConfig& vp) const;
    void snapCamera(Vec2 target, const ViewportConfig& vp);
    void updateCamera(Vec2 target, const ViewportConfig& vp, float dt);
    void triggerShake(float durationSec, float intensityPx);

    bool checkPortal(Vec2 pos, MapPortal& out) const;
    void markPortalArrival(Vec2 pos);
    bool enteredPortal(Vec2 pos, int heroFacing, MapPortal& out);
    bool checkPortal(Vec2 pos, int heroFacing, MapPortal& out) const;
    void renderFullGround(IRender2D& r, const SpritePack& sprites, Rect bounds) const;
    void renderGroundLayers(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const;
    void collectYProps(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp,
                       std::vector<DrawableProp>& outProps) const;
    void renderOverlayLayers(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const;
    void updateWeather(float dt);
    void renderWeather(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const;
    size_t weatherCount() const { return weatherCount_; }
    void clearGpuCache(IRender2D* r = nullptr) const;

    int mapId() const { return mapId_; }
    const std::string& mapName() const { return mapName_; }
    const MapData& data() const { return map_; }
    const CollisionGrid& collision() const { return collision_; }
    Vec2 camera() const { return camera_; }
    Vec2 renderCamera() const { return renderCamera_; }
    uint8_t colorSetId() const { return colorSetId_; }
    size_t debugDecodedTileCount() const { return debugDecodedTiles_; }
    size_t debugDecodedFeatureCount() const { return debugDecodedFeatures_; }
    size_t debugInvalidFeatureCount() const { return debugInvalidFeatures_; }

private:
    int mapId_ = -1;
    int arrivalExit_ = -1;
    uint8_t colorSetId_ = 0;
    MapColorSet colorSet_{};
    std::string mapName_;
    std::string cachedMapPackDir_;
    std::vector<uint8_t> cachedMapPack_;
    MapData map_;
    CollisionGrid collision_;
    Vec2 camera_{0, 0};
    Vec2 renderCamera_{0, 0};
    float viewHeight_ = 240.0f;
    float shakeTimer_ = 0.0f;
    float shakeDuration_ = 0.0f;
    float shakeIntensity_ = 0.0f;
    Vec2 shakeOffset_{0, 0};

    struct TileMeta {
        int w = 16;
        int h = 16;
        int ax = 0;
        int ay = 0;
    };
    struct FeatMeta {
        int w = 0;
        int h = 0;
        int ax = 0;
        int ay = 0;
    };
    mutable bool pendingClear_ = false;
    mutable TextureHandle staticGroundTex_ = 0;
    mutable int staticGroundW_ = 0;
    mutable int staticGroundH_ = 0;
    int pixelScale_ = 0;
    bool extendEdges_ = false;
    mutable int padX_ = 0, padY_ = 0;
    mutable size_t debugDecodedTiles_ = 0;
    mutable size_t debugDecodedFeatures_ = 0;
    mutable size_t debugInvalidFeatures_ = 0;
    struct WeatherParticle {
        uint8_t type = 0;
        float x = 0.0f;
        float y = 0.0f;
        uint8_t moveDir = 0;
    };
    static constexpr size_t kMaxWeatherParticles = 32; // WEATHERSYSTEM_Create @ 0x093808
    std::array<WeatherParticle, kMaxWeatherParticles> weatherPool_{};
    size_t weatherCount_ = 0;
    mutable std::array<TextureHandle, 4> weatherTex_{};
    mutable std::array<FeatMeta, 4> weatherMeta_{};
    mutable std::array<bool, 4> weatherTried_{};
    mutable std::unordered_map<uint32_t, TextureHandle> tileTexCache_;
    mutable std::unordered_map<uint32_t, TileMeta> tileMeta_;
    mutable std::unordered_map<uint32_t, TextureHandle> featTexCache_;
    mutable std::unordered_map<uint32_t, FeatMeta> featMeta_;

    bool bakeStaticGround(IRender2D& r, const SpritePack& sprites, int padX=0, int padY=0) const;
    TextureHandle getTileTex(IRender2D& r, const SpritePack& sprites, uint32_t tileIdx, uint32_t palIdx, TileMeta& outMeta) const;
    TextureHandle getFeatureTex(IRender2D& r, const SpritePack& sprites, uint32_t featId, FeatMeta& outMeta) const;
};

} // namespace inotia3::native
