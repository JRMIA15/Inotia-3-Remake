#pragma once

#include "game_database.hpp"
#include "native_save.hpp"

#include <cstdint>
#include <functional>
#include <unordered_set>
#include <vector>

namespace inotia3::native {

class QuestManager {
public:
    std::vector<SaveQuestRecord> active;
    std::unordered_set<uint16_t> completed;

    bool acceptQuest(uint16_t questId);
    bool restoreDeliveries(Inventory& inv, const GameDatabase& db);
    bool startWithSupplies(uint16_t id, Inventory& inv, const GameDatabase& db);
    bool isActive(uint16_t questId) const;
    bool isCompleted(uint16_t questId) const;
    uint8_t questState(uint16_t questId) const;
    void setQuestState(uint16_t questId, uint8_t newState);
    void completeQuestFlag(uint16_t questId);
    bool advanceTarget(uint8_t type, uint16_t target, const GameDatabase& db);
    // Returns a T65 row only while this objective still needs a target.
    const uint8_t* objectChange(uint16_t id, bool monster, const GameDatabase& db) const;
    bool onMonsterKilled(uint16_t monId, const GameDatabase& db);
    bool onItemChanged(uint16_t itemId, int newCount, const GameDatabase& db, const std::unordered_set<uint16_t>& eventIds = {});
    void reconcileItems(const std::function<int(uint16_t)>& getItemCount, const GameDatabase& db, const std::unordered_set<uint16_t>& eventIds = {});
    bool onTalkNpc(uint16_t npcId, const GameDatabase& db);
    bool onEnterMap(int mapId, const GameDatabase& db);
    bool canTurnIn(uint16_t questId) const;
    bool turnInQuest(uint16_t questId, const GameDatabase& db, QuestRewardInfo& outReward, int heroClass = 0);
};

} // namespace inotia3::native
