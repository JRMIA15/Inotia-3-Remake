#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace inotia3::native {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct Color {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;
};

struct ViewportConfig {
    int logicalW = 512; // RG DS Plus default: 512x384 integer 2x -> 1024x768
    int logicalH = 384;
    bool integerScale = true;
    bool hasSecondScreen = true;
    bool showControllerHints = true;
    // World geometry snaps to the final raster. Menus retain logical coordinates.
    float pixelsPerUnitX = 1.f;
    float pixelsPerUnitY = 1.f;
};

struct InputSnapshot {
    float moveX = 0.0f; // [-1, 1]
    float moveY = 0.0f; // [-1, 1]

    bool hasMoveInput(bool radial) const {
        constexpr float threshold = 0.15f;
        if (radial) return moveX * moveX + moveY * moveY > threshold * threshold;
        return moveX > threshold || moveX < -threshold || moveY > threshold || moveY < -threshold;
    }
    bool attack = false;
    bool interact = false;
    bool back = false;
    bool pauseActionX = false;
    bool menu = false;
    bool mapToggle = false;
    bool pageToggle = false;
    bool prevTab = false;
    bool autoBattleToggle = false;
    bool cycleParty = false;
    std::array<bool, 6> castSlot{};

    bool touchDown = false;
    bool touchJustPressed = false;
    float touchX = 0.0f;
    float touchY = 0.0f;
};

struct FocusOverlayRect {
    bool active = false;
    float cx = 0.0f;
    float cy = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

enum class PartyAiMode : uint8_t {
    Aggressive = 0,
    Assist = 1,
    HealFocus = 2,
    Hold = 3,
};

enum class AppMode : uint8_t {
    Title,
    ClassSelect,
    Gameplay,
    Cutscene,
    PauseMenu,
    Shop,
    Mixture,
    WorldMap,
    GameOver,
};

struct HudMemberView {
    bool present = false;
    bool active = false;
    int classId = 0;
    int portraitIdx = 0;
    int level = 1;
    int hp = 1;
    int maxHp = 1;
    int mp = 0;
    int maxMp = 1;
    uint32_t exp = 0;
    uint32_t nextExp = 100;
    std::string name;
    int worldX = 0;
    int worldY = 0;
};

struct HudSlotView {
    bool occupied = false;
    uint8_t kind = 0; // 0=empty, 1=skill, 2=item
    uint16_t id = 0;
    int16_t iconAtlasIdx = -1;
    int itemCount = -1;
    float cooldownRatio = 0.0f;
    float cooldownSec = 0.0f;
    bool lowMp = false;
    std::string label;
};

struct HudBuffView {
    std::string name;
    bool isDebuff = false;
    int remainingSec = 0;
    float ratio = 1.0f;
};

struct HudQuestView {
    uint16_t questId = 0;
    bool complete = false;
    std::string title;
    std::string area;
    std::string npc;
    std::string objective;
    std::string dropSource;
    int current = 0;
    int required = 1;
    std::string summary;
};

struct HudMarkerView {
    uint8_t kind = 0; // 0=portal, 1=turn-in, 2=available, 3=in progress, 4=NPC
    int tileX = 0;
    int tileY = 0;
    std::string label;
};

struct HudBagItemView {
    int bagIndex = -1;
    uint16_t itemId = 0;
    int16_t iconId = -1;
    int count = 0;
    int equipSlot = -1; // 0..7 or -1
    int dmg = 0;
    int def = 0;
    int magDef = 0;
    std::string name;
    uint8_t grade = 0;
    uint8_t enchantLevel = 0;
    uint8_t optionCount = 0;
};

struct HudReserveMercView {
    int slotIdx = 0;
    int classId = 0;
    int portraitIdx = 0;
    int level = 1;
    bool blessed = false;
    std::string name;
    std::string className;
};

struct HudSkillView {
    uint16_t actId = 0;
    int16_t iconIdx = -1;
    int level = 0;
    int mpCost = 0;
    std::string name;
};

enum class HudScope { Full, Field, Map, Quests, Touch };

struct HudSnapshot {
    // Normalized viewport bounds for HUD overlap. No quest lookups on field frames.
    std::array<Rect,48> fieldActors{};
    int fieldActorCount=0;
    AppMode mode = AppMode::Title;
    int mapId = -1;
    int mapWidth = 0;
    int mapHeight = 0;
    std::string mapName;
    int activePartyIdx = 0;
    int selectedClassId = 1;
    int shortcutPage = 0; // 0 or 6
    int gold = 0;
    int languageId = 0;
    int gameSpeed = 1;
    bool autoBattle = false;
    int statPoints = 0;
    int skillPoints = 0;
    int pauseTab = 0;
    int pauseCursor = 0;
    bool pauseDetailOpen = false;
    int shopTabMode = 0;
    bool shopIsStorage = false;
    int worldMapFocusNode = 0;
    int wipeOutCursor = 0;
    int resurrectionScrolls = 0;

    std::array<HudMemberView, 3> party{};
    std::array<HudSlotView, 6> slots{};
    std::vector<HudBuffView> activeBuffs;
    std::vector<HudQuestView> quests;
    std::vector<HudMarkerView> markers;
    std::vector<HudBagItemView> bagItems;
    std::array<HudBagItemView, 8> equipped{};
    std::vector<HudSkillView> skills;
    std::vector<HudReserveMercView> reserveMercs;

    bool cutsceneSkippable = false;
    int dialogPortraitIdx = 0;
    std::string dialogSpeaker;
    std::string dialogText;
    std::vector<std::string> choices;
};

} // namespace inotia3::native
