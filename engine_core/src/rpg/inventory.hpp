#pragma once

#include "game_database.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace inotia3::native {

struct ItemStack {
    uint16_t itemId = 0;
    int count = 0;
};

struct ShortcutEntry {
    uint8_t kind = 0; // 0=empty, 1=skill, 2=item
    uint16_t id = 0;
    float cooldownSec = 0.0f;
    float maxCooldownSec = 0.0f;
};

class Inventory {
public:
    static constexpr int kMaxBagSlots = 40;
    static constexpr int kEquipSlots = 8;
    static constexpr int kShortcutSlots = 12; // Page A (0..5) + Page B (6..11)

    int gold = 100;
    std::vector<ItemStack> bag;
    std::array<std::array<uint16_t, kEquipSlots>, 3> equipped{};
    std::array<ShortcutEntry, kShortcutSlots> shortcuts{};

    bool addItem(uint16_t itemId, int count = 1);
    bool removeItem(uint16_t itemId, int count = 1);
    int itemCount(uint16_t itemId) const;
    bool equipItem(int partyIdx, uint16_t itemId, const GameDatabase& db);
    bool unequipSlot(int partyIdx, int slot0to7);
    void computeGearBonuses(int partyIdx, const GameDatabase& db, int& outDmg, int& outDef, int& outMagDef) const;
    void bindShortcut(int slot0to11, uint8_t kind, uint16_t id);
    void tickCooldowns(float dt);
};

} // namespace inotia3::native
