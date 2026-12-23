#include "mercenary_manager.hpp"

#include "stats_formula.hpp"

#include <algorithm>

namespace inotia3::native {

namespace {

uint32_t nextMercRng(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

} // namespace

void MercenaryManager::clear() {
    reserve_ = {};
}

size_t MercenaryManager::occupiedCount() const {
    size_t n = 0;
    for (const auto& s : reserve_) {
        if (s.occupied) ++n;
    }
    return n;
}

bool MercenaryManager::isWaitRoomFull() const {
    return occupiedCount() >= kMaxReserveSlots;
}

int MercenaryManager::recruitFromSoul(const ItemStack& soulItem, int heroLevel,
                                      const GameDatabase& db, uint32_t& rng) {
    int freeIdx = -1;
    for (size_t i = 0; i < kMaxReserveSlots; ++i) {
        if (!reserve_[i].occupied) {
            freeIdx = static_cast<int>(i);
            break;
        }
    }
    if (freeIdx < 0) return -1;

    // 1:1 MERCENARYSYSTEM_ProduceCharacter @ 0x094de4
    uint32_t rawClass = soulItem.metaBits & 0x7Fu;
    if (rawClass > 5u) rawClass = nextMercRng(rng) % 6u;
    const int classId = static_cast<int>(rawClass);
    const bool blessed = ((soulItem.metaBits & 0x80u) != 0u);
    const int lv = std::max(1, heroLevel);

    ClassStarterInfo ci = db.classStarterInfo(classId);
    ReserveMercenary& slot = reserve_[static_cast<size_t>(freeIdx)];
    slot = ReserveMercenary{};
    slot.occupied = true;
    slot.blessed = blessed;

    Entity& e = slot.entity;
    e.alive = true;
    e.state = CharState::Idle;
    e.kind = EntityKind::Ally;
    e.classId = classId;
    e.portraitIdx = ci.portraitIdx;
    e.name = ci.name.empty() ? db.className(classId) : ci.name;
    e.level = lv;
    e.exp = 0;
    e.statPoints = 0;
    e.skillPoints = lv + (blessed ? std::max<int>(0, db.constBaseValue(0x19, 2)) : 0);
    e.baseStats = {
        ci.str + static_cast<int>(nextMercRng(rng) % 3u),
        ci.dex + static_cast<int>(nextMercRng(rng) % 3u),
        ci.vit + static_cast<int>(nextMercRng(rng) % 3u),
        ci.intel + static_cast<int>(nextMercRng(rng) % 3u),
        ci.men + static_cast<int>(nextMercRng(rng) % 3u),
    };
    e.aiMode = (classId == 4) ? PartyAiMode::HealFocus : PartyAiMode::Assist;
    e.stats = computeStats(classId, lv, e.baseStats, {});
    e.hp = e.stats.maxHp;
    e.mp = e.stats.maxMp;
    e.skillLevels[ci.starterActId] = 1;
    slot.equipped.fill(0);
    if (ci.starterWeaponId > 0) {
        slot.equipped[6] = ci.starterWeaponId;
    }
    return freeIdx;
}

bool MercenaryManager::swapWithParty(int reserveIdx, int partySlot1or2,
                                     std::array<Entity, 3>& party,
                                     std::array<bool, 3>& partyPresent,
                                     Inventory& inv,
                                     const GameDatabase& db) {
    if (reserveIdx < 0 || static_cast<size_t>(reserveIdx) >= kMaxReserveSlots) return false;
    if (partySlot1or2 != 1 && partySlot1or2 != 2) return false;
    ReserveMercenary& res = reserve_[static_cast<size_t>(reserveIdx)];
    if (!res.occupied) return false;

    const bool hadPartyMember = partyPresent[partySlot1or2];
    Entity oldEntity = party[partySlot1or2];
    std::array<uint16_t, Inventory::kEquipSlots> oldEquip = inv.equipped[partySlot1or2];

    party[partySlot1or2] = res.entity;
    party[partySlot1or2].pos = {party[0].pos.x + (partySlot1or2 == 1 ? -18.0f : 18.0f), party[0].pos.y + 8.0f};
    party[partySlot1or2].alive = true;
    party[partySlot1or2].state = CharState::Idle;
    partyPresent[partySlot1or2] = true;
    inv.equipped[partySlot1or2] = res.equipped;
    inv.equippedItems[partySlot1or2] = {};
    for (int s = 0; s < Inventory::kEquipSlots; ++s) {
        if (res.equipped[s] > 0) {
            inv.equippedItems[partySlot1or2][s].itemId = res.equipped[s];
            inv.equippedItems[partySlot1or2][s].count = 1;
        }
    }

    int gd = 0, gdef = 0, gmdef = 0;
    inv.computeGearBonuses(partySlot1or2, db, gd, gdef, gmdef);
    party[partySlot1or2].stats = computeStats(
        party[partySlot1or2].classId, party[partySlot1or2].level,
        party[partySlot1or2].baseStats, {}, gd, gdef, gmdef);
    if (party[partySlot1or2].hp <= 0) party[partySlot1or2].hp = party[partySlot1or2].stats.maxHp;
    if (party[partySlot1or2].mp <= 0) party[partySlot1or2].mp = party[partySlot1or2].stats.maxMp;

    if (hadPartyMember) {
        res.occupied = true;
        res.entity = oldEntity;
        res.equipped = oldEquip;
    } else {
        res = ReserveMercenary{};
    }
    return true;
}

bool MercenaryManager::dismiss(int reserveIdx) {
    if (reserveIdx < 0 || static_cast<size_t>(reserveIdx) >= kMaxReserveSlots) return false;
    if (!reserve_[static_cast<size_t>(reserveIdx)].occupied) return false;
    reserve_[static_cast<size_t>(reserveIdx)] = ReserveMercenary{};
    return true;
}

} // namespace inotia3::native
