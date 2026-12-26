#include "ground_loot.hpp"
#include "game_database.hpp"

#include <limits>

namespace inotia3::native {

void GroundLootSystem::clearAll() {
    for (auto& d : drops_) d = GroundDrop{};
    for (auto& t : tombstones_) t = DeadMercTombstone{};
    for (auto& m : messages_) m = LootPickupMsg{};
    nextSeq_ = 1u;
}

void GroundLootSystem::clearMapDrops() {
    // 1:1 MAPITEMSYSTEM_Unload @ 0x093ec8: clear transient map drops & pickup messages,
    // preserving dead mercenary tombstones per mapId.
    for (auto& d : drops_) d = GroundDrop{};
    for (auto& m : messages_) m = LootPickupMsg{};
}

size_t GroundLootSystem::allocateDropSlot() {
    // 1:1 MAPITEMSYSTEM_AllocateSlot @ 0x093b40 + MAPITEMSYSTEM_GetOldestSlot @ 0x093a38
    size_t oldestIdx = 0;
    uint32_t oldestSeq = std::numeric_limits<uint32_t>::max();
    for (size_t i = 0; i < kMaxMapDrops; ++i) {
        if (!drops_[i].active) return i;
        if (drops_[i].seq < oldestSeq) {
            oldestSeq = drops_[i].seq;
            oldestIdx = i;
        }
    }
    return oldestIdx;
}

bool GroundLootSystem::spawnDrop(uint16_t itemId, uint16_t count, Vec2 pos, bool stackable) {
    if (itemId == 0 || count == 0 || GameDatabase::isBackpackItem(itemId)) return false;
    if (stackable) {
        const size_t idx = allocateDropSlot();
        drops_[idx] = {true, itemId, count, pos, nextSeq_++, false, 0};
        return true;
    }
    for (uint16_t k = 0; k < count; ++k) {
        const size_t idx = allocateDropSlot();
        const float ox = static_cast<float>((k % 3) - 1) * 4.0f;
        const float oy = static_cast<float>((k / 3) % 3) * 3.0f;
        drops_[idx] = {true, itemId, 1, {pos.x + ox, pos.y + oy}, nextSeq_++, false, 0};
    }
    return true;
}

bool GroundLootSystem::spawnGoldDrop(int32_t amount, Vec2 pos) {
    if (amount <= 0) return false;
    for (auto& d : drops_) {
        if (!d.active || !d.isGold) continue;
        const float dx = d.pos.x - pos.x;
        const float dy = d.pos.y - pos.y;
        if (dx * dx + dy * dy <= 14.0f * 14.0f) {
            d.goldAmount += amount;
            return true;
        }
    }
    const size_t idx = allocateDropSlot();
    drops_[idx] = {true, 0, 1, pos, nextSeq_++, true, amount};
    return true;
}

bool GroundLootSystem::addDeadMercenary(int mapId, int8_t mercSlot, Vec2 pos) {
    if (mercSlot < 0) return false;
    for (auto& t : tombstones_) {
        if (t.active && t.mercSlot == mercSlot) {
            t.mapId = mapId;
            t.pos = pos;
            return true;
        }
    }
    for (auto& t : tombstones_) {
        if (!t.active) {
            t = {true, mapId, mercSlot, pos};
            return true;
        }
    }
    tombstones_[0] = {true, mapId, mercSlot, pos};
    return true;
}

bool GroundLootSystem::findDeadMercenary(int mapId, int8_t mercSlot, Vec2& outPos) const {
    for (const auto& t : tombstones_) {
        if (t.active && t.mapId == mapId && t.mercSlot == mercSlot) {
            outPos = t.pos;
            return true;
        }
    }
    return false;
}

bool GroundLootSystem::removeDeadMercenary(int mapId, int8_t mercSlot) {
    for (auto& t : tombstones_) {
        if (t.active && t.mapId == mapId && t.mercSlot == mercSlot) {
            t = DeadMercTombstone{};
            return true;
        }
    }
    return false;
}

void GroundLootSystem::removeDeadMercenaryAnyMap(int8_t mercSlot) {
    for (auto& t : tombstones_) {
        if (t.active && t.mercSlot == mercSlot) {
            t = DeadMercTombstone{};
        }
    }
}

bool GroundLootSystem::tryPickupNearest(Vec2 heroPos, float radiusPx, GroundDrop& outDrop) {
    const float rSq = radiusPx * radiusPx;
    int bestIdx = -1;
    float bestDSq = rSq + 1.0f;
    for (size_t i = 0; i < kMaxMapDrops; ++i) {
        if (!drops_[i].active) continue;
        const float dx = drops_[i].pos.x - heroPos.x;
        const float dy = drops_[i].pos.y - heroPos.y;
        const float dSq = dx * dx + dy * dy;
        if (dSq <= rSq && dSq < bestDSq) {
            bestDSq = dSq;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx < 0) return false;
    outDrop = drops_[static_cast<size_t>(bestIdx)];
    drops_[static_cast<size_t>(bestIdx)] = GroundDrop{};
    return true;
}

void GroundLootSystem::pushPickupMsg(const std::string& msg, float ttl) {
    if (msg.empty()) return;
    size_t bestIdx = 0;
    float minTtl = std::numeric_limits<float>::max();
    for (size_t i = 0; i < kMaxLootMsgs; ++i) {
        if (!messages_[i].active) {
            bestIdx = i;
            break;
        }
        if (messages_[i].ttl < minTtl) {
            minTtl = messages_[i].ttl;
            bestIdx = i;
        }
    }
    messages_[bestIdx] = {true, msg, ttl};
}

void GroundLootSystem::tick(float dt) {
    for (auto& m : messages_) {
        if (!m.active) continue;
        m.ttl -= dt;
        if (m.ttl <= 0.0f) {
            m.active = false;
            m.text.clear();
        }
    }
}

size_t GroundLootSystem::activeDropCount() const {
    size_t n = 0;
    for (const auto& d : drops_) {
        if (d.active) ++n;
    }
    return n;
}

} // namespace inotia3::native
