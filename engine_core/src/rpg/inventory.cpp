#include "inventory.hpp"

#include <algorithm>

namespace inotia3::native {

namespace {

uint32_t nextRng(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

} // namespace

bool Inventory::addItem(uint16_t itemId, int count) {
    if (itemId == 0 || count <= 0) return false;
    for (auto& s : bag) {
        if (s.itemId == itemId && !s.hasCustomRoll()) {
            s.count = std::min(999, s.count + count);
            return true;
        }
    }
    if (static_cast<int>(bag.size()) >= kMaxBagSlots) return false;
    ItemStack st;
    st.itemId = itemId;
    st.count = std::min(999, count);
    bag.push_back(st);
    return true;
}

bool Inventory::addItemStack(const ItemStack& st) {
    if (st.itemId == 0 || st.count <= 0) return false;
    if (!st.hasCustomRoll()) {
        return addItem(st.itemId, st.count);
    }
    if (static_cast<int>(bag.size()) >= kMaxBagSlots) return false;
    ItemStack copy = st;
    copy.count = std::min(999, copy.count);
    bag.push_back(copy);
    return true;
}

bool Inventory::depositToStorage(int bagIdx) {
    if (bagIdx < 0 || static_cast<size_t>(bagIdx) >= bag.size()) return false;
    ItemStack& src = bag[static_cast<size_t>(bagIdx)];
    if (src.itemId == 0 || src.count <= 0) return false;
    bool movedAny = false;
    if (!src.hasCustomRoll()) {
        for (auto& s : storage) {
            if (s.itemId == src.itemId && !s.hasCustomRoll() && s.count < 999) {
                const int canAdd = std::min(src.count, 999 - s.count);
                s.count += canAdd;
                src.count -= canAdd;
                movedAny = true;
                if (src.count == 0) {
                    bag.erase(bag.begin() + static_cast<long>(bagIdx));
                    return true;
                }
            }
        }
    }
    if (static_cast<int>(storage.size()) >= kMaxStorageSlots) return movedAny;
    storage.push_back(src);
    bag.erase(bag.begin() + static_cast<long>(bagIdx));
    return true;
}

bool Inventory::withdrawFromStorage(int storageIdx) {
    if (storageIdx < 0 || static_cast<size_t>(storageIdx) >= storage.size()) return false;
    ItemStack& src = storage[static_cast<size_t>(storageIdx)];
    if (src.itemId == 0 || src.count <= 0) return false;
    bool movedAny = false;
    if (!src.hasCustomRoll()) {
        for (auto& s : bag) {
            if (s.itemId == src.itemId && !s.hasCustomRoll() && s.count < 999) {
                const int canAdd = std::min(src.count, 999 - s.count);
                s.count += canAdd;
                src.count -= canAdd;
                movedAny = true;
                if (src.count == 0) {
                    storage.erase(storage.begin() + static_cast<long>(storageIdx));
                    return true;
                }
            }
        }
    }
    if (static_cast<int>(bag.size()) >= kMaxBagSlots) return movedAny;
    bag.push_back(src);
    storage.erase(storage.begin() + static_cast<long>(storageIdx));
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
    int foundIdx = -1;
    for (size_t i = 0; i < bag.size(); ++i) {
        if (bag[i].itemId == itemId && bag[i].count > 0) {
            foundIdx = static_cast<int>(i);
            break;
        }
    }
    if (foundIdx < 0) return false;

    ItemStack incoming = bag[static_cast<size_t>(foundIdx)];
    incoming.count = 1;
    bag[static_cast<size_t>(foundIdx)].count -= 1;
    if (bag[static_cast<size_t>(foundIdx)].count <= 0) {
        bag.erase(bag.begin() + static_cast<long>(foundIdx));
    }

    ItemStack oldStack = equippedItems[partyIdx][slot];
    uint16_t oldId = equipped[partyIdx][slot];
    equipped[partyIdx][slot] = itemId;
    equippedItems[partyIdx][slot] = incoming;
    if (oldId != 0) {
        oldStack.itemId = oldId;
        oldStack.count = 1;
        addItemStack(oldStack);
    }
    return true;
}

bool Inventory::unequipSlot(int partyIdx, int slot0to7) {
    if (partyIdx < 0 || partyIdx >= 3 || slot0to7 < 0 || slot0to7 >= kEquipSlots) return false;
    uint16_t old = equipped[partyIdx][slot0to7];
    if (old == 0) return false;
    ItemStack oldStack = equippedItems[partyIdx][slot0to7];
    oldStack.itemId = old;
    oldStack.count = 1;
    if (!addItemStack(oldStack)) return false;
    equipped[partyIdx][slot0to7] = 0;
    equippedItems[partyIdx][slot0to7] = ItemStack{};
    return true;
}

void Inventory::computeGearBonuses(int partyIdx, const GameDatabase& db, int& outDmg, int& outDef, int& outMagDef) const {
    outDmg = outDef = outMagDef = 0;
    if (partyIdx < 0 || partyIdx >= 3) return;
    for (int s = 0; s < kEquipSlots; ++s) {
        uint16_t id = equipped[partyIdx][s];
        if (id == 0) continue;
        const ItemStack& inst = equippedItems[partyIdx][s];
        const uint8_t grade = (inst.itemId == id && inst.hasCustomRoll()) ? inst.grade : 2u;
        const uint8_t ench = (inst.itemId == id && inst.hasCustomRoll()) ? inst.enchantLevel : 0u;
        if (s == 6) {
            outDmg += db.itemWeaponDamage(id, grade, ench);
        }
        int md = 0;
        outDef += db.itemArmorDefense(id, grade, ench, &md);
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

uint64_t Inventory::nextItemUid(uint32_t& rng) {
    uint64_t hi = static_cast<uint64_t>(nextRng(rng));
    uint64_t lo = static_cast<uint64_t>(nextRng(rng));
    uint64_t uid = (hi << 32) | lo;
    return uid == 0 ? 1u : uid;
}

uint8_t Inventory::rollItemGrade(uint16_t itemId, uint8_t dropTier, const GameDatabase& db, uint32_t& rng) {
    // 1:1 ITEMSYSTEM_ApplyGrade @ 0x08d64c: weapons (bit 1) & armor (bit 2) only
    const uint8_t clsFlags = db.itemClassFlags(itemId);
    if ((clsFlags & 0x06u) == 0u) return 0;
    const GameTable* tGrade = db.table(TableId::ITEMGRADEBASE);
    if (!tGrade || tGrade->rowSize < 7 || tGrade->rowCount == 0) return 0;
    const uint8_t tier = (dropTier > 3u) ? 3u : dropTier;
    const int roll = static_cast<int>(nextRng(rng) % 100u);
    int accum = 0;
    for (uint32_t g = 0; g < tGrade->rowCount && g < 6u; ++g) {
        const uint8_t weight = tGrade->data[static_cast<size_t>(g) * tGrade->rowSize + 3u + tier];
        accum += weight;
        if (roll < accum) return static_cast<uint8_t>(g);
    }
    return 0;
}

void Inventory::rollItemOptions(ItemStack& item, const GameDatabase& db, uint32_t& rng) {
    // 1:1 ITEMSYSTEM_MakeOption @ 0x08dd98 & ITEMSYSTEM_MakeOptionEx @ 0x08dc14
    item.optionCount = 0;
    item.options = {};
    const uint8_t clsId = db.itemClassId(item.itemId);
    const int reqLv = db.itemReqLevel(item.itemId);
    int targetCount = 0;
    if (const GameTable* tDec = db.table(TableId::ITEMOPTIONDECISIONBASE);
        tDec && tDec->rowSize >= 3 && tDec->rowCount > 0) {
        const int roll = static_cast<int>(nextRng(rng) % 100u);
        int accum = 0;
        for (uint32_t i = 0; i < tDec->rowCount; ++i) {
            const uint8_t* r = &tDec->data[static_cast<size_t>(i) * tDec->rowSize];
            if (r[2] > reqLv) break;
            accum += r[1];
            if (roll < accum) {
                targetCount = static_cast<int>(r[0]);
                break;
            }
        }
    }
    // Accessories force at least 1 option
    const int equipSlot = db.itemEquipSlot(item.itemId);
    if ((equipSlot == 2 || equipSlot == 3) && targetCount < 1) targetCount = 1;
    if (targetCount <= 0) return;
    targetCount = std::min<int>(targetCount, static_cast<int>(ItemStack::kMaxItemOptions));

    const GameTable* tOpt = db.table(TableId::ITEMOPTINFOBASE);
    if (!tOpt || tOpt->rowSize < 11 || tOpt->rowCount == 0) return;
    const uint32_t clsBit = (clsId < 32u) ? (1u << clsId) : 0u;
    uint8_t candidates[32];
    int candCount = 0;
    for (uint32_t i = 0; i < tOpt->rowCount && candCount < 32; ++i) {
        const uint8_t* r = &tOpt->data[static_cast<size_t>(i) * tOpt->rowSize];
        const uint32_t mask = static_cast<uint32_t>(r[7]) | (static_cast<uint32_t>(r[8]) << 8) |
                              (static_cast<uint32_t>(r[9]) << 16) | (static_cast<uint32_t>(r[10]) << 24);
        if ((mask & clsBit) != 0u) {
            candidates[candCount++] = static_cast<uint8_t>(i);
        }
    }
    if (candCount <= 0) return;
    for (int i = 0; i < targetCount; ++i) {
        const uint8_t optType = candidates[nextRng(rng) % static_cast<uint32_t>(candCount)];
        const uint8_t optGrade = (reqLv > 40 && (nextRng(rng) % 100u) < 25u) ? 1u : 0u;
        const uint16_t optValue = static_cast<uint16_t>(1 + (reqLv / 8) + static_cast<int>(nextRng(rng) % 4u));
        item.options[static_cast<size_t>(item.optionCount++)] = {optGrade, optType, optValue};
    }
}

bool Inventory::enchantItem(ItemStack& item, const GameDatabase& db, uint32_t& rng, bool blessedScroll) {
    // 1:1 ITEMSYSTEM_EnchantItem @ 0x08e3dc: weapons (bit 1) & armor (bit 2) only
    const uint8_t clsFlags = db.itemClassFlags(item.itemId);
    if ((clsFlags & 0x06u) == 0u) return false;
    const int maxEnchant = std::max<int>(1, db.constBaseValue(7, 15));
    const int safeEnchant = std::max<int>(0, db.constBaseValue(5, 3));
    if (item.enchantLevel >= maxEnchant) return false;

    bool success = false;
    if (item.enchantLevel < safeEnchant) {
        success = true;
    } else {
        int rate = std::max(10, 95 - static_cast<int>(item.enchantLevel) * 7);
        if (blessedScroll) rate += 10;
        const int roll = 1 + static_cast<int>(nextRng(rng) % 98u);
        success = (roll < rate);
    }
    if (success) {
        item.enchantLevel = static_cast<uint8_t>(item.enchantLevel + 1);
    } else {
        item.enchantLevel = 0;
    }
    return success;
}

} // namespace inotia3::native
