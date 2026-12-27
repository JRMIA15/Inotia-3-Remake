#pragma once

#include "entity.hpp"
#include "inventory.hpp"
#include "mercenary_manager.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace inotia3::native {

struct SaveQuestRecord {
    uint16_t questId = 0;
    uint16_t progress = 0;
    uint8_t complete = 0;
    std::array<uint16_t, 4> objProgress{};
};

struct PersistentNpcRecord {
    uint8_t actorType = 2;
    uint16_t actorId = 0;
    int16_t mapId = 0;
    uint8_t tileX = 0;
    uint8_t tileY = 0;
    int8_t actionPose = -1;
};

struct SaveSlotSummary {
    bool exists = false;
    int32_t mapId = 10;
    int32_t gold = 0;
    int32_t heroClassId = 0;
    int32_t heroLevel = 1;
    std::string heroName;
    int heroPortrait = 0;
};

struct PrologueBackup {
    bool present = false;
    Entity hero{};
    std::array<uint16_t, Inventory::kEquipSlots> equipment{};
    std::array<ItemStack, Inventory::kEquipSlots> equipmentItems{};
    std::array<ShortcutEntry, Inventory::kShortcutSlots> shortcuts{};
    int32_t page = 0;
};

struct StoryMemberSnapshot {
    Entity character{};
    std::array<uint16_t, Inventory::kEquipSlots> equipment{};
    std::array<ItemStack, Inventory::kEquipSlots> equipmentItems{};
};

struct SaveTombstoneRecord {
    int32_t mapId = -1;
    int8_t mercSlot = -1;
    float x = 0.0f;
    float y = 0.0f;
};

struct SavedStoryEnemy {
    uint16_t refId;
    uint8_t x, y;
    int32_t hp;
};

struct NativeSaveState {
    std::vector<SavedStoryEnemy> storyEnemies;
    std::vector<StoryMemberSnapshot> absentStoryMembers;
    std::vector<SaveTombstoneRecord> tombstones;
    PrologueBackup prologue{};
    int32_t mapId = 10;
    float heroX = 312.0f;
    float heroY = 760.0f;
    int32_t gold = 100;
    int32_t shortcutPage = 0;
    int32_t activePartyIdx = 0;
    std::array<Entity, 3> party{};
    std::array<bool, 3> partyPresent{};
    Inventory inventory{};
    std::vector<uint16_t> pendingQuestItems;
    std::vector<SaveQuestRecord> quests;
    std::vector<uint16_t> storyFlags;
    std::vector<uint16_t> completedEvents;
    std::vector<uint16_t> completedQuests;
    std::vector<PersistentNpcRecord> persistentNpcs;
    std::array<MercenaryManager::ReserveMercenary, MercenaryManager::kMaxReserveSlots> reserveMercenaries{};
    std::array<uint8_t, 7> recipeBookBits{};
    std::array<uint8_t, 256> worldMapVisited{};
};

/// Endian-safe, versioned I3NS binary save format + 1:1 legacy save%d.dat (ENCRYPT_Process2) support.
class NativeSave {
public:
    static constexpr uint32_t kMagic = 0x534e3349u; // "I3NS"
    static constexpr uint32_t kVersion = 2u;
    static constexpr uint32_t kLegacyBuildNumber = 141u;
    static constexpr uint32_t kLegacyVersion = 0x111u;

    static bool saveAtomic(const std::string& path, const NativeSaveState& state);
    static bool load(const std::string& path, NativeSaveState& out);
    static SaveSlotSummary summarize(const NativeSaveState& st);

    /// 1:1 with ENCRYPT_Process2 @0x069e10 using ENCRYPT_GetKey table @0x11fa91.
    static bool encryptInotia3Buffer(std::vector<uint8_t>& buf, const char* key = "123", uint8_t seed = 0x5Au);
    static bool decryptInotia3Buffer(std::vector<uint8_t>& buf, const char* key = "123");

    /// 1:1 with SAVE_Save / SAVE_Load 7-block directory format (save%d.dat).
    static bool saveOriginalSaveDat(const std::string& path, const NativeSaveState& state,
                                    uint8_t slotNumber, const char* key = "123");
    static bool loadOriginalSaveDat(const std::string& path, NativeSaveState& out,
                                    const char* key = "123");

    /// 1:1 with SAVE_SaveItem @ 0x09d190 & SAVE_LoadItem @ 0x09d380.
    static void serializeLegacyItem(std::vector<uint8_t>& buf, const ItemStack& item);
    static bool deserializeLegacyItem(const uint8_t* data, size_t size, size_t& off, ItemStack& out);
};

} // namespace inotia3::native
