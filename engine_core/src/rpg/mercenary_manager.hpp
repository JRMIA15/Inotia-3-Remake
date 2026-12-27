#pragma once

#include "entity.hpp"
#include "game_database.hpp"
#include "inventory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace inotia3::native {

/// 1:1 MERCENARYSYSTEM_Create @ 0x09461c (16 total slots: 1 hero + 15 reserve wait room).
class MercenaryManager {
public:
    static constexpr size_t kMaxReserveSlots = 15; // 0x10 - 1

    struct ReserveMercenary {
        bool occupied = false;
        bool blessed = false;
        Entity entity{};
        std::array<uint16_t, Inventory::kEquipSlots> equipped{};
        std::array<ItemStack, Inventory::kEquipSlots> equippedItems{};
    };

    void clear();
    size_t occupiedCount() const;
    bool isWaitRoomFull() const;

    /// 1:1 MERCENARYSYSTEM_ProduceCharacter @ 0x094de4. Returns reserve index [0..14] or -1 if full.
    int recruitFromSoul(const ItemStack& soulItem, int heroLevel, const GameDatabase& db, uint32_t& rng);

    /// Swaps reserve slot [0..14] with active party slot 1 or 2.
    bool swapWithParty(int reserveIdx, int partySlot1or2,
                       std::array<Entity, 3>& party,
                       std::array<bool, 3>& partyPresent,
                       Inventory& inv,
                       const GameDatabase& db);

    bool dismiss(int reserveIdx);

    const std::array<ReserveMercenary, kMaxReserveSlots>& reserveSlots() const { return reserve_; }
    std::array<ReserveMercenary, kMaxReserveSlots>& reserveSlotsMutable() { return reserve_; }

private:
    std::array<ReserveMercenary, kMaxReserveSlots> reserve_{};
};

} // namespace inotia3::native
