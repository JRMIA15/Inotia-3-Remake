#include "world_map.hpp"

#include <algorithm>
#include <cmath>

namespace inotia3::native {

bool WorldMap::loadMap(const std::string& resDir, int mapId, const GameDatabase& db, IAudioSink* audio) {
    std::vector<uint8_t> raw;
    std::string path = resDir + "/m" + std::to_string(mapId) + ".dat.jpg";
    MapData nextMap;
    bool loaded = loadAssetFile(path, raw);
    if (!loaded) {
        if (cachedMapPackDir_ != resDir) {
            cachedMapPackDir_ = resDir;
            cachedMapPack_.clear();
            loadAssetFile(resDir + "/map.dat.jpg", cachedMapPack_);
        }
        loaded = extractMapFromPack(cachedMapPack_, mapId, raw);
    }
    if (!loaded || !nextMap.parse(raw)) {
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

void WorldMap::refreshMapName(const GameDatabase& db) {
    if (mapId_ < 0) return;
    const MapInfo& info = db.mapInfo(static_cast<uint16_t>(mapId_));
    mapName_ = info.name.empty() ? ("Map " + std::to_string(mapId_)) : info.name;
}

void WorldMap::setViewHeight(float h) {
    viewHeight_ = std::clamp(h, 160.0f, 320.0f);
}

WorldView WorldMap::computeWorldView(const ViewportConfig& vp) const {
    const float mapW = static_cast<float>(map_.width * CollisionGrid::kTilePx);
    const float mapH = static_cast<float>(map_.height * CollisionGrid::kTilePx);
    const float vpW = static_cast<float>(std::max(1, vp.logicalW));
    const float vpH = static_cast<float>(std::max(1, vp.logicalH));
    if (pixelScale_ && extendEdges_) {
        // The Android world pass uses the same physical scale on both axes.
        // Preserve partial edge texels instead of stretching to a rounded viewport.
        const float unit = vp.pixelsPerUnitY;
        return {renderCamera_.x,renderCamera_.y,
                std::round(vpW*vp.pixelsPerUnitX)/pixelScale_,
                std::round(vpH*unit)/pixelScale_,pixelScale_/unit,unit,unit};
    }
    const float aspect = vpW / vpH;
    // The phone keeps its configured scale and extends the scenery of smaller maps.
    float viewH = std::clamp(viewHeight_, 144.0f, 320.0f);
    if (!extendEdges_) {
        if (mapW > 0.0f) viewH = std::min(viewH, mapW / aspect);
        if (mapH > 0.0f) viewH = std::min(viewH, mapH);
    }
    viewH = std::max(96.0f, viewH);
    float viewW = viewH * aspect;
    const float scale = vpW / std::max(1.0f, viewW);
    return {renderCamera_.x, renderCamera_.y, viewW, viewH, scale, vp.pixelsPerUnitX, vp.pixelsPerUnitY};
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
    renderCamera_.x = std::clamp(wv.snapX(camera_.x * wv.scale) * invScale, minCamX, maxCamX);
    renderCamera_.y = std::clamp(wv.snapY(camera_.y * wv.scale) * invScale, minCamY, maxCamY);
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

    // Quantize once at display resolution, including any combat shake.
    const float invScale = 1.0f / std::max(0.01f, wv.scale);
    const float rawCamX = std::clamp(camera_.x + shakeOffset_.x, minCamX, maxCamX);
    const float rawCamY = std::clamp(camera_.y + shakeOffset_.y, minCamY, maxCamY);
    renderCamera_.x = std::clamp(wv.snapX(rawCamX * wv.scale) * invScale, minCamX, maxCamX);
    renderCamera_.y = std::clamp(wv.snapY(rawCamY * wv.scale) * invScale, minCamY, maxCamY);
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
    padX_ = padY_ = 0;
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
                      bool flipH, bool shadowFilter, int light=256) {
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
                for(size_t c=0;c<3;++c)
                    canvas[doff+c]=uint8_t(src.rgba[soff+c]*light/256);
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

// Carnia's grass also occurs beside roofs, cliffs and ponds. A match on a
// single row can therefore import a slice of an unrelated object. Finish the
// terrain at the rim, then let the existing grove pass cover the clearing.
template<class Stamp>
void extendCarniaSide(const MapData& map, int dir, int pad, Stamp stamp) {
    const bool west = dir < 0;
    const int edge = west ? 0 : map.width - 1;
    const int x = edge + dir;
    constexpr int grass = 45;
    for (int y = 0; y < map.height; ++y) {
        const auto id = map.baseTileId(edge, y);
        int fill = grass;
        int end = 0;
        // Carry the east exit through the margin. Close the other dirt
        // patches with the same corner and side tiles used inside m2/m3.
        if (!west && (id == 33 || id == 42 || id == 120 || id == 129)) {
            fill = id == 120 ? 129 : id;
        } else if (west) {
            switch (id) {
                case 48: end = 47; break;
                case 57: end = 53; break;
                case 50: case 52: case 58: case 60: end = 55; break;
                case 76: fill = 76; break;
            }
        } else {
            switch (id) {
                case 47: case 48: end = 46; break;
                case 53: case 57: end = 49; break;
                case 55: case 56: case 59: case 60:
                case 142: case 151: case 160: end = 50; break;
            }
        }
        for (int d = 0; d < pad; d += 16)
            stamp(x + dir * (d / 16), y, d == 0 && end ? end : fill);
    }

    // A diagonal cliff continues one row lower. Match its complete end
    // column, including the transparent lip, before drawing nearby trees.
    for (int y = 0; y < map.height; ++y) {
        const auto id = map.baseTileId(edge, y);
        if (west && id == 76) {
            for (int d = 0; d < pad; d += 16) stamp(x - d / 16, y + 1, 82);
        }
        if (west ? id == 69 : (id == 71 || id == 65)) {
            stamp(x, y,     west ? 64 : 66);
            stamp(x, y + 1, west ? 74 : 78);
            stamp(x, y + 2, west ? 75 : 77);
            stamp(x, y + 3, west ? 81 : 83);
            stamp(x, y + 2, west ? 73 : 72);
            stamp(x, y + 3, west ? 73 : 72);
            stamp(x, y + 4, west ? 86 : 87);
        }
        // The west house ends at the map boundary. m205 contains the
        // matching 278/289/236/249 facade with its outer column intact.
        if (west && id == 278 && y + 3 < map.height &&
            map.baseTileId(edge, y + 1) == 289 && map.baseTileId(edge, y + 2) == 236 &&
            map.baseTileId(edge, y + 3) == 249) {
            stamp(x, y, 277);
            stamp(x, y + 1, 288);
            stamp(x, y + 2, 227);
            stamp(x, y + 2, 298);
            stamp(x, y + 3, 239);
            stamp(x, y + 4, 252);
        }
    }
}

// Ink only exterior void connected to the texture perimeter. Dark furniture
// and holes inside the playable room keep their authored colours.
void paintFoundation(std::vector<uint8_t>& rgba,int w,int h,int padX,int padY) {
    const int count=w*h;
    std::vector<uint8_t> distance(count,0);
    std::vector<int> exterior;
    auto visit=[&](int i) {
        if(distance[i]) return;
        const auto* px=rgba.data()+4*i;
        if(std::max({px[0],px[1],px[2]})>22) return;
        distance[i]=255;
        exterior.push_back(i);
    };
    for(int x=0;x<w;++x) { visit(x); visit(count-w+x); }
    for(int y=0;y<h;++y) { visit(y*w); visit(y*w+w-1); }
    for(size_t pos=0;pos<exterior.size();++pos) {
        const int i=exterior[pos];
        if(i%w) visit(i-1);
        if(i%w<w-1) visit(i+1);
        if(i>=w) visit(i-w);
        if(i<count-w) visit(i+w);
    }
    if(exterior.empty()) return;
    // Two chamfer passes, weights 3/4, with a soft ambient shadow near walls.
    for(int dir:{1,-1}) {
        for(int i=dir>0?0:count-1; i>=0 && i<count; i+=dir) {
            if(!distance[i]) continue;
            auto check=[&](int j,int weight) {
                distance[i]=uint8_t(std::min(int(distance[i]),distance[j]+weight));
            };
            int x=i%w,prev=i-dir*w;
            if(x-dir>=0 && x-dir<w) check(i-dir,3);
            if(prev<0 || prev>=count) continue;
            check(prev,3);
            if(x>0) check(prev-1,4);
            if(x+1<w) check(prev+1,4);
        }
    }
    auto noise=[](int x,int y) {
        unsigned v=unsigned(x)*747796405u+unsigned(y)*2891336453u;
        v=(v^(v>>16))*2246822519u;
        return int((v^(v>>13))&255);
    };
    for(int i:exterior) {
        // Anchor the courses to the map so changing zoom cannot move the stones.
        const int x=i%w-padX+8192,y=i/w-padY+8192;
        const int row=y/9, xx=x+(row%2)*9+noise(row,1)%5;
        const int u=xx%19,v=y%9;
        const int stone=noise(xx/19,row),grain=noise(x,y);
        const bool joint=!v || !u || ((u==1 || u==18) && (v==1 || v==8));
        int tone=joint ? 26 : 46+stone%12+grain%6;
        if(!joint && (v==1 || u==1)) tone+=11;
        if(!joint && (v==8 || u==18)) tone-=9;
        const int d=distance[i];
        const int gain=(85+std::min(d,36)*4)*(256-std::min(155,d*2/3))/256;
        auto* px=rgba.data()+4*i;
        px[0]=uint8_t(tone*gain/256+5);
        px[1]=uint8_t(tone*gain/347+4);
        px[2]=uint8_t(tone*gain/454+4);
        px[3]=255;
    }
}

} // namespace

bool WorldMap::bakeStaticGround(IRender2D& r, const SpritePack& sprites, int padX, int padY) const {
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

    // Keep authored tiles unchanged. Only the cached texture extends beyond
    // the collision grid. Neighbouring strips come from this map's own palette.
    const int tw = cw + padX * 2, th = ch + padY * 2;
    if (padX || padY) {
        std::vector<uint8_t> extended(size_t(tw) * th * 4);
        // m146 has the same base layer as m2.
        const bool carnia = mapId_ == 2 || mapId_ == 3 || mapId_ == 146;
        const bool sacredTree = mapId_ == 1 && map_.width == 20 && map_.height == 36;
        auto stamp = [&](int x, int y, int id) {
            if (!id || (x >= 0 && x < map_.width)) return;
            if (const auto* img = getLocalTile(id))
                blitRgbaToCanvas(extended, tw, th, *img, padX + x * 16 - img->anchorX,
                                 padY + y * 16 - img->anchorY, false, false);
        };
        // Search the map for a matching run of edge tiles with a visible
        // continuation. A repeated roof gets its gable, not a mirrored wall.
        // Fall back to the outermost tile for an unmatched edge.
        for (int side=0; side<4; ++side) {
            const bool horizontal=side<2;
            if (horizontal && (mapId_==10 || mapId_==68)) continue;
            const int pad=horizontal?padX:padY;
            if (!pad) continue;
            const int extent=horizontal?map_.width:map_.height;
            const int length=horizontal?map_.height:map_.width;
            const int dir=side%2?1:-1, edge=dir>0?extent-1:0;
            if (horizontal && sacredTree) {
                // m1 ends halfway through the cliff and the fallen log. Its
                // sparse decorations aren't present in the base-layer sampler.
                for (int d=0;d<pad;d+=16)
                    for (int y=0;y<length;++y) stamp(edge+dir*(1+d/16),y,60);
                if (dir>0) {
                    // The east 79/84/87 cliff turns into 66/71/77 as on m0.
                    constexpr int east[][2] = {
                        {45,60},{45,53},{45,55},{66,59},{71,50},{77,50},{83,46},
                        {55,60},{59,60},{47,48},{45,45},{45,45},{57,57},
                        {66,60},{78,60},{77,60},{83,60}
                    };
                    for (int i=0;i<17;++i) for (int j=0;j<2;++j)
                        stamp(extent+j,18+i,east[i][j]);
                    stamp(extent,18,67);
                    stamp(extent+1,31,73); stamp(extent+1,32,73); stamp(extent+1,33,86);
                } else {
                    stamp(-1,24,64); stamp(-1,25,74); stamp(-1,26,75);
                    stamp(-1,27,81); stamp(-1,28,86);
                }
                continue;
            }
            if (horizontal && carnia) {
                extendCarniaSide(map_, dir, pad, stamp);
                continue;
            }
            int dark=0;
            for (int i=0;i<length*16;++i) {
                const int rim=dir<0?0:extent*16-1;
                const auto* px=canvas.data()+4*(horizontal?i*cw+rim:rim*cw+i);
                dark+=std::max({px[0],px[1],px[2]})<=22;
            }
            const bool voidEdge=dark>=length*12;
            auto tile=[&](int x,int y) {
                return horizontal?map_.baseTileId(x,y):map_.baseTileId(y,x);
            };
            for (int row=0;row<length;++row) {
                int best=0, sx=edge, sy=row;
                const auto id=tile(edge,row);
                if (voidEdge) {
                    for(int k=0;k<16;++k) for(int d=0;d<pad;++d) {
                        const int dst=dir<0?-1-d:extent*16+d;
                        const int x=horizontal?dst:row*16+k, y=horizontal?row*16+k:dst;
                        extended[4*((y+padY)*tw+x+padX)+3]=255;
                    }
                    continue;
                }
                for (int y=0;y<length && best<20;++y) for (int x=0;x<extent;++x) {
                    if (x==edge || tile(x,y)!=id) continue;
                    int score=0;
                    for (int j=-2;j<=2;++j) {
                        if (row+j<0 || row+j>=length || y+j<0 || y+j>=length) continue;
                        for(int k=0;k<2;++k) {
                            const int from=x-k*dir;
                            if (k>=extent || from<0 || from>=extent) continue;
                            if (tile(edge-k*dir,row+j)==tile(from,y+j)) score+=k?1:3;
                        }
                    }
                    if (score>best) { best=score; sx=x; sy=y; }
                }
                if (best<7) { sx=edge; sy=row; }
                for(int d=0;d<pad;++d) {
                    const int dst=dir<0?-1-d:extent*16+d;
                    const int sample=std::clamp(sx+dir*(1+d/16),0,extent-1);
                    const int src=sample*16+(dir<0?15-d%16:d%16);
                    for(int k=0;k<16;++k) {
                        const int x=horizontal?dst:row*16+k, y=horizontal?row*16+k:dst;
                        const int u=horizontal?src:sy*16+k, v=horizontal?sy*16+k:src;
                        auto* to=extended.data()+4*((y+padY)*tw+x+padX);
                        const auto* from=canvas.data()+4*(v*cw+u);
                        std::copy_n(from,4,to);
                    }
                }
            }
        }
        if (padX && padY) {
            for (int y=0;y<th;++y) if (y<padY || y>=padY+ch) {
                const int source=padY+(y<padY ? (16+y-padY%16)%16 : ch-16+(y-padY-ch)%16);
                for (int x : {0,padX+cw})
                    std::copy_n(extended.data()+4*(source*tw+x),4*padX,extended.data()+4*(y*tw+x));
            }
        }
        // Ruined Village and its northern entrance use the same modular roofs.
        // Complete the missing columns with their own ridge, eaves and facade.
        // The authored area is copied back after all margin-only work below.
        if (padX && (mapId_==10 || mapId_==68)) {
            const int extra=(padX+15)/16;
            for (int x=-extra;x<map_.width+extra;++x)
                for (int y=0;y<map_.height;++y) stamp(x,y,60);
            constexpr int facade[][7]={
                {510,511,511,511,511,512,513},
                {519,520,520,520,520,521,522},
                {528,529,530,531,532,533,534},
                {540,541,542,543,544,545,546},
                {559,560,561,560,562,560,563},
                {569,570,571,570,572,570,573}
            };
            constexpr int gable[][7]={
                {0,0,507,508,509,0,0},
                {0,514,515,516,517,518,0},
                {0,523,524,525,526,527,0},
                {0,535,536,537,538,539,0},
                {0,547,556,557,558,551,0},
                {0,0,566,567,568,0,0}
            };
            for (int edge : {0,int(map_.width)-1}) {
                for (int y=0;y<map_.height;++y) {
                    const int id=map_.baseTileId(edge,y);
                    if (id>=529 && id<=533) {
                        for(int k=0;k<7;++k) {
                            const int x=edge+531-id+k-3;
                            for(int j=0;j<6;++j) stamp(x,y+j-2,facade[j][k]);
                            stamp(x,y+2,k==0?552:k==6?555:k==3?554:553);
                        }
                    }
                    if (id<536 || id>538) continue;
                    int first=y;
                    while(first>0 && map_.baseTileId(edge,first-1)==id-12) --first;
                    for(int k=0;k<7;++k) {
                        const int x=edge+537-id+k-3;
                        stamp(x,first-2,gable[0][k]);
                        stamp(x,first-1,gable[1][k]);
                        for(int r=first;r<y;++r) stamp(x,r,gable[2][k]);
                        for(int j=3;j<6;++j) stamp(x,y+j-3,gable[j][k]);
                        if(k>=2 && k<=4) stamp(x,y+1,546+k);
                    }
                }
            }
        }
        // Continue the forest with the local tree palette. Candidate positions
        // depend on world cells, never on the size of the padded viewport.
        for (int sign : {-1,1}) {
            if (!padX) continue;
            int trees[2]={};
            auto fromEdge=[&](int x) { return sign<0 ? x : map_.width-1-x; };
            for (const auto& f:map_.mapFeatures[0]) {
                if (f.featureId<2 && fromEdge(f.x)<4) ++trees[f.featureId];
            }
            const int id=trees[1]>trees[0]?1:0;
            if (trees[id]<3) continue;
            const auto* tree=getLocalFeat(id);
            if (!tree) continue;
            const bool village=id==1 && (mapId_==10 || mapId_==68);
            const int stride=id==0?std::max(24,tree->width*9/10):96;
            const int rise=std::max(24,stride*4/5);
            const int first=village ? 72 : (tree->width+1)/2;
            const int edge=sign<0?padX:padX+cw;
            auto hash=[&](int col,int row) {
                unsigned v=unsigned(mapId_)*5381u+unsigned(col)*747796405u+
                           unsigned(row)*2891336453u+(sign>0?17u:53u);
                v=(v^(v>>16))*2246822519u;
                return v^(v>>13);
            };

            // Preserve the first strip of cliff/path continuation. Beyond it,
            // sample a repeatable patch of ground found beneath this forest.
            if(!carnia && !sacredTree && id==0 && padX>12) {
                int best=0,tx=0,ty=0;
                for(const auto& f:map_.mapFeatures[0]) {
                    if(f.featureId!=id || fromEdge(f.x)>=5 || f.y>=map_.height || f.x>=map_.width) continue;
                    const auto tile=map_.baseTileId(f.x,f.y);
                    if(!tile) continue;
                    int score=0;
                    for(int y=std::max(0,int(f.y)-1);y<=std::min(int(map_.height)-1,int(f.y)+1);++y)
                        for(int x=std::max(0,int(f.x)-1);x<=std::min(int(map_.width)-1,int(f.x)+1);++x)
                            score+=map_.baseTileId(x,y)==tile;
                    if(score>best) { best=score; tx=f.x; ty=f.y; }
                }
                if(best>=6) for(int y=0;y<th;++y) {
                    const int worldY=y-padY;
                    const int sy=ty*16+((worldY%16+16)%16);
                    // Break the straight cut where a cliff disappears into the
                    // understory. Use world-space dither to retain palette edges.
                    const int start=12+int(hash(1,(worldY+8192)/5)%6);
                    for(int d=start;d<padX;++d) {
                        if(d-start<12 && int(hash(d,worldY)%12)>=d-start) continue;
                        const int x=edge+(sign>0?d:-1-d);
                        const int sx=tx*16+(sign>0?d%16:15-d%16);
                        std::copy_n(canvas.data()+4*(sy*cw+sx),4,extended.data()+4*(y*tw+x));
                    }
                }
            }
            struct Trunk { int x,y; unsigned seed; };
            std::vector<Trunk> grove;
            for(int row=-padY/rise-2;row*rise<ch+padY+tree->height+rise; ++row) {
                for(int col=0;col*stride<padX+tree->width; ++col) {
                    const unsigned v=hash(col,row);
                    const int offset=int((v>>8)%unsigned(stride/2));
                    int distance=first+col*stride+offset-stride/4;
                    if(col==0) distance=first+offset/2;
                    const int y=row*rise+int((v>>16)%unsigned(rise*3/4));
                    if(distance-tree->width/2>=padX || y-tree->anchorY>=ch+padY ||
                       y-tree->anchorY+tree->height<=-padY) continue;
                    const int x=edge+sign*distance;
                    // Adjacent cells can converge. Leave room for the trunk
                    // and allow clearings where the original canopy hangs out.
                    bool crowded=false;
                    if(col==0) for(const auto& f:map_.mapFeatures[0]) {
                        if(f.featureId!=id || fromEdge(f.x)>2) continue;
                        const int dx=distance+fromEdge(f.x)*16+8,dy=y-(f.y*16+8);
                        if(dx*dx+dy*dy<stride*stride*2/3) { crowded=true; break; }
                    }
                    for(auto it=grove.rbegin();!crowded && it!=grove.rend();++it) {
                        const int dx=x-it->x,dy=y-it->y;
                        if(dy>rise*2) break;
                        crowded=dx*dx+dy*dy<stride*stride/3;
                    }
                    if(!crowded) grove.push_back({x,y,v});
                }
            }
            std::sort(grove.begin(),grove.end(),[](const Trunk& a,const Trunk& b){return a.y<b.y;});
            for(const auto& f:grove) {
                const bool flip=(f.seed&1)!=0;
                const int left=f.x-tree->width/2,top=padY+f.y-tree->anchorY;
                // Contact shade from the tree silhouette, compressed onto the ground.
                for(int y=0;y<tree->height;y+=3) for(int x=0;x<tree->width;++x) {
                    const int px=left+x+4,py=padY+f.y+(y-tree->anchorY)/3+3;
                    if(px<0 || px>=tw || py<0 || py>=th) continue;
                    const int sx=flip?tree->width-1-x:x;
                    if(!tree->rgba[4*(y*tree->width+sx)+3]) continue;
                    auto* dst=extended.data()+4*(py*tw+px);
                    for(int c=0;c<3;++c) dst[c]=uint8_t(dst[c]*2/3);
                }
                blitRgbaToCanvas(extended,tw,th,*tree,left,top,flip,false,222+int((f.seed>>3)%35));
            }
        }
        // Finish the 127/128 fallen log above the grass and tree scatter.
        if (sacredTree && padX && std::any_of(map_.layerTiles.begin(),map_.layerTiles.end(),
                [](const auto& t){return t.x==19 && t.y==24 && t.tileId==127;}))
            stamp(map_.width,24,128);
        // Remove all scatter inside the playable map.
        for (int y=0; y<ch; ++y)
            std::copy_n(canvas.data()+4*y*cw,4*cw,extended.data()+4*((y+padY)*tw+padX));
        canvas.swap(extended);
    }

    // Paint on the padded canvas so overhanging artwork keeps its original extent.
    // Pass 2: ShadowTile1 + MapFeature layer 1 (shadow filter)
    for (const auto& t : map_.shadowTiles1) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, tw, th, *img, padX + t.x * 16 - img->anchorX, padY + t.y * 16 - img->anchorY, false, true);
        }
    }
    for (const auto& f : map_.mapFeatures[1]) {
        if (const RgbaImage* img = getLocalFeat(f.featureId)) {
            const int ax = f.flipH ? (img->width - 1 - img->anchorX) : img->anchorX;
            blitRgbaToCanvas(canvas, tw, th, *img, padX + f.x * 16 + 8 - ax, padY + f.y * 16 + 8 - img->anchorY, f.flipH, true);
        }
    }

    // Pass 3: LayerTile decoration overlays
    for (const auto& t : map_.layerTiles) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, tw, th, *img, padX + t.x * 16 - img->anchorX, padY + t.y * 16 - img->anchorY, false, false);
        }
    }

    // Pass 4: ShadowTile2 + MapFeature layer 2 (shadow filter)
    for (const auto& t : map_.shadowTiles2) {
        if (const RgbaImage* img = getLocalTile(t.tileId)) {
            blitRgbaToCanvas(canvas, tw, th, *img, padX + t.x * 16 - img->anchorX, padY + t.y * 16 - img->anchorY, false, true);
        }
    }
    for (const auto& f : map_.mapFeatures[2]) {
        if (const RgbaImage* img = getLocalFeat(f.featureId)) {
            const int ax = f.flipH ? (img->width - 1 - img->anchorX) : img->anchorX;
            blitRgbaToCanvas(canvas, tw, th, *img, padX + f.x * 16 + 8 - ax, padY + f.y * 16 + 8 - img->anchorY, f.flipH, true);
        }
    }

    if (padX || padY) {
        for(int y=0;y<th;++y) for(int x=0;x<tw;++x) {
            const int d=std::max({padX-x, x-padX-cw+1,padY-y,y-padY-ch+1});
            if(d<=0) continue;
            const int shade=256-std::min(112,d*112/144);
            auto* pixel=canvas.data()+4*(y*tw+x);
            for(int c=0;c<3;++c) pixel[c]=uint8_t(pixel[c]*shade/256);
        }
    }
    if (extendEdges_ && (padX || padY)) paintFoundation(canvas,tw,th,padX,padY);
    staticGroundTex_ = r.createTexture(tw,th,canvas.data(),false);
    padX_=padX;
    padY_=padY;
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

// The class selection backdrop is a complete scene, independent of gameplay zoom.
void WorldMap::renderFullGround(IRender2D& r, const SpritePack& sprites, Rect bounds) const {
    if (pendingClear_) clearGpuCache(&r);
    if (map_.baseLayer.empty() || (!staticGroundTex_ && !bakeStaticGround(r,sprites))) return;
    const float w=float(staticGroundW_), h=float(staticGroundH_);
    if (w<=0 || h<=0) return;
    const float fit=std::min(bounds.w/w,bounds.h/h);
    r.drawTexture(staticGroundTex_,{float(padX_),float(padY_),w,h},
        {bounds.x+(bounds.w-w*fit)*.5f,bounds.y+(bounds.h-h*fit)*.5f,w*fit,h*fit},false,{255,255,255,255});
}

void WorldMap::renderGroundLayers(IRender2D& r, const SpritePack& sprites, const ViewportConfig& vp) const {
    if (pendingClear_) {
        clearGpuCache(&r);
    }
    if (map_.width == 0 || map_.height == 0 || map_.baseLayer.empty()) return;
    const WorldView wv = computeWorldView(vp);
    const int px=extendEdges_ ? std::max(0,int(std::ceil((wv.viewW-map_.width*16.f)*.5f))) : 0;
    const int py=extendEdges_ ? std::max(0,int(std::ceil((wv.viewH-map_.height*16.f)*.5f))) : 0;
    if (staticGroundTex_ && (px>padX_ || py>padY_)) {
        r.destroyTexture(staticGroundTex_);
        staticGroundTex_=0;
    }
    if (!staticGroundTex_) bakeStaticGround(r, sprites, px, py);
    if (staticGroundTex_ && extendEdges_) {
        r.drawTexture(staticGroundTex_,{wv.camX+padX_,wv.camY+padY_,wv.viewW,wv.viewH},
                      {0,0,wv.viewW*wv.scale,wv.viewH*wv.scale});
        return;
    }
    if (staticGroundTex_) {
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
            // ceil(view width) can oscillate by a logical pixel as srcX changes.
            const float x = (srcX - wv.camX) * wv.scale, y = (srcY - wv.camY) * wv.scale;
            const bool scaled = wv.pixelsX != 1.f || wv.pixelsY != 1.f;
            const Rect dst = scaled
                ? Rect{wv.snapX(x), wv.snapY(y), wv.snapX(srcW * wv.scale), wv.snapY(srcH * wv.scale)}
                : Rect{std::floor(x), std::floor(y), std::ceil(srcW * wv.scale), std::ceil(srcH * wv.scale)};
            r.drawTexture(staticGroundTex_, {srcX, srcY, srcW, srcH}, dst, false, {255, 255, 255, 255});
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
                                wv.snapX(px - static_cast<float>(ax) * wv.scale),
                                wv.snapY(py - static_cast<float>(meta.ay) * wv.scale),
                                wv.snapX(static_cast<float>(meta.w) * wv.scale),
                                wv.snapY(static_cast<float>(meta.h) * wv.scale),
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
                          {wv.snapX(sx - static_cast<float>(tmeta.ax) * wv.scale),
                           wv.snapY(sy - static_cast<float>(tmeta.ay) * wv.scale),
                           wv.snapX(static_cast<float>(tmeta.w) * wv.scale),
                           wv.snapY(static_cast<float>(tmeta.h) * wv.scale)},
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
                          {wv.snapX(px - static_cast<float>(ax) * wv.scale),
                           wv.snapY(py - static_cast<float>(meta.ay) * wv.scale),
                           wv.snapX(static_cast<float>(meta.w) * wv.scale),
                           wv.snapY(static_cast<float>(meta.h) * wv.scale)},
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
        const float sx = wv.snapX((wp.x - wv.camX) * wv.scale);
        const float sy = wv.snapY((wp.y - wv.camY) * wv.scale);
        r.drawTexture(tex,
                      {0.0f, 0.0f, static_cast<float>(meta.w), static_cast<float>(meta.h)},
                      {wv.snapX(sx - static_cast<float>(meta.ax) * wv.scale),
                       wv.snapY(sy - static_cast<float>(meta.ay) * wv.scale),
                       wv.snapX(static_cast<float>(meta.w) * wv.scale),
                       wv.snapY(static_cast<float>(meta.h) * wv.scale)},
                      false, {255, 255, 255, kAlpha[t]}, kAdditive[t]);
    }
}

} // namespace inotia3::native
