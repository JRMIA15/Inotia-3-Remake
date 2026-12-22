#include "collision.hpp"

#include <algorithm>
#include <cmath>

namespace inotia3::native {

bool CollisionGrid::isTileBlocked(int tx, int ty) const {
    if (!map_ || map_->width == 0 || map_->height == 0) return false;
    if (tx < 0 || ty < 0 || tx >= map_->width || ty >= map_->height) return true;
    return map_->isBlocked(tx, ty);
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

Vec2 CollisionGrid::moveWithSlide(Vec2 pos, Vec2 delta) const {
    Vec2 next = pos;
    Vec2 tryX = clampToMap({pos.x + delta.x, pos.y});
    if (isWalkable(tryX.x, tryX.y)) {
        next.x = tryX.x;
    } else if (std::abs(delta.x) > 0.01f && std::abs(delta.y) <= 0.01f) {
        // 1:1 CHAR_MoveAsBlock corner-assist nudging when pushing purely horizontally
        const float nudge = std::min(6.0f, std::abs(delta.x) * 1.25f);
        for (float sy : {-nudge, nudge}) {
            Vec2 alt = clampToMap({pos.x + delta.x, pos.y + sy});
            if (isWalkable(alt.x, alt.y)) {
                next.y = clampToMap({pos.x, pos.y + sy}).y;
                break;
            }
        }
    }
    Vec2 tryY = clampToMap({next.x, pos.y + delta.y});
    if (isWalkable(tryY.x, tryY.y)) {
        next.y = tryY.y;
    } else if (std::abs(delta.y) > 0.01f && std::abs(delta.x) <= 0.01f) {
        // 1:1 CHAR_MoveAsBlock corner-assist nudging when pushing purely vertically
        const float nudge = std::min(6.0f, std::abs(delta.y) * 1.25f);
        for (float sx : {-nudge, nudge}) {
            Vec2 alt = clampToMap({next.x + sx, pos.y + delta.y});
            if (isWalkable(alt.x, alt.y)) {
                next.x = clampToMap({next.x + sx, pos.y}).x;
                break;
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
