#include "world_map.hpp"

#include <algorithm>
#include <cmath>

namespace inotia3::native {

bool WorldMap::loadMap(const std::string& resDir, int mapId, const GameDatabase& db, IAudioSink* audio) {
    std::vector<uint8_t> raw;
    std::string path = resDir + "/m" + std::to_string(mapId) + ".dat.jpg";
    MapData nextMap;
    if (!loadAssetFile(path, raw) || !nextMap.parse(raw)) {
        return false;
    }
    map_ = std::move(nextMap);
    mapId_ = mapId;
    arrivalExit_ = -1;
    collision_.bindMap(&map_);
    const MapInfo& info = db.mapInfo(static_cast<uint16_t>(mapId));
    mapName_ = info.name.empty() ? ("Map " + std::to_string(mapId)) : info.name;
    colorSetId_ = info.colorSetId;
    colorSet_ = db.mapColorSet(colorSetId_);
    pendingClear_ = true;

    // 1:1 WEATHERSYSTEM_Add @ 0x0938a8 (max 32 particles from m*.dat entryType == 5)
    weatherCount_ = 0;
    const float halfMapW = static_cast<float>(map_.width * 8);
    for (const auto& w : map_.mapWeathers) {
        if (weatherCount_ >= kMaxWeatherParticles) break;
        const uint8_t wtype = static_cast<uint8_t>(w.weatherId & 0x03u);
        const float wx = static_cast<float>(w.x * CollisionGrid::kTilePx + 8);
        const float wy = static_cast<float>(w.y * CollisionGrid::kTilePx + 8);
        const uint8_t mdir = (wtype == 0u || wtype == 2u) ? ((wx >= halfMapW) ? 1u : 2u) : 0u;
        weatherPool_[weatherCount_++] = {wtype, wx, wy, mdir};
    }

    if (audio) {
        if (info.bgmId != 255) {
            std::string bgm = db.bgmFilename(info.bgmId);
            if (!bgm.empty()) audio->playBgm(bgm, true);
            else audio->stopBgm();
        } else {
            audio->stopBgm();
        }
        std::string amb = db.ambientSfxFilename(info.ambientSfxId);
        if (!amb.empty()) audio->playAmbient(amb, true);
        else audio->stopAmbient();
    }
    return true;
}

void WorldMap::setViewHeight(float h) {
    viewHeight_ = std::clamp(h, 160.0f, 320.0f);
}

WorldView WorldMap::computeWorldView(const ViewportConfig& vp) const {
    const float mapW = static_cast<float>(map_.width * CollisionGrid::kTilePx);
    const float mapH = static_cast<float>(map_.height * CollisionGrid::kTilePx);
    const float vpW = static_cast<float>(std::max(1, vp.logicalW));
    const float vpH = static_cast<float>(std::max(1, vp.logicalH));
    const float aspect = vpW / vpH;
    // Opsi A: fit viewW <= mapW and viewH <= mapH so ALL maps/interiors have 0px black bars.
    float viewH = std::clamp(viewHeight_, 144.0f, 320.0f);
    if (mapW > 0.0f) viewH = std::min(viewH, mapW / aspect);
    if (mapH > 0.0f) viewH = std::min(viewH, mapH);
    viewH = std::max(96.0f, viewH);
    float viewW = viewH * aspect;
    const float scale = vpW / std::max(1.0f, viewW);
    return {renderCamera_.x, renderCamera_.y, viewW, viewH, scale};
}

void WorldMap::snapCamera(Vec2 target, const ViewportConfig& vp) {
    const float mapW = static_cast<float>(map_.width * CollisionGrid::kTilePx);
    const float mapH = static_cast<float>(map_.height * CollisionGrid::kTilePx);
    const WorldView wv = computeWorldView(vp);
    const float minCamX = (mapW < wv.viewW) ? (mapW - wv.viewW) * 0.5f : 0.0f;
    const float maxCamX = (mapW < wv.viewW) ? minCamX : (mapW - wv.viewW);
    const float minCamY = (mapH < wv.viewH) ? (mapH - wv.viewH) * 0.5f : 0.0f;
    const float maxCamY = (mapH < wv.viewH) ? minCamY : (mapH - wv.viewH);

    camera_.x = std::clamp(target.x - wv.viewW * 0.5f, minCamX, maxCamX);
    camera_.y = std::clamp(target.y - wv.viewH * 0.5f, minCamY, maxCamY);
    shakeOffset_ = {0.0f, 0.0f};
    const float invScale = 1.0f / std::max(0.01f, wv.scale);
    renderCamera_.x = std::clamp(std::round(camera_.x * wv.scale) * invScale, minCamX, maxCamX);
    renderCamera_.y = std::clamp(std::round(camera_.y * wv.scale) * invScale, minCamY, maxCamY);
}

void WorldMap::updateCamera(Vec2 target, const ViewportConfig& vp, float dt) {
    const float mapW = static_cast<float>(map_.width * CollisionGrid::kTilePx);
    const float mapH = static_cast<float>(map_.height * CollisionGrid::kTilePx);
    const WorldView wv = computeWorldView(vp);
    const float minCamX = (mapW < wv.viewW) ? (mapW - wv.viewW) * 0.5f : 0.0f;
    const float maxCamX = (mapW < wv.viewW) ? minCamX : (mapW - wv.viewW);
    const float minCamY = (mapH < wv.viewH) ? (mapH - wv.viewH) * 0.5f : 0.0f;
    const float maxCamY = (mapH < wv.viewH) ? minCamY : (mapH - wv.viewH);

    // 1:1 with MAP_GetValidFocusX/Y @0x91fb8/@0x91fe0: direct focus snap, centered if smaller than viewport.
    camera_.x = std::clamp(target.x - wv.viewW * 0.5f, minCamX, maxCamX);
    camera_.y = std::clamp(target.y - wv.viewH * 0.5f, minCamY, maxCamY);

    if (shakeTimer_ > 0.0f) {
        shakeTimer_ = std::max(0.0f, shakeTimer_ - dt);
        if (shakeTimer_ <= 0.0f) {
            shakeOffset_ = {0.0f, 0.0f};
        } else {
            const float progress = shakeTimer_ / std::max(0.001f, shakeDuration_);
            const float phase = shakeTimer_ * 60.0f;
            shakeOffset_.x = std::sin(phase * 1.9f) * shakeIntensity_ * progress;
            shakeOffset_.y = std::cos(phase * 2.3f) * shakeIntensity_ * progress;
        }
    } else {
        shakeOffset_ = {0.0f, 0.0f};
    }

    // Snap camera to logical framebuffer pixels (prevents integer-world quantization beat judder)
    const float invScale = 1.0f / std::max(0.01f, wv.scale);
    const float rawCamX = std::clamp(camera_.x + shakeOffset_.x, minCamX, maxCamX);
    const float rawCamY = std::clamp(camera_.y + shakeOffset_.y, minCamY, maxCamY);
    renderCamera_.x = std::clamp(std::round(rawCamX * wv.scale) * invScale, minCamX, maxCamX);
    renderCamera_.y = std::clamp(std::round(rawCamY * wv.scale) * invScale, minCamY, maxCamY);
}

void WorldMap::triggerShake(float durationSec, float intensityPx) {
    if (durationSec <= 0.0f || intensityPx <= 0.0f) return;
    shakeDuration_ = durationSec;
    shakeTimer_ = durationSec;
    shakeIntensity_ = intensityPx;
}

// Several routes (Carnia -> Islet, for example) land on the return link.
// Keep that exit disarmed until the hero leaves its entire strip of tiles.
void WorldMap::markPortalArrival(Vec2 pos) {
    MapPortal exit{};
    arrivalExit_ = checkPortal(pos, exit) ? static_cast<int>(exit.destMapId) : -1;
}

bool WorldMap::enteredPortal(Vec2 pos, int heroFacing, MapPortal& out) {
    const bool found = checkPortal(pos, heroFacing, out);
    if (found && arrivalExit_ == out.destMapId) return false;
    arrivalExit_ = -1;
    return found;
}

bool WorldMap::checkPortal(Vec2 pos, MapPortal& out) const {
    return checkPortal(pos, -1, out);
}

bool WorldMap::checkPortal(Vec2 pos, int heroFacing, MapPortal& out) const {
    const int tx = static_cast<int>(std::floor(pos.x / CollisionGrid::kTilePx));
    const int ty = static_cast<int>(std::floor(pos.y / CollisionGrid::kTilePx));
    const MapPortal* fallback = nullptr;
    for (const auto& p : map_.portals) {
        const bool exactTile = (tx == static_cast<int>(p.x) && ty == static_cast<int>(p.y));
        const float pcx = static_cast<float>(p.x) * CollisionGrid::kTilePx + 8.0f;
        const float pcy = static_cast<float>(p.y) * CollisionGrid::kTilePx + 8.0f;
        const float dx = pos.x - pcx;
        const float dy = pos.y - pcy;
        const bool nearCenter = (dx * dx + dy * dy) <= (10.0f * 10.0f);
        if (!exactTile && !nearCenter) continue;
        const int entryDir = static_cast<int>((p.flagsOrDir >> 3) & 0x07u);
        if (heroFacing >= 0 && entryDir == heroFacing) {
            out = p;
            return true;
        }
        if (exactTile || !fallback) fallback = &p;
    }
    if (fallback) {
        out = *fallback;
        return true;
    }
    return false;
}

void WorldMap::clearGpuCache(IRender2D* r) const {
    if (r) {
        if (staticGroundTex_) {
            r->destroyTexture(staticGroundTex_);
        }
        for (const auto& kv : tileTexCache_) {
            if (kv.second) r->destroyTexture(kv.second);
        }
        for (const auto& kv : featTexCache_) {
            if (kv.second) r->destroyTexture(kv.second);
        }
        for (TextureHandle wt : weatherTex_) {
            if (wt) r->destroyTexture(wt);
        }
    }
    weatherTex_.fill(0);
    weatherMeta_.fill(FeatMeta{});
    weatherTried_.fill(false);
    staticGroundTex_ = 0;
    staticGroundW_ = 0;
    staticGroundH_ = 0;
    tileTexCache_.clear();
    tileMeta_.clear();
    featTexCache_.clear();
    featMeta_.clear();
    debugDecodedTiles_ = 0;
    debugDecodedFeatures_ = 0;
    debugInvalidFeatures_ = 0;
    pendingClear_ = false;
}

namespace {

void blitRgbaToCanvas(std::vector<uint8_t>& canvas, int cw, int ch,
                      const RgbaImage& src, int dstX, int dstY,
                      bool flipH, bool shadowFilter) {
    if (!src.valid()) return;
    for (int py = 0; py < src.height; ++py) {
        const int dy = dstY + py;
        if (dy < 0 || dy >= ch) continue;
        for (int px = 0; px < src.width; ++px) {
            const int dx = dstX + px;
            if (dx < 0 || dx >= cw) continue;
            const int sx = flipH ? (src.width - 1 - px) : px;
            const size_t soff = (static_cast<size_t>(py) * src.width + sx) * 4u;
            const uint8_t sa = src.rgba[soff + 3u];
            if (sa == 0) continue;
            const size_t doff = (static_cast<size_t>(dy) * cw + dx) * 4u;
            if (shadowFilter) {
                // MAP_DrawPartial selects filter 1: GRP_FilterMultiply (0x6bbc6).
                for (size_t c = 0; c < 3; ++c) {
                    canvas[doff + c] = static_cast<uint8_t>(
                        static_cast<unsigned>(canvas[doff + c]) * src.rgba[soff + c] / 255u);
                }
                canvas[doff + 3] = 255u;
            } else if (sa == 255u) {
                canvas[doff]     = src.rgba[soff];
                canvas[doff + 1] = src.rgba[soff + 1];
                canvas[doff + 2] = src.rgba[soff + 2];
                canvas[doff + 3] = 255u;
            } else {
                const uint32_t inv = 255u - sa;
                canvas[doff]     = static_cast<uint8_t>((src.rgba[soff] * sa + canvas[doff] * inv) / 255u);
                canvas[doff + 1] = static_cast<uint8_t>((src.rgba[soff + 1] * sa + canvas[doff + 1] * inv) / 255u);
                canvas[doff + 2] = static_cast<uint8_t>((src.rgba[soff + 2] * sa + canvas[doff + 2] * inv) / 255u);
                canvas[doff + 3] = 255u;
            }
        }
    }
}

} // namespace

bool WorldMap::bakeStaticGround(IRender2D& r, const SpritePack& sprites) const {
    if (map_.width == 0 || map_.height == 0 || map_.baseLayer.empty()) return false;
    const int cw = static_cast<int>(map_.width) * CollisionGrid::kTilePx;
    const int ch = static_cast<int>(map_.height) * CollisionGrid::kTilePx;
    std::vector<uint8_t> canvas(static_cast<size_t>(cw) * static_cast<size_t>(ch) * 4u, 0);
    for (size_t i = 0; i < canvas.size(); i += 4u) {
        canvas[i] = 20; canvas[i + 1] = 17; canvas[i + 2] = 15; canvas[i + 3] = 255;
    }

    std::unordered_map<uint32_t, RgbaImage> localTiles;
    std::unordered_map<uint32_t, RgbaImage> localFeats;

    auto getLocalTile = [&](uint16_t tid) -> const RgbaImage* {
        if (tid > 0x05B2u) return nullptr;
        if (sprites.tiles().counts[0] > 0 && tid >= sprites.tiles().counts[0]) return nullptr;
        uint32_t palIdx = colorSet_.tilePalettes[sprites.tileGroup(tid)];
        if (palIdx == 0) palIdx = colorSet_.tilePalettes[0];
        uint32_t key = (palIdx << 16) | tid;
        auto it = localTiles.find(key);
        if (it != localTiles.end()) return it->second.valid() ? &it->second : nullptr;
        RgbaImage img;
        if (sprites.decodeTile(tid, palIdx, img) && img.valid()) {
            ++debugDecodedTiles_;
            auto ins = localTiles.emplace(key, std::move(img));
            return &ins.first->second;
        }
        localTiles.emplace(key, RgbaImage{});
        return nullptr;
    };

    auto getLocalFeat = [&](uint16_t fid) -> const RgbaImage* {
        if (fid >= sprites.features().counts[0]) {
            ++debugInvalidFeatures_;
            return nullptr;
        }
        uint32_t palIdx = colorSet_.featurePalettes[sprites.featureGroup(fid)];
        if (palIdx == 0) palIdx = colorSet_.featurePalettes[0];
        uint32_t key = (palIdx << 16) | fid;
        auto it = localFeats.find(key);
        if (it != localFeats.end()) return it->second.valid() ? &it->second : nullptr;
        RgbaImage img;
        if (sprites.decodeFeature(fid, palIdx, img) && img.valid()) {
            ++debugDecodedFeatures_;
            auto ins = localFeats.emplace(key, std::move(img));
            return &ins.first->second;
        }
        localFeats.emplace(key, RgbaImage{});
        return nullptr;
    };

    // Pass 1: MAP_DrawPartial base ground tiles (1:1 SPR_Draw anchor subtraction)
    for (int ty = 0; ty < map_.height; ++ty) {
        for (int tx = 0; tx < map_.width; ++tx) {
            const uint16_t tid = map_.baseTileId(tx, ty);
            if (const RgbaImage* img = getLocalTile(tid)) {
                blitRgbaToCanvas(canvas, cw, ch, *img, tx * 16 - img->anchorX, ty * 16 - img->anchorY, false, false);
            }
        }
    }

    // Pass 2: ShadowTile1 + MapFeature layer 1 (shadow filter)
    for (const auto& t : map_.shadowTiles1) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, cw, ch, *img, t.x * 16 - img->anchorX, t.y * 16 - img->anchorY, false, true);
        }
    }
    for (const auto& f : map_.mapFeatures[1]) {
        if (const RgbaImage* img = getLocalFeat(f.featureId)) {
            const int ax = f.flipH ? (img->width - 1 - img->anchorX) : img->anchorX;
            blitRgbaToCanvas(canvas, cw, ch, *img, f.x * 16 + 8 - ax, f.y * 16 + 8 - img->anchorY, f.flipH, true);
        }
    }

    // Pass 3: LayerTile decoration overlays
    for (const auto& t : map_.layerTiles) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, cw, ch, *img, t.x * 16 - img->anchorX, t.y * 16 - img->anchorY, false, false);
        }
    }

    // Pass 4: ShadowTile2 + MapFeature layer 2 (shadow filter)
    for (const auto& t : map_.shadowTiles2) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, cw, ch, *img, t.x * 16 - img->anchorX, t.y * 16 - img->anchorY, false, true);
        }
    }
    for (const auto& f : map_.mapFeatures[2]) {
        if (const RgbaImage* img = getLocalFeat(f.featureId)) {
            const int ax = f.flipH ? (img->width - 1 - img->anchorX) : img->anchorX;
            blitRgbaToCanvas(canvas, cw, ch, *img, f.x * 16 + 8 - ax, f.y * 16 + 8 - img->anchorY, f.flipH, true);
        }
    }

    staticGroundTex_ = r.createTexture(cw, ch, canvas.data(), false);
    staticGroundW_ = cw;
    staticGroundH_ = ch;
    return staticGroundTex_ != 0;
}

TextureHandle WorldMap::getTileTex(IRender2D& r, const SpritePack& sprites, uint32_t tileIdx, uint32_t palIdx, TileMeta& outMeta) const {
    outMeta = {};
    if (palIdx == 0) palIdx = colorSet_.tilePalettes[0];
    if (sprites.tiles().counts[0] > 0 && tileIdx >= sprites.tiles().counts[0]) {
        return 0;
    }
    uint32_t key = (palIdx << 16) | (tileIdx & 0xffffu);
    auto it = tileTexCache_.find(key);
    if (it != tileTexCache_.end()) {
        auto mit = tileMeta_.find(key);
        if (mit != tileMeta_.end()) outMeta = mit->second;
        return it->second;
    }
    RgbaImage img;
    TextureHandle h = 0;
    if (sprites.decodeTile(tileIdx, palIdx, img) && img.valid()) {
        h = r.createTexture(img.width, img.height, img.rgba.data(), false);
        outMeta = {img.width, img.height, img.anchorX, img.anchorY};
        tileMeta_[key] = outMeta;
        ++debugDecodedTiles_;
    }
    tileTexCache_[key] = h;
    return h;
}

TextureHandle WorldMap::getFeatureTex(IRender2D& r, const SpritePack& sprites, uint32_t featId, FeatMeta& outMeta) const {
    outMeta = {};
    if (featId >= sprites.features().counts[0]) {
        ++debugInvalidFeatures_;
        return 0;
    }
    uint32_t featPal = colorSet_.featurePalettes[sprites.featureGroup(static_cast<uint16_t>(featId))];
    if (featPal == 0) featPal = colorSet_.featurePalettes[0];
    uint32_t key = (featPal << 16) | (featId & 0xffffu);
    auto it = featTexCache_.find(key);
    if (it != featTexCache_.end()) {
        auto mit = featMeta_.find(key);
        if (mit != featMeta_.end()) outMeta = mit->second;
        return it->second;
    }
    RgbaImage img;
    TextureHandle tex = 0;
    if (sprites.decodeFeature(featId, featPal, img) && img.valid()) {
        tex = r.createTexture(img.width, img.height, img.rgba.data(), false);
        outMeta = {img.width, img.height, img.anchorX, img.anchorY};
        featMeta_[key] = outMeta;
        ++debugDecodedFeatures_;
    }
    featTexCache_[key] = tex;
    return tex;
}

void WorldMap::renderGroundLayers(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const {
    if (pendingClear_) {
        clearGpuCache(&r);
    }
    if (map_.width == 0 || map_.height == 0 || map_.baseLayer.empty()) return;
    if (!staticGroundTex_) {
        bakeStaticGround(r, sprites);
    }
    if (staticGroundTex_) {
        const WorldView wv = computeWorldView(vp);
        const float mapW = static_cast<float>(staticGroundW_);
        const float mapH = static_cast<float>(staticGroundH_);
        const float srcX = std::clamp(wv.camX, 0.0f, mapW);
        const float srcY = std::clamp(wv.camY, 0.0f, mapH);
        const float srcR = std::clamp(wv.camX + wv.viewW, 0.0f, mapW);
        const float srcB = std::clamp(wv.camY + wv.viewH, 0.0f, mapH);
        const float srcW = std::max(0.0f, srcR - srcX);
        const float srcH = std::max(0.0f, srcB - srcY);
        if (wv.camX < 0.0f || wv.camY < 0.0f || srcW < wv.viewW - 0.5f || srcH < wv.viewH - 0.5f) {
            r.drawRect({0.0f, 0.0f, static_cast<float>(vp.logicalW), static_cast<float>(vp.logicalH)}, {10, 8, 7, 255});
        }
        if (srcW > 0.0f && srcH > 0.0f) {
            r.drawTexture(staticGroundTex_, {srcX, srcY, srcW, srcH},
                          {std::floor((srcX - wv.camX) * wv.scale),
                           std::floor((srcY - wv.camY) * wv.scale),
                           std::ceil(srcW * wv.scale),
                           std::ceil(srcH * wv.scale)},
                          false, {255, 255, 255, 255});
        }
    }
}

void WorldMap::collectYProps(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp,
                             std::vector<DrawableProp>& outProps) const {
    const WorldView wv = computeWorldView(vp);
    const float margin = 128.0f * wv.scale;
    for (const auto& f : map_.mapFeatures[0]) {
        // Ruined Village contains a standalone digit sprite at this doorway.
        // Omit only that placement from rendering. Leave collision and events intact.
        if (mapId_ == 10 && f.featureId == 20 && f.x == 8 && f.y == 6) continue;
        if (f.featureId >= sprites.features().counts[0]) continue;
        float px = (static_cast<float>(f.x * CollisionGrid::kTilePx + 8) - wv.camX) * wv.scale;
        float py = (static_cast<float>(f.y * CollisionGrid::kTilePx + 8) - wv.camY) * wv.scale;
        if (px < -margin || py < -margin || px > vp.logicalW + margin || py > vp.logicalH + margin) continue;
        FeatMeta meta{};
        TextureHandle tex = getFeatureTex(r, sprites, f.featureId, meta);
        if (tex && meta.w > 0 && meta.h > 0) {
            const int ax = f.flipH ? (meta.w - 1 - meta.ax) : meta.ax;
            const int footY = f.y * CollisionGrid::kTilePx + 8;
            outProps.push_back({static_cast<float>(footY),
                                (footY << 8) | 1,
                                static_cast<float>(meta.w),
                                static_cast<float>(meta.h),
                                std::round(px - static_cast<float>(ax) * wv.scale),
                                std::round(py - static_cast<float>(meta.ay) * wv.scale),
                                std::round(static_cast<float>(meta.w) * wv.scale),
                                std::round(static_cast<float>(meta.h) * wv.scale),
                                tex, f.flipH});
        }
    }
}

void WorldMap::renderOverlayLayers(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const {
    const WorldView wv = computeWorldView(vp);
    const float margin = 24.0f * wv.scale;
    for (const auto& t : map_.topTiles) {
        float sx = (static_cast<float>(t.x * CollisionGrid::kTilePx) - wv.camX) * wv.scale;
        float sy = (static_cast<float>(t.y * CollisionGrid::kTilePx) - wv.camY) * wv.scale;
        if (sx < -margin || sy < -margin || sx > vp.logicalW + margin || sy > vp.logicalH + margin) continue;
        uint32_t palIdx = colorSet_.tilePalettes[sprites.tileGroup(t.tileId)];
        TileMeta tmeta{};
        TextureHandle tex = getTileTex(r, sprites, t.tileId, palIdx, tmeta);
        if (tex && tmeta.w > 0 && tmeta.h > 0) {
            r.drawTexture(tex,
                          {0.0f, 0.0f, static_cast<float>(tmeta.w), static_cast<float>(tmeta.h)},
                          {std::round(sx - static_cast<float>(tmeta.ax) * wv.scale),
                           std::round(sy - static_cast<float>(tmeta.ay) * wv.scale),
                           std::round(static_cast<float>(tmeta.w) * wv.scale),
                           std::round(static_cast<float>(tmeta.h) * wv.scale)},
                          false, {255, 255, 255, 255});
        }
    }
    // Overhead map feature layer 3 (canopies / arches drawn above entities)
    const float featMargin = 128.0f * wv.scale;
    for (const auto& f : map_.mapFeatures[3]) {
        if (f.featureId >= sprites.features().counts[0]) continue;
        float px = (static_cast<float>(f.x * CollisionGrid::kTilePx + 8) - wv.camX) * wv.scale;
        float py = (static_cast<float>(f.y * CollisionGrid::kTilePx + 8) - wv.camY) * wv.scale;
        if (px < -featMargin || py < -featMargin || px > vp.logicalW + featMargin || py > vp.logicalH + featMargin) continue;
        FeatMeta meta{};
        TextureHandle tex = getFeatureTex(r, sprites, f.featureId, meta);
        if (tex && meta.w > 0 && meta.h > 0) {
            const int ax = f.flipH ? (meta.w - 1 - meta.ax) : meta.ax;
            r.drawTexture(tex,
                          {0.0f, 0.0f, static_cast<float>(meta.w), static_cast<float>(meta.h)},
                          {std::round(px - static_cast<float>(ax) * wv.scale),
                           std::round(py - static_cast<float>(meta.ay) * wv.scale),
                           std::round(static_cast<float>(meta.w) * wv.scale),
                           std::round(static_cast<float>(meta.h) * wv.scale)},
                          f.flipH, {255, 255, 255, 255});
        }
    }
}

void WorldMap::updateWeather(float dt) {
    // 1:1 WEATHERSYSTEM_Process @ 0x093978
    if (weatherCount_ == 0 || map_.width == 0) return;
    const float step = 7.5f * dt;
    const float maxX = static_cast<float>(map_.width * CollisionGrid::kTilePx) + 50.0f;
    for (size_t i = 0; i < weatherCount_; ++i) {
        auto& wp = weatherPool_[i];
        if (wp.moveDir == 1u) {
            wp.x -= step;
            if (wp.x < -50.0f) wp.x = maxX;
        } else if (wp.moveDir == 2u) {
            wp.x += step;
            if (wp.x > maxX) wp.x = -50.0f;
        }
    }
}

void WorldMap::renderWeather(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const {
    // 1:1 WEATHERSYSTEM_Draw @ 0x0938d8 + WEATHER_Draw @ 0x09376c (i_ui chunks 159..162)
    // Types 2 & 3 use GRP_FilterMultiply / GRP_FilterOverlay (darkening masks), NOT white additive blobs.
    if (weatherCount_ == 0) return;
    const WorldView wv = computeWorldView(vp);
    const float minX = wv.camX - 100.0f;
    const float maxX = wv.camX + wv.viewW + 100.0f;
    const float minY = wv.camY - 100.0f;
    const float maxY = wv.camY + wv.viewH + 100.0f;
    static constexpr bool kAdditive[4] = {true, true, false, false};
    static constexpr uint8_t kAlpha[4] = {64, 80, 255, 255};

    for (size_t i = 0; i < weatherCount_; ++i) {
        const auto& wp = weatherPool_[i];
        if (wp.x <= minX || wp.x >= maxX || wp.y <= minY || wp.y >= maxY) continue;
        const size_t t = wp.type & 0x03u;
        if (!weatherTried_[t]) {
            weatherTried_[t] = true;
            RgbaImage img;
            if (sprites.decodeUiSprite(static_cast<uint16_t>(159u + t), img) && img.valid()) {
                if (t == 2u || t == 3u) {
                    const size_t pxCount = static_cast<size_t>(img.width) * static_cast<size_t>(img.height);
                    for (size_t p = 0; p < pxCount; ++p) {
                        uint8_t* px = img.rgba.data() + p * 4u;
                        if (px[3] == 0u) continue;
                        const int lum = (static_cast<int>(px[0]) + px[1] + px[2]) / 3;
                        if (t == 2u) {
                            px[0] = 0; px[1] = 0; px[2] = 0;
                            px[3] = static_cast<uint8_t>(std::clamp(255 - lum, 0, 255));
                        } else {
                            // 1:1 WEATHER_Draw @0x9378c uses filter 0x0b (GRP_FilterOverlay @0x6bc55),
                            // not a heavy black mask: soften frost cloud shadows significantly.
                            px[0] = 18; px[1] = 24; px[2] = 36;
                            px[3] = (lum < 128) ? static_cast<uint8_t>(std::clamp((128 - lum) / 4, 0, 32)) : 0u;
                        }
                    }
                }
                weatherMeta_[t] = {img.width, img.height, img.anchorX, img.anchorY};
                weatherTex_[t] = r.createTexture(img.width, img.height, img.rgba.data(), false);
            }
        }
        const TextureHandle tex = weatherTex_[t];
        const FeatMeta& meta = weatherMeta_[t];
        if (!tex || meta.w <= 0 || meta.h <= 0) continue;
        const float sx = std::round((wp.x - wv.camX) * wv.scale);
        const float sy = std::round((wp.y - wv.camY) * wv.scale);
        r.drawTexture(tex,
                      {0.0f, 0.0f, static_cast<float>(meta.w), static_cast<float>(meta.h)},
                      {std::round(sx - static_cast<float>(meta.ax) * wv.scale),
                       std::round(sy - static_cast<float>(meta.ay) * wv.scale),
                       std::round(static_cast<float>(meta.w) * wv.scale),
                       std::round(static_cast<float>(meta.h) * wv.scale)},
                      false, {255, 255, 255, kAlpha[t]}, kAdditive[t]);
    }
}

} // namespace inotia3::native
