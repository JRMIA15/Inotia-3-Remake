#include "inventory.hpp"

#include <algorithm>

namespace inotia3::native {

namespace {

uint32_t nextRng(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

} // namespace

void Inventory::bindDatabase(const GameDatabase& db) {
    database_ = &db;
    // Preserve raw indices for saved options until all save extensions are decoded.
    for (auto* items : {&bag, &storage}) {
        items->erase(std::remove_if(items->begin(), items->end(), [](const ItemStack& s) {
            return GameDatabase::isBackpackItem(s.itemId);
        }), items->end());
    }
    for (auto& sc : shortcuts)
        if (sc.kind == 2 && GameDatabase::isBackpackItem(sc.id)) sc = {};
}

bool Inventory::questSlot(uint16_t id) const {
    return database_ ? database_->isQuestItem(id) : (id == 34 || id == 35);
}

int Inventory::usedSlots(bool quest) const {
    return static_cast<int>(std::count_if(bag.begin(), bag.end(), [&](const ItemStack& s) {
        return questSlot(s.itemId) == quest;
    }));
}

int Inventory::bagIndexForCell(int cell) const {
    if (cell < 0 || cell >= kMaxBagSlots) return -1;
    const bool quest = cell >= kNormalSlots;
    int index = quest ? cell - kNormalSlots : cell;
    for (size_t i = 0; i < bag.size(); ++i)
        if (questSlot(bag[i].itemId) == quest && index-- == 0) return static_cast<int>(i);
    return -1;
}

bool Inventory::addItem(uint16_t itemId, int count, const GameDatabase* db) {
    if (itemId == 0 || count <= 0 || GameDatabase::isBackpackItem(itemId)) return false;
    if (db) database_ = db;
    else db = database_;
    // 1:1 INVEN_FindSaveSlot @0x8bbb8: stack ONLY stackable items, max 99 per stack
    const bool stackable = db ? db->isItemStackable(itemId) : true;
    // Reject before modifying partial stacks. The caller can safely leave
    // the entire reward on the ground when there is no space.
    const bool quest = questSlot(itemId);
    const int freeSlots = std::max(0, (quest ? kQuestSlots : kNormalSlots) - usedSlots(quest));
    int capacity = freeSlots * (stackable ? kMaxStackSize : 1);
    if (stackable) {
        for (const auto& s : bag) {
            if (s.itemId == itemId && !s.hasCustomRoll() && s.count < kMaxStackSize)
                capacity += kMaxStackSize - s.count;
        }
    }
    if (count > capacity) return false;
    int remaining = count;
    if (stackable) {
        for (auto& s : bag) {
            if (s.itemId == itemId && !s.hasCustomRoll() && s.count < kMaxStackSize) {
                const int space = kMaxStackSize - s.count;
                const int take = std::min(remaining, space);
                s.count += take;
                remaining -= take;
                if (remaining == 0) return true;
            }
        }
    }
    const int perSlot = stackable ? kMaxStackSize : 1;
    while (remaining > 0) {
        const int take = std::min(remaining, perSlot);
        ItemStack st;
        st.itemId = itemId;
        st.count = take;
        bag.push_back(st);
        remaining -= take;
    }
    return true;
}

bool Inventory::addItemStack(const ItemStack& st, const GameDatabase* db) {
    if (st.itemId == 0 || st.count <= 0 || GameDatabase::isBackpackItem(st.itemId)) return false;
    if (db) database_ = db;
    else db = database_;
    const bool stackable = db ? db->isItemStackable(st.itemId) : false;
    if (stackable && !st.hasCustomRoll()) {
        return addItem(st.itemId, st.count, db);
    }
    const bool quest = questSlot(st.itemId);
    if (usedSlots(quest) >= (quest ? kQuestSlots : kNormalSlots)) return false;
    ItemStack copy = st;
    copy.count = stackable ? std::min(kMaxStackSize, copy.count) : 1;
    bag.push_back(copy);
    return true;
}

bool Inventory::depositToStorage(int bagIdx) {
    if (bagIdx < 0 || static_cast<size_t>(bagIdx) >= bag.size()) return false;
    ItemStack& src = bag[static_cast<size_t>(bagIdx)];
    if (questSlot(src.itemId)) return false;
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
    if (src.hasCustomRoll()) {
        if (!addItemStack(src)) return false;
    } else if (!addItem(src.itemId, src.count)) return false;
    storage.erase(storage.begin() + static_cast<long>(storageIdx));
    return true;
}

bool Inventory::removeItem(uint16_t itemId, int count) {
    if (count <= 0) return true;
    if (itemCount(itemId) < count) return false;
    int remaining = count;
    for (size_t i = 0; i < bag.size() && remaining > 0; ) {
        if (bag[i].itemId == itemId) {
            const int take = std::min(remaining, bag[i].count);
            bag[i].count -= take;
            remaining -= take;
            if (bag[i].count <= 0) {
                bag.erase(bag.begin() + static_cast<long>(i));
                continue;
            }
        }
        ++i;
    }
    return true;
}

bool Inventory::removeBagIndex(int bagIdx, int count) {
    if (bagIdx < 0 || static_cast<size_t>(bagIdx) >= bag.size() || count <= 0) return false;
    ItemStack& s = bag[static_cast<size_t>(bagIdx)];
    if (s.count < count) return false;
    s.count -= count;
    if (s.count <= 0) {
        bag.erase(bag.begin() + static_cast<long>(bagIdx));
    }
    return true;
}

int Inventory::itemCount(uint16_t itemId) const {
    int total = 0;
    for (const auto& s : bag) {
        if (s.itemId == itemId && s.count > 0) total += s.count;
    }
    return total;
}

bool Inventory::equipBagIndex(int partyIdx, int bagIdx, int classId, const GameDatabase& db, int explicitSlot) {
    // 1:1 CHAR_EquipItemFromInvenToSlot @0x7b790 (atomic swap, 2H <-> offhand, dual-wield)
    if (partyIdx < 0 || partyIdx >= 3) return false;
    if (bagIdx < 0 || static_cast<size_t>(bagIdx) >= bag.size()) return false;
    const ItemStack src = bag[static_cast<size_t>(bagIdx)];
    if (src.itemId == 0 || src.count <= 0) return false;

    if (db.isQuestItem(src.itemId)) return false;
    const int baseSlot = db.itemEquipSlot(src.itemId);
    if (baseSlot < 0 || baseSlot >= kEquipSlots) return false;
    int targetSlot = baseSlot;
    if (explicitSlot == 7 && baseSlot == 6) {
        targetSlot = 7;
    } else if (explicitSlot < 0 && baseSlot == 6 &&
               (classId == 0 || classId == 2) &&
               db.isDualWieldWeapon(src.itemId) &&
               equipped[partyIdx][6] != 0 && equipped[partyIdx][7] == 0 &&
               !db.isTwoHandedWeapon(equipped[partyIdx][6]) &&
               db.isDualWieldWeapon(equipped[partyIdx][6])) {
        targetSlot = 7;
    }
    if (!db.canEquipItem(src.itemId, 999, classId, nullptr, targetSlot)) return false;

    const bool incoming2H = (targetSlot == 6 && db.isTwoHandedWeapon(src.itemId));
    const uint16_t oldSlot6 = equipped[partyIdx][6];
    const uint16_t oldTarget = equipped[partyIdx][targetSlot];

    // Collect items that must return to bag
    std::array<ItemStack, 2> unequipped{};
    int unequipCount = 0;
    auto pushUnequip = [&](int sl) {
        const uint16_t oid = equipped[partyIdx][sl];
        if (oid == 0) return;
        ItemStack st = equippedItems[partyIdx][sl];
        st.itemId = oid;
        st.count = 1;
        if (unequipCount < 2) unequipped[static_cast<size_t>(unequipCount++)] = st;
    };

    if (incoming2H) {
        pushUnequip(6);
        pushUnequip(7);
    } else if (targetSlot == 7 && oldSlot6 != 0 && db.isTwoHandedWeapon(oldSlot6)) {
        pushUnequip(6);
        pushUnequip(7);
    } else if (oldTarget != 0) {
        pushUnequip(targetSlot);
    }

    // Check bag capacity BEFORE mutating state (prevents losing old gear on full bag!)
    const int freeSlotsAfterRemove = (src.count == 1) ? 1 : 0;
    const int extraNeeded = unequipCount - freeSlotsAfterRemove;
    if (extraNeeded > 0 && usedSlots(false) + extraNeeded > kNormalSlots) {
        return false;
    }

    // Mutate atomically
    ItemStack incoming = src;
    incoming.count = 1;
    if (src.count == 1) {
        if (unequipCount >= 1) {
            bag[static_cast<size_t>(bagIdx)] = unequipped[0];
            if (unequipCount >= 2) {
                bag.push_back(unequipped[1]);
            }
        } else {
            bag.erase(bag.begin() + static_cast<long>(bagIdx));
        }
    } else {
        bag[static_cast<size_t>(bagIdx)].count -= 1;
        for (int i = 0; i < unequipCount; ++i) {
            bag.push_back(unequipped[static_cast<size_t>(i)]);
        }
    }

    if (incoming2H) {
        equipped[partyIdx][7] = 0;
        equippedItems[partyIdx][7] = ItemStack{};
    } else if (targetSlot == 7 && oldSlot6 != 0 && db.isTwoHandedWeapon(oldSlot6)) {
        equipped[partyIdx][6] = 0;
        equippedItems[partyIdx][6] = ItemStack{};
    }
    equipped[partyIdx][targetSlot] = incoming.itemId;
    equippedItems[partyIdx][targetSlot] = incoming;
    return true;
}

bool Inventory::equipItem(int partyIdx, uint16_t itemId, const GameDatabase& db) {
    if (partyIdx < 0 || partyIdx >= 3) return false;
    for (size_t i = 0; i < bag.size(); ++i) {
        if (bag[i].itemId == itemId && bag[i].count > 0) {
            return equipBagIndex(partyIdx, static_cast<int>(i), -1, db, -1);
        }
    }
    return false;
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
