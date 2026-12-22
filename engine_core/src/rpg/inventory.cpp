#include "inventory.hpp"

#include <algorithm>

namespace inotia3::native {

bool Inventory::addItem(uint16_t itemId, int count) {
    if (itemId == 0 || count <= 0) return false;
    for (auto& s : bag) {
        if (s.itemId == itemId) {
            s.count = std::min(999, s.count + count);
            return true;
        }
    }
    if (static_cast<int>(bag.size()) >= kMaxBagSlots) return false;
    bag.push_back({itemId, std::min(999, count)});
    return true;
}

bool Inventory::removeItem(uint16_t itemId, int count) {
    if (count <= 0) return true;
    for (size_t i = 0; i < bag.size(); ++i) {
        if (bag[i].itemId == itemId) {
            if (bag[i].count < count) return false;
            bag[i].count -= count;
            if (bag[i].count == 0) bag.erase(bag.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

int Inventory::itemCount(uint16_t itemId) const {
    for (const auto& s : bag) {
        if (s.itemId == itemId) return s.count;
    }
    return 0;
}

bool Inventory::equipItem(int partyIdx, uint16_t itemId, const GameDatabase& db) {
    if (partyIdx < 0 || partyIdx >= 3) return false;
    int slot = db.itemEquipSlot(itemId);
    if (slot < 0 || slot >= kEquipSlots) return false;
    if (!removeItem(itemId, 1)) return false;
    uint16_t old = equipped[partyIdx][slot];
    equipped[partyIdx][slot] = itemId;
    if (old != 0) addItem(old, 1);
    return true;
}

bool Inventory::unequipSlot(int partyIdx, int slot0to7) {
    if (partyIdx < 0 || partyIdx >= 3 || slot0to7 < 0 || slot0to7 >= kEquipSlots) return false;
    uint16_t old = equipped[partyIdx][slot0to7];
    if (old == 0) return false;
    if (!addItem(old, 1)) return false;
    equipped[partyIdx][slot0to7] = 0;
    return true;
}

void Inventory::computeGearBonuses(int partyIdx, const GameDatabase& db, int& outDmg, int& outDef, int& outMagDef) const {
    outDmg = outDef = outMagDef = 0;
    if (partyIdx < 0 || partyIdx >= 3) return;
    for (uint16_t id : equipped[partyIdx]) {
        if (id == 0) continue;
        int d = 0, md = 0;
        int atk = db.itemBasePower(id, d, md);
        outDmg += atk;
        outDef += d;
        outMagDef += md;
    }
}

void Inventory::bindShortcut(int slot0to11, uint8_t kind, uint16_t id) {
    if (slot0to11 < 0 || slot0to11 >= kShortcutSlots) return;
    shortcuts[slot0to11] = {kind, id, 0.0f, 0.0f};
}

void Inventory::tickCooldowns(float dt) {
    for (auto& sc : shortcuts) {
        if (sc.cooldownSec > 0.0f) sc.cooldownSec = std::max(0.0f, sc.cooldownSec - dt);
    }
}

} // namespace inotia3::native
