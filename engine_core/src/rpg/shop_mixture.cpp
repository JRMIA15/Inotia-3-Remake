#include "shop_mixture.hpp"

#include <algorithm>

namespace inotia3::native {

bool ShopSession::open(uint16_t npcId, bool isStallNpc, const GameDatabase& db) {
    catalogCount_ = 0;
    npcId_ = npcId;
    isStall_ = isStallNpc;
    sellMode_ = false;
    cursor_ = 0;
    statusMsg_.clear();

    const std::vector<uint16_t> items = db.dealItemsForNpc(npcId);
    for (uint16_t itemId : items) {
        if (catalogCount_ >= kMaxSaleSlots) break;
        const int price = db.itemBuyPrice(itemId, isStallNpc);
        catalog_[catalogCount_++] = {itemId, price};
    }
    open_ = (catalogCount_ > 0);
    if (!open_) {
        statusMsg_ = "No items for sale";
    }
    return open_;
}

void ShopSession::close() {
    open_ = false;
    sellMode_ = false;
    cursor_ = 0;
    statusMsg_.clear();
}

bool ShopSession::buySelected(Inventory& inv, const GameDatabase& db, uint32_t& rng) {
    if (!open_ || cursor_ < 0 || static_cast<size_t>(cursor_) >= catalogCount_) {
        statusMsg_ = "Nothing selected";
        return false;
    }
    const ShopSlot& slot = catalog_[static_cast<size_t>(cursor_)];
    if (inv.gold < slot.buyPrice) {
        statusMsg_ = "Not enough Gold";
        return false;
    }

    ItemStack inst;
    inst.itemId = slot.itemId;
    inst.count = 1;
    if (db.itemEquipSlot(slot.itemId) >= 0) {
        inst.uid = Inventory::nextItemUid(rng);
        inst.grade = Inventory::rollItemGrade(slot.itemId, 0, db, rng);
        Inventory::rollItemOptions(inst, db, rng);
    }

    if (!inv.addItemStack(inst)) {
        statusMsg_ = "Bag is full";
        return false;
    }
    inv.gold -= slot.buyPrice;
    statusMsg_ = "Bought " + db.itemName(slot.itemId);
    return true;
}

bool ShopSession::sellBagIndex(int bagIdx, Inventory& inv, const GameDatabase& db) {
    if (!open_ || bagIdx < 0 || static_cast<size_t>(bagIdx) >= inv.bag.size()) {
        statusMsg_ = "Invalid item";
        return false;
    }
    const ItemStack st = inv.bag[static_cast<size_t>(bagIdx)];
    if (!db.isItemSellable(st.itemId)) {
        statusMsg_ = "Cannot sell quest/bound item";
        return false;
    }
    const int sellPrice = db.itemSellPrice(st.itemId, st.optionCount, st.enchantLevel);
    if (!inv.removeItem(st.itemId, 1)) {
        statusMsg_ = "Item unavailable";
        return false;
    }
    inv.gold += std::max(0, sellPrice);
    statusMsg_ = "Sold " + db.itemName(st.itemId) + " (+" + std::to_string(std::max(0, sellPrice)) + "G)";
    return true;
}

bool MixtureSession::open(const GameDatabase& db) {
    recipeCount_ = 0;
    cursor_ = 0;
    statusMsg_.clear();

    const size_t total = db.mixtureRecipeCount();
    for (size_t i = 0; i < total && recipeCount_ < kMaxRecipes; ++i) {
        const MixtureRecipeInfo rec = db.mixtureRecipe(static_cast<uint16_t>(i));
        if (rec.resultItemId > 0) {
            recipes_[recipeCount_++] = static_cast<uint16_t>(i);
        }
    }
    open_ = (recipeCount_ > 0);
    if (!open_) {
        statusMsg_ = "No recipes available";
    }
    return open_;
}

void MixtureSession::close() {
    open_ = false;
    cursor_ = 0;
    statusMsg_.clear();
}

bool MixtureSession::selectRecipe(int idx) {
    if (recipeCount_ == 0) {
        cursor_ = 0;
        return false;
    }
    cursor_ = std::clamp(idx, 0, static_cast<int>(recipeCount_) - 1);
    return true;
}

bool MixtureSession::canCraft(int recipeIdx, const Inventory& inv, const GameDatabase& db,
                              std::string* outReason) const {
    if (recipeIdx < 0 || static_cast<size_t>(recipeIdx) >= recipeCount_) {
        if (outReason) *outReason = "Invalid recipe";
        return false;
    }
    const MixtureRecipeInfo rec = db.mixtureRecipe(recipes_[static_cast<size_t>(recipeIdx)]);
    if (rec.resultItemId == 0) {
        if (outReason) *outReason = "Invalid result";
        return false;
    }

    // Aggregate required counts per unique ingredient ID
    struct ReqEntry {
        uint16_t itemId = 0;
        int needed = 0;
    };
    ReqEntry reqs[5];
    int reqCount = 0;
    for (int s = 0; s < 5; ++s) {
        const MixtureIngredient& ing = rec.ingredients[static_cast<size_t>(s)];
        if (ing.itemId <= 0 || ing.count == 0) continue;
        const uint16_t id = static_cast<uint16_t>(ing.itemId);
        bool merged = false;
        for (int k = 0; k < reqCount; ++k) {
            if (reqs[k].itemId == id) {
                reqs[k].needed += static_cast<int>(ing.count);
                merged = true;
                break;
            }
        }
        if (!merged && reqCount < 5) {
            reqs[reqCount++] = {id, static_cast<int>(ing.count)};
        }
    }

    int freedSlots = 0;
    for (int k = 0; k < reqCount; ++k) {
        const int have = inv.itemCount(reqs[k].itemId);
        if (have < reqs[k].needed) {
            if (outReason) *outReason = "Missing " + db.itemName(reqs[k].itemId);
            return false;
        }
        if (have == reqs[k].needed) ++freedSlots;
    }

    const bool isEquip = (db.itemEquipSlot(rec.resultItemId) >= 0);
    const bool hasRoom = (static_cast<int>(inv.bag.size()) - freedSlots < Inventory::kMaxBagSlots) ||
                         (!isEquip && inv.itemCount(rec.resultItemId) > 0);
    if (!hasRoom) {
        if (outReason) *outReason = "Bag is full";
        return false;
    }
    return true;
}

bool MixtureSession::craft(int recipeIdx, Inventory& inv, const GameDatabase& db, uint32_t& rng) {
    std::string reason;
    if (!canCraft(recipeIdx, inv, db, &reason)) {
        statusMsg_ = reason;
        return false;
    }
    const MixtureRecipeInfo rec = db.mixtureRecipe(recipes_[static_cast<size_t>(recipeIdx)]);
    for (int s = 0; s < 5; ++s) {
        const MixtureIngredient& ing = rec.ingredients[static_cast<size_t>(s)];
        if (ing.itemId <= 0 || ing.count == 0) continue;
        inv.removeItem(static_cast<uint16_t>(ing.itemId), static_cast<int>(ing.count));
    }

    ItemStack result;
    result.itemId = rec.resultItemId;
    result.count = 1;
    if (db.itemEquipSlot(rec.resultItemId) >= 0) {
        result.uid = Inventory::nextItemUid(rng);
        result.grade = Inventory::rollItemGrade(rec.resultItemId, 1, db, rng);
        Inventory::rollItemOptions(result, db, rng);
    }
    inv.addItemStack(result);
    statusMsg_ = "Crafted " + db.itemName(rec.resultItemId);
    return true;
}

} // namespace inotia3::native
