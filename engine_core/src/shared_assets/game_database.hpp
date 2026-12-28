#pragma once

#include "asset_formats.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace inotia3 {

/// All 88 table indices in `game.dat`, verified 1-to-1 against `*_pData` globals in `libgame.so`.
enum class TableId : uint32_t {
    CHARCLASSBASE = 0,
    STATUSINFOBASE = 1,
    STATUSASSIGNBASE = 2,
    STATUSDICEBASE = 3,
    ATTRINITBASE = 4,
    PORTRAITBASE = 5,
    CHARACTERSTATEBASE = 6,
    CHARACTERSTATECHANGEBASE = 7,
    CONDITIONBASE = 8,
    EXPRESSBASE = 9,
    CONSTBASE = 10,
    STATUSBASE = 11,
    ITEMDATABASE = 12,
    ITEMCLASSBASE = 13,
    ITEMWEAPONBASE = 14,
    ITEMDEFENSEBASE = 15,
    ITEMGRADEBASE = 16,
    ITEMSTATICBASE = 17,
    ITEMRECOVERBASE = 18,
    ITEMBUFFBASE = 19,
    ITEMOPTINFOBASE = 20,
    ITEMSTATICOPTBASE = 21,
    ITEMOPTIONDECISIONBASE = 22,
    DEALINFOBASE = 23,
    MIXTUREBASE = 24,
    ACTDATABASE = 25,
    ACTUNITBASE = 26,
    ACTTRANSMITBASE = 27,
    BUFFDATABASE = 28,
    BUFFUNITBASE = 29,
    ACTTRANSMIT_ADDBASE = 30,
    SKILLDESCBASE = 31,
    SKILLTRAINBASE = 32,
    CHARACTERCOSTUMEGROUPBASE = 33,
    CHARACTERCOSTUMEBASE = 34,
    CHARACTERCOSTUMEPALETTEBASE = 35,
    IMAGEFILEBASE = 36,
    ACTIVEANIMATIONBASE = 37,
    ANIMATIONAREABASE = 38,
    ANIMATIONTYPEBASE = 39,
    ANIMATIONDEFINEBASE = 40,
    MONSTERCOSTUMEBASE = 41,
    MONSKILLTYPEBASE = 42,
    MONSKILLBASE = 43,
    MONDATABASE = 44,
    QUESTDROPBASE = 45,
    NPCFUNCBASE = 46,
    NPCINFOBASE = 47,
    NPCFUNCLINKBASE = 48,
    NPCDESCBASE = 49,
    NPCABILITYBASE = 50,
    MAPFEATUREINFOBASE = 51,
    MAPCOLORBASE = 52,
    MAPINFOBASE = 53,
    WORLDMAPBASE = 54,
    EVTINFOBASE = 55,
    EVTCONDBASE = 56,
    EVTCMDBASE = 57,
    EVENTDATABASE = 58,
    EFFECTINFOBASE = 59,
    CHOICEBASE = 60,
    QUESTGROUPBASE = 61,
    QUESTINFOBASE = 62,
    QUESTLINKBASE = 63,
    QUESTCOMPLETEBASE = 64,
    QUESTOBJECTCHANGEBASE = 65,
    QUESTPREPAREBASE = 66,
    QUESTREWARDBASE = 67,
    QUESTGENBASE = 68,
    SYMBOLBASE = 69,
    TEXTDATABASE = 70,
    DROPINFOBASE = 71,
    TIPBASE = 72,
    MONSTERDROPBASE = 73,
    DROPMISCBASE = 74,
    DROPEVTBASE = 75,
    SOUNDEFFECTBASE = 76,
    SOUNDBGMBASE = 77,
    SOUNDINFOBASE = 78,
    PMENUINFOBASE = 79,
    HELPTEXTBASE = 80,
    MAXLEVELBASE = 81,
    INSTALLBASE = 82,
    DARKDEVILBASE = 83,
    CASHITEMGROUPBASE = 84,
    ITEMPACKBASE = 85,
    PORTALINFOBASE = 86,
    ITEMDESCBASE = 87,
};

struct CharClassInfo {
    uint16_t id = 0;
    std::string name;
    std::string desc;
    std::array<uint8_t, 13> rawStats{};
};

struct SkillInfo {
    uint8_t classId = 0;
    uint8_t actId = 0;
    uint8_t unlockLevel = 1;
    uint8_t maxLevel = 15;
    uint8_t stepLevel = 3;
    int8_t trainId = -1;
    bool isPassive = false;
    uint16_t iconId = 0;
    int mpCost = 10;
    float cooldownSec = 3.0f;
    std::string name;
    std::string description;
    bool variableEffect = false;
};

struct ItemRecoverInfo {
    uint8_t type = 0; // 1=HP, 2=MP, 3=Both
    uint16_t minVal = 0;
    uint16_t maxVal = 0;
};

struct BuffEffectSummary {
    int atkPct = 0;
    int defPct = 0;
    int critBonus = 0;
    int evadeBonus = 0;
    int flatHp = 0;
    int flatMp = 0;
    float durationSec = 15.0f;
    bool isDebuff = false;
};

struct MapColorSet {
    std::array<uint16_t, 6> tilePalettes{};
    std::array<uint16_t, 2> featurePalettes{};
};

struct MapInfo {
    uint16_t mapId = 0;
    std::string name;
    uint8_t flags = 0;
    uint8_t colorSetId = 0;
    uint8_t worldNodeId = 255;
    uint8_t field5 = 0;
    int16_t ambientSfxId = -1;
    uint8_t bgmId = 255;
    uint8_t regionOrArea = 0;
};

struct QuestObjectiveDef {
    uint16_t targetId = 0;
    uint16_t requiredCount = 0;
    int16_t completionEventId = -1;
};

struct QuestMetaInfo {
    uint16_t questId = 0;
    uint16_t groupId = 0;
    bool isMainQuest = false;
    uint8_t completeType = 0; // 0=talk NPC, 1=collect item, 2=deliver/use item, 3=interact NPC/object, 4=hunt monster, 6=story/travel, 7=event
    uint8_t flags = 0;        // bit 0x01 = repeatable, bit 0x20 = hidden/internal quest
    int16_t beginNpcId = -1;
    int16_t endNpcId = -1;
    int16_t targetMapId = -1;
    uint16_t linkStart = 0;
    uint8_t linkCount = 0;
    std::string title;
    std::string summary;
    std::string completeSummary;
    std::vector<QuestObjectiveDef> objectives;
};

struct BuffMetaInfo {
    std::string name;
    bool isDebuff = false;
    int8_t iconIdx = -1;
    int8_t bodyEffectId = -1; // BUFFDATABASE[+6] or CHARACTERSTATEBASE[+0]
    int8_t topEffectId = -1;  // BUFFDATABASE[+7]
};

struct PortraitDrawSpec {
    bool valid = false;
    int rowIdx = -1;
    int sheetIdx = -1;     // 0..8 -> portrait%d.png
    int basePieceIdx = -1; // PORTRAITBASE[row][6]
    int exprPieceIdx = -1; // PORTRAITBASE[row][7 + emotion] for emotion 1..3, else -1
    int miniIconIdx = -1;  // PORTRAITBASE[row][3] (UI3[0..19])
};

struct AnimTypeInfo {
    bool valid = false;
    uint8_t packId = 0;
    uint16_t animBaseChunk = 0;
    int16_t effectBase[2] = {-1, -1};
    int8_t effectFrame[2] = {-1, -1};
};

struct MonsterDataInfo {
    uint16_t id = 0;
    std::string name;
    int level = 1;
    int grade = 0;
    int maxHp = 60;
    int exp = 20;
    int physDmg = 8;
    int physDef = 2;
    uint8_t attackDelay = 15;
    uint8_t moveSpeed = 4;
    uint8_t sightTiles = 6;
    uint8_t monFlags = 0;      // r[27]: 0x01=passive, 0x02=immobile
    bool isPassive() const { return (monFlags & 0x01u) != 0u; }
    bool isImmobile() const { return (monFlags & 0x02u) != 0u; }
    uint8_t packIdx = 0;
    uint16_t animIdx = 0;
    int8_t displayType = 2;
    uint8_t displayInfo = 0;
    uint16_t animTypeId = 0;
    int16_t paletteId = -1;
    uint16_t sfxHit = 0;
    uint16_t sfxDeath = 0;
    // 1:1 CHAR_UpdateAttrFromMonster @0x787e4
    uint16_t atkRating = 0;    // r[13..14] -> attr(0)
    uint16_t defRating = 0;    // r[15..16] -> attr(1)
    int magResPermille = 0;    // r[19] * 10 -> attr(16)
    int critPermille = 0;      // r[20] * 10 -> attr(10)
    int evadePermille = 0;     // r[21] * 10 -> attr(6)
    int bossResist = 0;        // (r[3] == 2) ? 800 : 0 -> attr(20)
    std::array<int16_t, 20> costume{};
    MonsterDataInfo() { costume.fill(-1); }
};

struct ClassStarterInfo {
    int str = 10, dex = 10, vit = 10, intel = 10, men = 10, luk = 10;
    uint16_t starterActId = 14;
    uint16_t starterWeaponId = 80;
    uint16_t showcaseHeadId = 0;
    uint16_t showcaseArmorId = 0;
    uint16_t showcaseWeaponId = 0;
    uint16_t showcaseOffhandId = 0;
    int portraitIdx = 0;
    std::string name;
    std::string weaponTypeLabel;
    std::string desc;
    std::array<int16_t, 20> defaultCostume{};
    ClassStarterInfo() { defaultCostume.fill(-1); }
};

struct EffectInfoData {
    bool valid = false;
    uint16_t animChunkIdx = 0;
    uint8_t flags = 0;
    int8_t layer = 1;
    int8_t packId = 1;

    // T37 tracks address directional i_effect chunks directly, without a T59 ID.
    static EffectInfoData actionTrack(uint16_t base, int facing) {
        EffectInfoData fx{};
        fx.valid = true;
        fx.packId = 1;
        fx.layer = 0;
        const int dir = facing & 3;
        fx.animChunkIdx = static_cast<uint16_t>(base + (dir == 3 ? 1 : dir));
        return fx;
    }
};

struct NpcAbilityData {
    int classId = 0;
    int level = 1;
    int str = 0, dex = 0, vit = 0, intel = 0, men = 0, luk = 0;
    bool hasStats = false;
    uint16_t headId = 0;
    uint16_t armorId = 0;
    uint16_t weaponId = 0;
    uint16_t offhandId = 0;
    std::array<uint16_t, 8> equipSlots{};
    std::vector<uint16_t> openSkills;
    std::vector<std::pair<uint16_t, uint8_t>> skills;
};

struct ActUnitEntry {
    uint8_t utype = 0;       // r[0]: 0=PhysDD, 1=MagDD, 2=Buff, 3=State, 4=PassiveAttr, 5=Heal, 6=AtkUnlock, 8=Summon, 10=TempAttrPush, 11=TempAttrPop, 12=ResetCd, 13=SummonBomb
    uint8_t scope = 0;       // r[1]: 0=passive, 1=self, 2=single enemy, 3=AoE enemy, 4=single ally, 5=all party, 6=diversion, 9=cone/cleave enemy, 10=summon
    uint8_t condId = 0;      // r[2]: CONDITIONBASE id (for utype 4)
    uint8_t param = 0;       // r[3]: attrId / buffId / stateId / actId
    uint8_t op = 0;          // r[4]: UTIL_Calculate op
    uint16_t f1Tid = 0;      // u16[5]: memorytext_e formula 1
    uint16_t f2Tid = 0;      // u16[7]: memorytext_e formula 2
    int8_t hitEffectId = -1; // i8[9]
    uint8_t hitSfxId = 255;  // u8[10]
};

struct BuffUnitEntry {
    uint8_t type = 0;        // r[0]: 0=attr, 1=primary stat, 2=HP DoT/HoT, 3=MP tick, 4=state link
    uint8_t attrOrState = 0; // r[1]: attrId / statId / stateId
    uint8_t op = 0;          // r[2]: UTIL_Calculate op
    uint16_t exprTid = 0;    // u16[3]: memorytext_e formula
};

struct ActSkillData {
    uint8_t targetType=0;
    uint8_t condition=0;
    uint16_t actId = 0;
    std::string name;
    int mpCost = 12;
    float cooldownSec = 3.0f;
    float damageMult = 1.6f;
    float rangePx = 56.0f;
    bool isAoe = false;
    bool isHeal = false;
    bool isMagic = false;
    bool isProjectile = false;
    bool triggersShake = false;
    uint8_t hitCount = 1;
    uint8_t scaleOp = 6;
    int32_t scalePermille = 1000;
    int32_t flatBonus = 0;
    bool buffTargetSelf = true;
    float buffDurationSec = 15.0f;
    float stunSec = 0.0f;
    int32_t healPermille = 0;
    int32_t healFlat = 0;
    uint8_t unlockLevel = 1;
    uint8_t maxLevel = 15;
    uint8_t stepLevel = 3;
    uint16_t effectId = 0;
    int16_t actHitSfxId = -1; // 1:1 ACTDATABASE[+28..29] (CHAR_PlayHitSound @0x07de72)
    int16_t castEffectId1 = -1;
    int16_t castEffectId2 = -1;
    int16_t castEffectId3 = -1;
    int16_t castSfxId = -1;
    int16_t hitEffectId = -1;
    uint16_t buffId = 0;
    int8_t transmitId = -1;
};

struct ActTransmitData {
    bool valid = false;
    int8_t transmitId = -1;       // ACTDATABASE[+8]
    uint8_t mode = 1;             // T27 r[0]: 0=ground/fixed, 1=straight/homing, 2=radiate
    uint8_t flags = 0;            // T27 r[1]
    uint16_t visualId = 0;        // T27 u16[2]: sprite/effect visual index
    uint8_t param4 = 0;           // T27 r[4]
    int8_t impactEffectId = -1;   // T27 i8[5]: impact effectId (ACTTRANS_ProcessAction @0x70932)
    uint8_t param6 = 0;           // T27 r[6]
    int8_t addIdx = -1;           // T27 i8[7]: index into T30 ACTTRANSMIT_ADDBASE
    int16_t spawnOffsetX = 0;     // T30 i16[1]
    int16_t spawnOffsetY = -12;   // T30 i16[3]
    float speedPxPerSec = 240.0f; // T30 u8[10] * 16.0f (default 240)
};

struct QuestRewardInfo {
    int exp = 120;
    int gold = 50;
    uint16_t nextQuestId = 0;
    std::vector<std::pair<uint16_t, int>> items;
};

struct MonsterDropEntry {
    uint16_t itemId = 0;
    uint8_t chancePct = 100;
    bool isQuestDrop = false;
};

struct MonsterSkillEntry {
    uint8_t actId = 0;
    uint8_t delayTicks = 0;
    uint16_t shoutTextId = 0;
    uint8_t shoutFlag = 0;
};

struct WorldMapNodeInfo {
    uint8_t nodeId = 0;
    uint8_t flags = 0;
    std::array<int8_t, 4> neighbors{-1, -1, -1, -1}; // 0=Up, 1=Down, 2=Left, 3=Right
    int16_t x = 0;
    int16_t y = 0;
    int16_t targetMapId = -1;
    std::string name;
};

struct MixtureIngredient {
    int16_t itemId = -1;
    uint8_t count = 0;
};

struct MixtureRecipeInfo {
    uint16_t recipeId = 0;
    uint16_t resultItemId = 0;
    bool isSpecial = false;
    std::array<MixtureIngredient, 5> ingredients{};
};

struct NpcDataInfo {
    uint16_t id = 0;
    std::string name;
    uint8_t flags = 0;
    uint8_t spritePack = 0;
    uint16_t animIdx = 0;
    uint16_t descId = 0;
    int8_t displayType = 4;
    uint8_t displayInfo = 0;
    uint16_t animTypeId = 0;
    int16_t paletteId = -1;
    bool usesCharPack = false;
    std::array<int16_t, 20> costume{};
    NpcDataInfo() { costume.fill(-1); }
};

struct AreaBox {
    int8_t left = 8;
    int8_t right = 8;
    int8_t top = 8;
    int8_t bottom = 8;
};

struct MonsterDropRoll {
    bool isGold = false;
    uint16_t itemId = 0;
    uint16_t count = 1;
    int32_t goldAmount = 0;
};

class GameDatabase {
public:
    bool load(const std::string& resDir);

    const std::vector<CharClassInfo>& charClasses() const { return classes_; }
    const std::vector<SkillInfo>& activeSkillsForClass(uint8_t classId) const;
    const std::vector<SkillInfo>& passiveSkillsForClass(uint8_t classId) const;
    BuffEffectSummary evalPassiveSkillBonus(uint16_t actId, int skillLevel = 1) const;
    std::string className(int classId) const;
    const MapColorSet& mapColorSet(uint8_t colorSetId) const;
    const MapInfo& mapInfo(uint16_t mapId) const;
    size_t mapCount() const { return mapInfos_.size(); }

    const std::string& mapName(uint16_t mapId) const;
    std::string bgmFilename(uint8_t bgmId) const;
    std::string sfxFilename(int16_t sfxId) const;
    const std::string& itemName(uint16_t itemId) const;
    int itemIconId(uint16_t itemId) const;
    int itemEquipSlot(uint16_t itemId) const;
    int itemReqLevel(uint16_t itemId) const;
    uint8_t itemClassId(uint16_t itemId) const;
    uint8_t itemClassFlags(uint16_t itemId) const;
    uint8_t itemFlags(uint16_t itemId) const;
    uint8_t itemClassMask(uint16_t itemId) const;
    bool isItemStackable(uint16_t itemId) const;
    static bool isBackpackItem(uint16_t id) {
        return (id >= 1 && id <= 4) || (id >= 639 && id <= 641);
    }
    bool isQuestItem(uint16_t itemId) const;
    bool isTwoHandedWeapon(uint16_t itemId) const;
    bool isDualWieldWeapon(uint16_t itemId) const;
    int maxCharacterLevel() const;
    void itemComputedStats(uint16_t itemId, uint8_t grade, uint8_t enchantLevel,
                           int& outMinDmg, int& outMaxDmg, int& outDef, int& outMagDef) const;
    bool canEquipItem(uint16_t itemId, int charLevel, int classId, std::string* outReason = nullptr,
                      int targetSlot = -1) const;
    int itemBasePrice(uint16_t itemId, uint8_t optionCount = 0, uint8_t enchantLevel = 0, uint8_t grade = 2) const;
    int itemBuyPrice(uint16_t itemId, bool isStallNpc = false, uint8_t optionCount = 0, uint8_t enchantLevel = 0, uint8_t grade = 2) const;
    int itemSellPrice(uint16_t itemId, uint8_t optionCount = 0, uint8_t enchantLevel = 0, uint8_t grade = 2) const;
    bool isItemSellable(uint16_t itemId) const;
    int16_t constBaseValue(uint16_t idx, int16_t fallback) const;
    std::vector<uint16_t> dealItemsForNpc(uint16_t npcId, int heroLevel = 1, int mapLevel = 1, uint32_t* rngSeed = nullptr) const;
    std::vector<uint8_t> npcFuncIds(uint16_t npcId) const;
    uint8_t npcFuncType(uint8_t funcId) const;
    std::string npcFuncLabel(uint8_t funcId) const;
    bool isShopNpc(uint16_t npcId) const;
    bool isMixtureNpc(uint16_t npcId) const;
    bool isInnNpc(uint16_t npcId) const;
    bool isStorageNpc(uint16_t npcId) const;
    size_t mixtureRecipeCount() const;
    MixtureRecipeInfo mixtureRecipe(uint16_t idx) const;
    bool isMercenarySoulItem(uint16_t itemId) const;
    bool isBlessedMercenarySeal(uint16_t itemId) const;
    bool isRecipeBookItem(uint16_t itemId) const;
    bool isSkillBookItem(uint16_t itemId) const;
    size_t worldMapNodeCount() const;
    WorldMapNodeInfo worldMapNode(uint8_t nodeId) const;
    int worldMapNodeForMap(int mapId) const;
    int worldMapNextNode(int nodeId, int dir0to3) const;
    ItemRecoverInfo itemRecoverInfo(uint16_t itemId) const;
    const std::string& itemOptionName(uint8_t optId) const;
    static const char* equipSlotLabel(int slot0to7);
    const std::string& actName(uint16_t actId) const;
    int skillAtlasIndexForAct(uint16_t actId) const;
    struct SkillChange {
        std::string label;
        int before=0, after=0;
        bool percent=false,penalty=false;
    };
    std::array<SkillChange,3> skillChanges(uint16_t actId,int currentLevel) const;
    int itemBuffId(uint16_t itemId) const;
    bool itemOptionPercent(uint8_t option) const;
    const std::string& monsterName(uint16_t monId) const;
    const std::string& npcName(uint16_t npcId) const;
    std::string npcGreetingText(uint16_t npcId) const;
    int portraitIconForChar(uint8_t ctype, uint16_t charId, int fallbackClassId = -1) const;
    PortraitDrawSpec portraitSpecForChar(uint8_t ctype, uint16_t charId, int emotion = 0) const;
    const std::string& questName(uint16_t questId) const;
    const std::vector<uint16_t>& questDropMonstersForItem(uint16_t itemId) const;
    BuffMetaInfo buffMeta(uint16_t buffId) const;
    BuffEffectSummary evalBuffEffect(uint16_t buffId, int skillLevel = 1) const;
    BuffMetaInfo charStateMeta(uint8_t stateId) const;
    QuestMetaInfo questMeta(uint16_t questId) const;
    uint16_t questCount() const;
    bool isQuestReadyToBegin(uint16_t questId, const std::function<uint8_t(uint16_t)>& getQuestState) const;
    std::vector<uint16_t> questsOfferedByNpc(uint16_t npcId, const std::function<uint8_t(uint16_t)>& getQuestState) const;
    bool hasQuestOfferedByNpc(uint16_t npcId, const std::function<uint8_t(uint16_t)>& getQuestState) const;
    ClassStarterInfo classStarterInfo(int classId) const;
    MonsterDataInfo monsterStats(uint16_t monId) const;
    int weaponAttackDelay(uint16_t weaponItemId) const;
    int neededLevelForSkill(uint16_t actId, int targetSkillLevel) const;
    int evalActManaCost(uint16_t actId, int skillLevel = 1) const;
    int actUnitsFor(uint16_t actId, std::array<ActUnitEntry, 8>& out,
                    uint8_t* outUnlockLevel = nullptr, uint8_t* outActCondId = nullptr) const;
    int buffUnitsFor(uint16_t buffId, std::array<BuffUnitEntry, 6>& out,
                     uint8_t* outFlags = nullptr, float* outDurationSec = nullptr,
                     int skillLevel = 1) const;
    ActSkillData actSkillMeta(uint16_t actId, int skillLevel = 1) const;
    ActTransmitData actTransmitInfo(uint16_t actId) const;
    EffectInfoData effectInfo(uint16_t effectId) const;
    uint8_t basicAttackActId(int classId, uint16_t weaponItemId) const;
    /// 1:1 CHAR_PlayHitSound @0x7dda0 + T13 ITEMCLASSBASE[+8/+10/+12]
    int16_t weaponHitSfxId(uint16_t weaponItemId, int classId, bool crit, bool miss) const;
    /// 1:1 ACTUNITBASE[+10] / ACTDATABASE[+28..29] hit SFX (255 / -1 = none)
    int16_t actHitSfxId(uint16_t actId) const;
    int faceOffsetForChar(uint8_t charType, uint16_t refId, int classId) const;
    std::string ambientSfxFilename(int16_t ambientSfxId) const;
    QuestRewardInfo questRewards(uint16_t questId, int heroClass = 0) const;
    std::array<int16_t,20> monsterCostume(uint8_t displayInfo) const;
    NpcDataInfo npcInfo(uint16_t npcId) const;
    AnimTypeInfo animTypeInfo(uint16_t animTypeId) const;
    AnimTypeInfo resolveAnimDef(uint16_t animTypeId, uint8_t actionKind = 0, uint32_t weaponMask = 0) const;
    AnimTypeInfo resolveAnimDefForChar(uint16_t animTypeId, uint8_t actionKind,
                                       int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                                       int8_t displayType = 4, uint16_t displayInfo = 0,
                                       uint32_t stateFlags = 0) const;
    bool checkAnimCondition(uint8_t condId, int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                            int8_t displayType, uint16_t displayInfo, uint32_t stateFlags) const;
    int16_t costumePaletteId(uint8_t slotGroup, int16_t variant, int classId, bool isNpc, uint8_t npcFlags = 0) const;
    NpcAbilityData npcAbilityData(uint16_t npcId) const;
    std::array<int16_t, 20> resolveCharacterCostume(uint16_t displayInfo,
                                                    uint16_t weaponItemId = 0,
                                                    uint16_t armorItemId = 0,
                                                    uint16_t shieldItemId = 0,
                                                    uint16_t headItemId = 0) const;
    std::vector<MonsterDropEntry> monsterDropTable(uint16_t monId) const;
    std::vector<MonsterSkillEntry> monsterSkillsFor(uint16_t monId) const;
    std::string formulaText(uint16_t formulaIdx) const;
    /// 1:1 CHAR_GetAreaRect @0x75948 (T38 ANIMATIONAREABASE for dt==0, T39 ANIMATIONTYPEBASE otherwise)
    bool lookupAnimAreaBox(int displayType, int animType, AreaBox& out) const;
    /// 1:1 PARTY_AddExperience @0x991ec (EXPRESSBASE[12] normal, EXPRESSBASE[11] elite/boss)
    int monsterBaseExp(uint16_t monId) const;
    /// 1:1 CHARSYSTEM_DropItem @0x84624 (T71 DROPINFOBASE + T74 DROPMISCBASE + T73 MONSTERDROPBASE)
    void rollMonsterDrops(uint16_t monId, uint8_t monLevel, uint8_t monGrade, int itemChanceBonus,
                          std::vector<MonsterDropRoll>& out) const;
    const std::string& engineTextString(uint16_t id) const { return textEng_.get(id); }
    int itemAbilityLevel(uint16_t itemId) const;
    int itemGradeScale(int baseVal, uint8_t grade) const;
    int itemEnchantScale(int baseVal, uint8_t enchantLevel) const;
    bool isShieldItem(uint16_t itemId) const;
    bool isDoubleAttackReady(int classId, uint16_t offhandItemId) const;
    int itemWeaponDamage(uint16_t itemId, uint8_t grade = 2, uint8_t enchantLevel = 0,
                         int* outMinDmg = nullptr, int* outHitMod = nullptr,
                         int* outCritBonus = nullptr, int* outDualBonus = nullptr) const;
    int itemArmorDefense(uint16_t itemId, uint8_t grade = 2, uint8_t enchantLevel = 0,
                         int* outMagDef = nullptr, int* outEvadeMod = nullptr) const;
    struct ItemOptionMeta { int8_t kind = -1; int8_t targetId = -1; };
    struct ItemStaticOpt { uint8_t optType = 0; uint16_t optValue = 0; };
    ItemOptionMeta itemOptionMeta(uint8_t optType) const;
    int itemStaticOptions(uint16_t itemId, std::array<ItemStaticOpt, 8>& out) const;
    int itemBasePower(uint16_t itemId, int& outDef, int& outMagDef) const;
    std::string rawTextString(uint16_t id) const { return textEn_.get(id); }
    std::string textString(uint16_t id) const { return cleanGameText(textEn_.get(id)); }
    static std::string cleanGameText(const std::string& raw);

    bool reloadMemoryTextForLanguage(const std::string& resDir, int langId);
    bool isSpecialNpc(uint16_t npcId) const;
    bool isStoryCompanionNpc(uint16_t npcId) const;
    bool portalStoneLanding(int mapId, int& outTx, int& outTy) const;
    std::vector<uint16_t> randomBossCandidates(int maxTier) const;
    const GameTable* table(TableId id) const;

private:
    GameDat gameDat_;
    MemoryText textEn_;
    MemoryText textEng_;
    std::vector<CharClassInfo> classes_;
    std::array<std::vector<SkillInfo>, 6> classSkills_;
    std::array<std::vector<SkillInfo>, 6> classPassiveSkills_;
    std::unordered_map<uint16_t, uint16_t> skillAtlasByActId_;
    std::unordered_map<uint32_t, int8_t> portraitIconByKey_;
    std::unordered_map<uint16_t, std::vector<uint16_t>> questDropMonstersByItem_;
    std::unordered_map<uint16_t, std::vector<ItemStaticOpt>> itemStaticOptsByItem_;
    bool hasCostumePalettes_ = false;
    std::vector<BuffMetaInfo> buffMeta_;
    std::vector<BuffMetaInfo> stateMeta_;
    std::vector<MapColorSet> colorSets_;
    std::vector<MapInfo> mapInfos_;
    std::vector<std::string> bgmNames_;
    std::vector<std::string> sfxNames_;

    void rebuildTextCaches();

    static uint16_t readU16LE(const uint8_t* p);
    static int16_t readI16LE(const uint8_t* p);
};

} // namespace inotia3
