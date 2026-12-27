#include "collision.hpp"

#include <algorithm>
#include <cmath>

namespace inotia3::native {

bool CollisionGrid::isTileBlocked(int tx, int ty) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return false;
    if (tx < 0 || ty < 0 || tx >= map_->width || ty >= map_->height) return true;
    return map_->isBlocked(tx, ty);
}

bool CollisionGrid::isProjectileBlocked(int tx, int ty) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return false;
    if (tx < 0 || ty < 0 || tx >= map_->width || ty >= map_->height) return true;
    if (!map_->isBlocked(tx, ty)) return false;
    // Verified across all 222 m*.dat maps: cliffs/mountains/rising ground/water/swamps
    // allow ranged projectiles to pass over; solid walls outside these ranges block.
    const uint16_t tid = map_->baseTileId(tx, ty);
    if (tid <= 0x0BFu ||
        (tid >= 0x340u && tid <= 0x35Fu) ||
        (tid >= 0x3C0u && tid <= 0x3D4u) ||
        (tid >= 0x410u && tid <= 0x43Fu)) {
        return false;
    }
    return true;
}

bool CollisionGrid::isWalkable(float px, float py) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return true;
    const float half = 6.0f;
    const float xs[2] = {px - half, px + half};
    const float ys[2] = {py - half, py + half};
    for (float cy : ys) {
        int ty = static_cast<int>(std::floor(cy / kTilePx));
        for (float cx : xs) {
            int tx = static_cast<int>(std::floor(cx / kTilePx));
            if (isTileBlocked(tx, ty)) return false;
        }
    }
    return true;
}

Vec2 CollisionGrid::clampToMap(Vec2 pos) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return pos;
    float maxX = static_cast<float>(map_->width * kTilePx - 8);
    float maxY = static_cast<float>(map_->height * kTilePx - 8);
    return {std::clamp(pos.x, 8.0f, maxX), std::clamp(pos.y, 8.0f, maxY)};
}

bool CollisionGrid::isBlockedByMapFeature(Vec2 from, Vec2 to) const {
    // 1:1 CHAR_IsBlockedFromMapFeature @ 0x075118 + UTIL_IsBlockedAsBlock @ 0x0b1efa:
    // Layer 0 only, radius 16px, block only when moving closer to prop center so entities never get trapped.
    if (!map_ || map_->mapFeatures[0].empty()) return false;
    constexpr float kBlockRadiusSq = 16.0f * 16.0f;
    for (const auto& f : map_->mapFeatures[0]) {
        const float fx = static_cast<float>(f.x * kTilePx + 8);
        const float fy = static_cast<float>(f.y * kTilePx + 8);
        const float fdx = from.x - fx;
        const float fdy = from.y - fy;
        const float tdx = to.x - fx;
        const float tdy = to.y - fy;
        const float curD2 = fdx * fdx + fdy * fdy;
        const float nextD2 = tdx * tdx + tdy * tdy;
        if (nextD2 < curD2 && nextD2 < kBlockRadiusSq) {
            return true;
        }
    }
    return false;
}

bool CollisionGrid::clearWalkSegment(Vec2 from, Vec2 to) const {
    const float dx=to.x-from.x,dy=to.y-from.y;
    const int n=std::max(1,int(std::ceil(std::max(std::abs(dx),std::abs(dy))/4)));
    Vec2 prev=from;
    for (int i=1;i<=n;++i) {
        Vec2 p{from.x+dx*i/n,from.y+dy*i/n};
        if (!isWalkable(p.x,p.y) || isBlockedByMapFeature(prev,p)) return false;
        prev=p;
    }
    return true;
}

bool CollisionGrid::hasLineOfSight(Vec2 from, Vec2 to) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return true;
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) return true;
    const int steps = std::max(1, static_cast<int>(std::ceil(len / 4.0f)));
    for (int i = 1; i < steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const int tx = static_cast<int>(std::floor((from.x + dx * t) / kTilePx));
        const int ty = static_cast<int>(std::floor((from.y + dy * t) / kTilePx));
        if (isProjectileBlocked(tx, ty)) return false;
    }
    return true;
}

Vec2 CollisionGrid::moveWithSlide(Vec2 pos, Vec2 delta) const {
    Vec2 next = pos;
    Vec2 tryX = clampToMap({pos.x + delta.x, pos.y});
    if (isWalkable(tryX.x, tryX.y) && !isBlockedByMapFeature(pos, tryX)) {
        next.x = tryX.x;
    } else if (std::abs(delta.x) > 0.01f && std::abs(delta.y) <= 0.01f) {
        // 1:1 CHAR_MoveAsBlock corner-assist nudging when pushing purely horizontally
        const float nudge = std::min(6.0f, std::abs(delta.x) * 1.25f);
        for (float sy : {-nudge, nudge}) {
            Vec2 alt = clampToMap({pos.x + delta.x, pos.y + sy});
            if (isWalkable(alt.x, alt.y) && !isBlockedByMapFeature(pos, alt)) {
                Vec2 stepY = clampToMap({pos.x, pos.y + sy});
                if (!isBlockedByMapFeature(pos, stepY)) {
                    next.y = stepY.y;
                    break;
                }
            }
        }
    }
    if (std::abs(delta.y) > 0.0001f) {
        Vec2 tryY = clampToMap({next.x, next.y + delta.y});
        if (isWalkable(tryY.x, tryY.y) && !isBlockedByMapFeature(next, tryY)) {
            next.y = tryY.y;
        } else if (std::abs(delta.y) > 0.01f && std::abs(delta.x) <= 0.01f) {
            // 1:1 CHAR_MoveAsBlock corner-assist nudging when pushing purely vertically
            const float nudge = std::min(6.0f, std::abs(delta.y) * 1.25f);
            for (float sx : {-nudge, nudge}) {
                Vec2 alt = clampToMap({next.x + sx, next.y + delta.y});
                if (isWalkable(alt.x, alt.y) && !isBlockedByMapFeature(next, alt)) {
                    Vec2 stepX = clampToMap({next.x + sx, next.y});
                    if (!isBlockedByMapFeature(next, stepX)) {
                        next.x = stepX.x;
                        break;
                    }
                }
            }
        }
    }
    return next;
}

Vec2 CollisionGrid::findNearestWalkable(Vec2 pos, int maxRadiusTiles) const {
    if (isWalkable(pos.x, pos.y)) return clampToMap(pos);
    int cx = static_cast<int>(std::floor(pos.x / kTilePx));
    int cy = static_cast<int>(std::floor(pos.y / kTilePx));
    for (int r = 1; r <= maxRadiusTiles; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::abs(dx) != r && std::abs(dy) != r) continue;
                int tx = cx + dx;
                int ty = cy + dy;
                if (!isTileBlocked(tx, ty)) {
                    return {static_cast<float>(tx * kTilePx + 8), static_cast<float>(ty * kTilePx + 8)};
                }
            }
        }
    }
    return clampToMap(pos);
}

} // namespace inotia3::native
