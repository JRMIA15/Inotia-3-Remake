#pragma once

#include "asset_formats.hpp"
#include "engine_types.hpp"

namespace inotia3::native {

class CollisionGrid {
public:
    static constexpr int kTilePx = 16;

    void bindMap(const MapData* map) { map_ = map; }
    bool isTileBlocked(int tx, int ty) const;
    bool isProjectileBlocked(int tx, int ty) const;
    bool isWalkable(float px, float py) const;
    bool isBlockedByMapFeature(Vec2 from, Vec2 to) const;
    bool clearWalkSegment(Vec2 from,Vec2 to) const;
    bool hasLineOfSight(Vec2 from, Vec2 to) const;
    Vec2 clampToMap(Vec2 pos) const;
    Vec2 moveWithSlide(Vec2 pos, Vec2 delta) const;
    Vec2 findNearestWalkable(Vec2 pos, int maxRadiusTiles = 8) const;

private:
    const MapData* map_ = nullptr;
};

} // namespace inotia3::native
