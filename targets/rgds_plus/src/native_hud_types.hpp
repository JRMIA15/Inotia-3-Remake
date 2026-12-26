#pragma once

#include "asset_formats.hpp"
#include "game_database.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3 {

namespace native { class GameApp; }

struct GameUiSnapshot {
    int gameState = 0;
    int uiViewState = 0;
    bool popupActive = false;
    bool inSkillEquip = false;
    bool inStoryCutscene = false;
    bool cutsceneSkipAvailable = false;
    bool awaitingChoice = false;
    bool canAdvanceDialog = false;
    bool revealingDialog = false;
    int titleFocus = 0; // New, Continue, then the four picker rows.
    bool narration = false;
    int eventId = -1;
    int portrait = -1;
    bool chronicleActive = false;
    std::size_t shown = 0;
    std::string speaker, page, previousSpeaker, previousPage;
    void syncChronicle(const native::GameApp& app);
};

struct ButtonSkillBindings {
    int slotForX = 0;
    int slotForY = 1;
    int slotForR2 = 5;
};

struct LearnedSkillInfo {
    bool learned = false;
    uint16_t actId = 0;
    int16_t iconAtlasIdx = -1;
    uint8_t level = 0;
    uint8_t maxLevel = 1;
    bool isPassive = false;
    std::string name;
    std::string upgradeBlock;
    std::string description;
    int mp = 0, need = 0;
};

struct LiveShortcutSlot {
    bool occupied = false;
    uint8_t kind = 0; // 0=empty, 1=skill, 2=item/potion
    uint16_t itemOrActId = 0;
    int16_t iconAtlasIdx = -1;
    int itemCount = -1;
    std::string label;
    float cooldownRatio = 0.0f;
    float cooldownRemainingSec = 0.0f;
    bool lowMp = false;
    bool disabled = false;
    uint8_t colorR = 72;
    uint8_t colorG = 94;
    uint8_t colorB = 135;
};

struct LiveQuestObjective {
    std::string label;
    std::string dropSource;
    int current = 0;
    int required = 0;
    bool done = false;
};

struct LiveQuestEntry {
    std::string rewardLabel;
    uint16_t questId = 0;
    bool isMainQuest = false;
    bool complete = false;
    uint8_t completeType = 0;
    int16_t beginNpcId = -1;
    int16_t endNpcId = -1;
    int16_t targetMapId = -1;
    std::string title;
    std::string summary;
    std::string completeSummary;
    std::string turnInNpc;
    std::string targetMapName;
    std::string actionHint;
    std::vector<LiveQuestObjective> objectives;
};

enum class MapMarkerKind : uint8_t {
    Portal = 0,
    QuestObjective = 1,
    QuestNpcAvailable = 2,
    QuestNpcTurnIn = 3,
    QuestNpcActive = 4,
};

struct LiveMapMarker {
    MapMarkerKind kind = MapMarkerKind::Portal;
    int tileX = 0;
    int tileY = 0;
    uint16_t refId = 0;
    bool questLinked = false;
    std::string title;
    std::string detail;
};

struct LiveActiveEffect {
    std::string name;
    bool isDebuff = false;
    bool hasTimer = false;
    int remainingSec = 0;
    float durationRatio = 0.0f;
};

struct LiveMenuCharStats {
    bool valid = false;
    std::string className;
    int level = 0;
    int statPoints = 0;
    int selectedStat = -1;
    int skillPoints = 0;
    std::array<int, 5> baseStat{};
    std::array<int, 5> bonusStat{};
    std::array<int, 5> totalStat{};
    int physDmg = 0;
    int minPhysDmg = 0;
    int magDmg = 0;
    int physDef = 0;
    int magDef = 0;
    int physCritTenths = 0;
    int magCritTenths = 0;
    int hitPercent = 0;
    int physEvdTenths = 0;
    int magEvdTenths = 0;
};

struct LiveItemSummary {
    bool present = false;
    uint32_t ptr = 0;
    uint16_t itemId = 0;
    int16_t iconAtlasIdx = -1;
    int equipSlot = -1;
    int equipLevel = 0;
    int minDmg = 0;
    int maxDmg = 0;
    int def = 0;
    int magDef = 0;
    std::string name;
    std::vector<std::string> options;
};

struct LiveEquipState {
    bool valid = false;
    int32_t gold = 0;
    std::array<LiveItemSummary, 8> equipped{};
    LiveItemSummary selectedItem{};
    int page = 0;
    int cursor = 0;
    bool confirming = false;
    bool selectedFromInventory = false;
    int compareSlot = -1;
};

struct LiveMercenarySlot {
    int slotIdx = 0;
    int classId = 0;
    int level = 0;
    int portraitIdx = 0;
    bool inActiveParty = false;
    int activePartyIdx = -1;
    std::string name;
    std::string className;
};

struct LivePartyMember {
    bool present = false;
    bool active = false;
    uint32_t ptr = 0;
    int classId = -1;
    std::string className;
    std::string name;
    int hp = 0;
    int maxHp = 1;
    int mp = 0;
    int maxMp = 1;
    int level = 0;
    uint32_t exp = 0;
    uint32_t nextExp = 0;
    int expPercent = 0;
    int portraitIdx = 0;
    int worldX = 0;
    int worldY = 0;
};

struct LiveSaveSlotMeta {
    bool exists = false;
    int level = 1;
    int gold = 0;
    std::string heroName;
    std::string className;
    std::string mapName;
};

struct LiveClassPreview {
    int classId = 0;
    int portraitIdx = 0;
    int starterIconIdx = -1;
    int str = 0, dex = 0, vit = 0, intel = 0, men = 0;
    std::string name;
    std::string starterSkill;
};

struct LiveCompanionState {
    bool shopIsStorage = false;
    int shopTab = 0;
    int shopCursor = 0;
    int shopCount = 0;
    int bagCount = 0;
    int storageCount = 0;
    std::string shopTitle;
    LiveItemSummary shopSelectedItem{};
    int shopSelectedPrice = 0;
    int shopSellValue = 0;
    std::string shopUse;
    bool shopCanEnchant = false;
    int shopCompareSlot = -1;
    LiveItemSummary shopCompareEquipped{};

    int mixCursor = 0;
    int mixCount = 0;
    bool mixCanCraft = false;
    std::string mixResultName;
    int16_t mixResultIcon = -1;
    struct MixIng {
        std::string name;
        int16_t icon = -1;
        int have = 0;
        int need = 0;
    };
    std::array<MixIng, 5> mixIngredients{};
    int mixIngCount = 0;

    struct WorldRegionRow {
        int nodeId = 0;
        int mapId = -1;
        bool visited = false;
        bool isCurrent = false;
        std::string name;
    };
    std::vector<WorldRegionRow> worldRegions;
    int worldFocusNode = 0;
    bool worldCanWarp = false;
    std::string worldFocusName;

    int wipeOutCursor = 0;
    int resurrectionScrolls = 0;
    uint64_t companionHash = 0;
};

struct LivePartyState {
    int partySize = 0;
    int activeIndex = 0;
    int menuCharIndex = 0;
    std::string menuCharName;
    int mapId = -1;
    std::string mapName;
    int camX = 0;
    int camY = 0;
    uint8_t shortcutPage = 0;
    std::array<LivePartyMember, 3> members{};
    std::array<LiveShortcutSlot, 6> slots{};
    std::array<LearnedSkillInfo, 8> learnedSkills{};
    std::array<LearnedSkillInfo, 8> passiveSkills{};
    std::array<LiveSaveSlotMeta, 4> saveSlots{};
    std::array<LiveClassPreview, 6> classPreviews{};
    int selectedClassId = 0;
    LiveCompanionState companion{};
    std::vector<LiveQuestEntry> quests;
    LiveQuestEntry completedEntry;
    int journalIndex=0, completedCount=0;
    bool journalCompleted=false, journalDetail=false;
    std::array<int,3> partyAi{};
    uint64_t questStateHash = 0;
    std::vector<LiveMapMarker> mapMarkers;
    uint64_t mapMarkersHash = 0;
    std::string offMapQuestHint;
    std::vector<LiveActiveEffect> activeEffects;
    uint64_t activeEffectsHash = 0;
    std::vector<LiveActiveEffect> menuCharEffects;
    LiveMenuCharStats menuStats{};
    uint64_t menuStatsHash = 0;
    LiveEquipState menuEquip{};
    uint64_t menuEquipHash = 0;
    std::vector<LiveMercenarySlot> reserveMercs;
    uint64_t menuPartyHash = 0;
};

} // namespace inotia3
