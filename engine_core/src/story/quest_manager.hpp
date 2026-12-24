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
    bool startWithSupplies(uint16_t id, Inventory& inv, const GameDatabase& db);
    bool isActive(uint16_t questId) const;
    bool isCompleted(uint16_t questId) const;
    uint8_t questState(uint16_t questId) const;
    void setQuestState(uint16_t questId, uint8_t newState);
    void completeQuestFlag(uint16_t questId);
    bool onMonsterKilled(uint16_t monId, const GameDatabase& db);
    bool onItemChanged(uint16_t itemId, int newCount, const GameDatabase& db);
    void reconcileItems(const std::function<int(uint16_t)>& getItemCount, const GameDatabase& db);
    bool onTalkNpc(uint16_t npcId, const GameDatabase& db);
    bool onEnterMap(int mapId, const GameDatabase& db);
    bool canTurnIn(uint16_t questId) const;
    bool turnInQuest(uint16_t questId, const GameDatabase& db, QuestRewardInfo& outReward, int heroClass = 0);
};

} // namespace inotia3::native
