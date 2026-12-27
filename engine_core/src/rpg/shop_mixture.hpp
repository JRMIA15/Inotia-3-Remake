#pragma once

#include "game_database.hpp"
#include "inventory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace inotia3::native {

/// 1:1 DEALSYSTEM_MakeSaleList @ 0x085d60 & ITEM_GetBuyPrice/ITEM_GetSellPrice @ 0x08e388..0x08e398.
class ShopSession {
public:
    static constexpr size_t kMaxSaleSlots = 50; // 0x32
    static constexpr int kRepairFlatPrice = 50; // 1:1 ITEM_GetRepairPrice @ 0x08d342

    struct ShopSlot {
        uint16_t itemId = 0;
        int buyPrice = 0;
    };

    bool open(uint16_t npcId, bool isStallNpc, const GameDatabase& db,
              int heroLevel = 1, int mapLevel = 1, uint32_t* rngSeed = nullptr);
    bool openStorage(uint16_t npcId);
    void close();

    bool isOpen() const { return open_; }
    bool isStorageMode() const { return storageMode_; }
    int tabMode() const { return tabMode_; }
    void setTabMode(int m) {
        const int maxTab = storageMode_ ? 1 : 2;
        const int clamped = (m < 0) ? maxTab : (m > maxTab ? 0 : m);
        if (tabMode_ != clamped) {
            tabMode_ = clamped;
            cursor_ = 0;
        }
    }
    bool isSellMode() const { return tabMode_ == 1; }
    void setSellMode(bool sell) { setTabMode(sell ? 1 : 0); }
    uint16_t npcId() const { return npcId_; }
    bool isStall() const { return isStall_; }
    size_t catalogCount() const { return catalogCount_; }
    const ShopSlot& catalogSlot(size_t idx) const { return catalog_[idx]; }
    int cursor() const { return cursor_; }
    void setCursor(int c, int maxCount) {
        if (maxCount <= 0) cursor_ = 0;
        else if (c < 0) cursor_ = 0;
        else if (c >= maxCount) cursor_ = maxCount - 1;
        else cursor_ = c;
    }
    const std::string& statusMessage() const { return statusMsg_; }

    bool buySelected(Inventory& inv, const GameDatabase& db, uint32_t& rng);
    bool sellBagIndex(int bagIdx, Inventory& inv, const GameDatabase& db);
    bool repairBagIndex(int bagIdx, Inventory& inv, const GameDatabase& db);
    bool enchantBagIndex(int bagIdx, Inventory& inv, const GameDatabase& db, uint32_t& rng);

private:
    std::array<ShopSlot, kMaxSaleSlots> catalog_{};
    size_t catalogCount_ = 0;
    uint16_t npcId_ = 0;
    bool isStall_ = false;
    bool storageMode_ = false;
    bool open_ = false;
    int tabMode_ = 0; // Shop: 0=Buy, 1=Sell, 2=Repair/Enchant | Storage: 0=Deposit, 1=Withdraw
    int cursor_ = 0;
    std::string statusMsg_;
};

/// 1:1 MIXSYSTEM_MakeItem @ 0x095c70, GetStuffItem @ 0x095ae4, UseStuff @ 0x095ca8.
class MixtureSession {
public:
    static constexpr size_t kMaxRecipes = 64;

    bool open(const GameDatabase& db);
    void close();

    bool isOpen() const { return open_; }
    size_t recipeCount() const { return recipeCount_; }
    uint16_t recipeIdAt(size_t idx) const { return recipes_[idx]; }
    int cursor() const { return cursor_; }
    bool selectRecipe(int idx);
    const std::string& statusMessage() const { return statusMsg_; }

    bool canCraft(int recipeIdx, const Inventory& inv, const GameDatabase& db,
                  std::string* outReason = nullptr) const;
    bool craft(int recipeIdx, Inventory& inv, const GameDatabase& db, uint32_t& rng);

private:
    std::array<uint16_t, kMaxRecipes> recipes_{};
    size_t recipeCount_ = 0;
    bool open_ = false;
    int cursor_ = 0;
    std::string statusMsg_;
};

} // namespace inotia3::native
