#pragma once

#include "game_database.hpp"
#include "../combat/shortcut_bar.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace inotia3::native {

struct ItemOption {
    uint8_t grade = 0;    // 0..3 (bits 6..7 of legacy header)
    uint8_t optType = 0;  // 0..63 (bits 0..5 of legacy header)
    uint16_t optValue = 0;
};

struct ItemStack {
    static constexpr size_t kMaxItemOptions = 4;

    uint16_t itemId = 0;
    int count = 0;
    uint64_t uid = 0;
    uint8_t grade = 0;
    uint8_t enchantLevel = 0;
    uint8_t optionCount = 0;
    std::array<ItemOption, kMaxItemOptions> options{};
    uint32_t metaBits = 0; // lower 8 bits carry mercenary soul class / flags

    bool hasCustomRoll() const {
        return grade > 0 || enchantLevel > 0 || optionCount > 0 || metaBits != 0;
    }

    uint32_t packLegacyFlags() const {
        const uint32_t clampedCount = static_cast<uint32_t>(count < 0 ? 0 : (count > 127 ? 127 : count));
        return (metaBits & 0xFFu) |
               ((static_cast<uint32_t>(grade) & 0x0Fu) << 16) |
               ((static_cast<uint32_t>(enchantLevel) & 0x1Fu) << 20) |
               (clampedCount << 25);
    }

    void unpackLegacyFlags(uint32_t packed) {
        metaBits = packed & 0xFFu;
        grade = static_cast<uint8_t>((packed >> 16) & 0x0Fu);
        enchantLevel = static_cast<uint8_t>((packed >> 20) & 0x1Fu);
        count = static_cast<int>((packed >> 25) & 0x7Fu);
    }
};

class Inventory {
public:
    // Physical 5 x 16 layout. Unlocked capacity is still a port policy.
    static constexpr int kBagPageSize = 16;
    static constexpr int kBagPages = 5;
    static constexpr int kNormalSlots = (kBagPages - 1) * kBagPageSize;
    static constexpr int kQuestSlots = kBagPageSize;
    static constexpr int kMaxBagSlots = kNormalSlots + kQuestSlots;
    void bindDatabase(const GameDatabase& db);
    int usedSlots(bool quest) const;
    int bagIndexForCell(int cell) const;
    bool questSlot(uint16_t id) const;
private:
    const GameDatabase* database_ = nullptr; // owned by GameApp, never serialized
public:
    static constexpr int kMaxStorageSlots = 40;
    static constexpr int kMaxStackSize = 99;
    static constexpr int kEquipSlots = 8;
    static constexpr int kShortcutSlots = static_cast<int>(ShortcutBar{}.size()); // Page A (0..5) + Page B (6..11)

    int gold = 100;
    std::vector<ItemStack> bag;
    std::vector<ItemStack> storage;
    std::array<std::array<uint16_t, kEquipSlots>, 3> equipped{};
    std::array<std::array<ItemStack, kEquipSlots>, 3> equippedItems{};
    ShortcutBar shortcuts{};

    bool addItem(uint16_t itemId, int count = 1, const GameDatabase* db = nullptr);
    bool addItemStack(const ItemStack& st, const GameDatabase* db = nullptr);
    bool depositToStorage(int bagIdx);
    bool withdrawFromStorage(int storageIdx);
    bool removeItem(uint16_t itemId, int count = 1);
    bool removeBagIndex(int bagIdx, int count = 1);
    int itemCount(uint16_t itemId) const;
    bool equipBagIndex(int partyIdx, int bagIdx, int classId, const GameDatabase& db, int explicitSlot = -1);
    bool equipItem(int partyIdx, uint16_t itemId, const GameDatabase& db);
    bool unequipSlot(int partyIdx, int slot0to7);
    void computeGearBonuses(int partyIdx, const GameDatabase& db, int& outDmg, int& outDef, int& outMagDef) const;
    void bindShortcut(int slot0to11, uint8_t kind, uint16_t id);
    void tickCooldowns(float dt);

    static uint64_t nextItemUid(uint32_t& rng);
    static uint8_t rollItemGrade(uint16_t itemId, uint8_t dropTier, const GameDatabase& db, uint32_t& rng);
    static void rollItemOptions(ItemStack& item, const GameDatabase& db, uint32_t& rng);
    static bool enchantItem(ItemStack& item, const GameDatabase& db, uint32_t& rng, bool blessedScroll = false);
};

} // namespace inotia3::native
