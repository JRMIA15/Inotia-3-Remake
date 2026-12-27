#pragma once

#include "engine_types.hpp"
#include "inventory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace inotia3::native {

struct GroundDrop {
    bool active = false;
    uint16_t itemId = 0;
    uint16_t count = 1;
    Vec2 pos{};
    uint32_t seq = 0;
    bool isGold = false;
    int32_t goldAmount = 0;
    ItemStack original{}; // Only manual drops carry a rolled instance.
    bool waitForExit = false;
    float pickupDelay = 0;
};

struct DeadMercTombstone {
    bool active = false;
    int mapId = -1;
    int8_t mercSlot = -1;
    Vec2 pos{};
};

struct LootPickupMsg {
    bool active = false;
    std::string text;
    float ttl = 0.0f;
};

/// 1:1 cleanroom port of libgame.so MAPITEMSYSTEM_* (fixed-size zero-alloc pool).
class GroundLootSystem {
public:
    static constexpr size_t kMaxMapDrops = 16;          // MAPITEMSYSTEM_Create @ 0x093fa4
    // The second half is reserved for exact stacks dropped by the player.
    static constexpr size_t kTotalSlots = kMaxMapDrops * 2;
    static constexpr uint16_t kDeadMercenaryItemId = 0x022Fu; // 559, AddDeadMercenary @ 0x093e88
    static constexpr size_t kMaxTombstones = 8;
    static constexpr size_t kMaxLootMsgs = 6;

    void clearAll();
    void clearMapDrops();

    bool dropFromBag(Inventory& bag,int index,int count,Vec2 pos);
    void restorePickup(const GroundDrop& drop);
    bool spawnDrop(uint16_t itemId, uint16_t count, Vec2 pos, bool stackable = true);
    bool spawnGoldDrop(int32_t amount, Vec2 pos);
    bool addDeadMercenary(int mapId, int8_t mercSlot, Vec2 pos);
    bool findDeadMercenary(int mapId, int8_t mercSlot, Vec2& outPos) const;
    bool removeDeadMercenary(int mapId, int8_t mercSlot);
    void removeDeadMercenaryAnyMap(int8_t mercSlot);
    bool tryPickupNearest(Vec2 heroPos, float radiusPx, GroundDrop& outDrop);

    void pushPickupMsg(const std::string& msg, float ttl = 2.0f);
    void tick(float dt);

    size_t activeDropCount() const;
    const std::array<GroundDrop, kTotalSlots>& drops() const { return drops_; }
    const std::array<DeadMercTombstone, kMaxTombstones>& tombstones() const { return tombstones_; }
    const std::array<LootPickupMsg, kMaxLootMsgs>& messages() const { return messages_; }

private:
    std::array<GroundDrop, kTotalSlots> drops_{};
    std::array<DeadMercTombstone, kMaxTombstones> tombstones_{};
    std::array<LootPickupMsg, kMaxLootMsgs> messages_{};
    uint32_t nextSeq_ = 1u;

    size_t allocateDropSlot();
};

} // namespace inotia3::native
