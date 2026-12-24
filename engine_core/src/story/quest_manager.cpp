#include "quest_manager.hpp"

#include <algorithm>

namespace inotia3::native {

bool QuestManager::acceptQuest(uint16_t questId) {
    if (completed.count(questId) > 0) return false;
    for (const auto& q : active) {
        if (q.questId == questId) return false;
    }
    active.push_back({questId, 0, 0});
    return true;
}

bool QuestManager::startWithSupplies(uint16_t id, Inventory& inv, const GameDatabase& db) {
    if (isActive(id)) return true;
    if (isCompleted(id)) return false;
    const auto* info = db.table(TableId::QUESTINFOBASE);
    if (!info || id >= info->rowCount || info->rowSize < 32) return false;
    const auto* row = info->data.data() + id * info->rowSize;
    const unsigned first = row[29] | (row[30] << 8);
    const unsigned count = row[31];
    if (!count) return acceptQuest(id);
    const auto* supplies = db.table(TableId::QUESTPREPAREBASE);
    if (!supplies || supplies->rowSize < 4 || first + count > supplies->rowCount) return false;
    // Commit the entire starter bundle together so retrying cannot duplicate gold.
    Inventory pending = inv;
    for (unsigned i = first; i < first + count; ++i) {
        const auto* item = supplies->data.data() + i * supplies->rowSize;
        const uint16_t key = item[0] | (item[1] << 8);
        const int qty = item[2] | (item[3] << 8);
        if (!key) pending.gold += qty;
        else if (!pending.addItem(key, qty, &db)) return false;
    }
    if (!acceptQuest(id)) return false;
    inv = pending;
    return true;
}

bool QuestManager::isActive(uint16_t questId) const {
    for (const auto& q : active) {
        if (q.questId == questId) return true;
    }
    return false;
}

bool QuestManager::isCompleted(uint16_t questId) const {
    return completed.count(questId) > 0;
}

uint8_t QuestManager::questState(uint16_t questId) const {
    if (completed.count(questId) > 0) return 3;
    for (const auto& q : active) {
        if (q.questId == questId) return q.complete ? 2 : 1;
    }
    return 0;
}

void QuestManager::setQuestState(uint16_t questId, uint8_t newState) {
    if (newState == 0) {
        completed.erase(questId);
        active.erase(std::remove_if(active.begin(), active.end(),
                                    [questId](const SaveQuestRecord& q) { return q.questId == questId; }),
                     active.end());
        return;
    }
    if (newState == 1) {
        completed.erase(questId);
        for (auto& q : active) {
            if (q.questId == questId) {
                q.complete = 0;
                q.progress = 0;
                q.objProgress = {};
                return;
            }
        }
        active.push_back({questId, 0, 0, {}});
        return;
    }
    if (newState == 2) {
        completed.erase(questId);
        for (auto& q : active) {
            if (q.questId == questId) {
                q.complete = 1;
                return;
            }
        }
        active.push_back({questId, 1, 1, {}});
        return;
    }
    if (newState == 3) {
        active.erase(std::remove_if(active.begin(), active.end(),
                                    [questId](const SaveQuestRecord& q) { return q.questId == questId; }),
                     active.end());
        completed.insert(questId);
    }
}

void QuestManager::completeQuestFlag(uint16_t questId) {
    for (auto& q : active) {
        if (q.questId == questId) {
            q.complete = 1;
            return;
        }
    }
    completed.insert(questId);
}

bool QuestManager::onMonsterKilled(uint16_t monId, const GameDatabase& db) {
    bool completedAny = false;
    for (auto& q : active) {
        if (q.complete) continue;
        QuestMetaInfo meta = db.questMeta(q.questId);
        if (meta.completeType != 4) continue;
        bool matched = false;
        const size_t nObj = std::min<size_t>(meta.objectives.size(), 4u);
        for (size_t oi = 0; oi < nObj; ++oi) {
            const auto& obj = meta.objectives[oi];
            if (obj.targetId == monId || obj.targetId == 0) {
                uint16_t req = obj.requiredCount > 0 ? obj.requiredCount : 1;
                if (q.objProgress[oi] < req) {
                    q.objProgress[oi] = static_cast<uint16_t>(q.objProgress[oi] + 1);
                }
                matched = true;
            }
        }
        if (matched && nObj > 0) {
            bool allDone = true;
            uint32_t totalProg = 0;
            for (size_t oi = 0; oi < nObj; ++oi) {
                uint16_t req = meta.objectives[oi].requiredCount > 0 ? meta.objectives[oi].requiredCount : 1;
                totalProg += q.objProgress[oi];
                if (q.objProgress[oi] < req) allDone = false;
            }
            q.progress = static_cast<uint16_t>(std::min<uint32_t>(65535u, totalProg));
            if (allDone) {
                q.complete = 1;
                completedAny = true;
            }
        }
    }
    return completedAny;
}

bool QuestManager::onItemChanged(uint16_t itemId, int newCount, const GameDatabase& db) {
    bool completedAny = false;
    for (auto& q : active) {
        QuestMetaInfo meta = db.questMeta(q.questId);
        if (meta.completeType != 1 && meta.completeType != 2) continue;
        bool matched = false;
        const size_t nObj = std::min<size_t>(meta.objectives.size(), 4u);
        for (size_t oi = 0; oi < nObj; ++oi) {
            const auto& obj = meta.objectives[oi];
            if (obj.targetId == itemId) {
                uint16_t req = obj.requiredCount > 0 ? obj.requiredCount : 1;
                q.objProgress[oi] = static_cast<uint16_t>(std::max(0, std::min<int>(req, newCount)));
                matched = true;
            }
        }
        if (matched && nObj > 0) {
            bool allDone = true;
            uint32_t totalProg = 0;
            for (size_t oi = 0; oi < nObj; ++oi) {
                uint16_t req = meta.objectives[oi].requiredCount > 0 ? meta.objectives[oi].requiredCount : 1;
                totalProg += q.objProgress[oi];
                if (q.objProgress[oi] < req) allDone = false;
            }
            q.progress = static_cast<uint16_t>(std::min<uint32_t>(65535u, totalProg));
            const bool wasComplete = (q.complete != 0);
            q.complete = allDone ? 1 : 0;
            if (!wasComplete && allDone) completedAny = true;
        }
    }
    return completedAny;
}

void QuestManager::reconcileItems(const std::function<int(uint16_t)>& getItemCount, const GameDatabase& db) {
    if (!getItemCount) return;
    for (auto& q : active) {
        QuestMetaInfo meta = db.questMeta(q.questId);
        if (meta.completeType != 1 && meta.completeType != 2) continue;
        const size_t nObj = std::min<size_t>(meta.objectives.size(), 4u);
        if (nObj == 0) continue;
        bool allDone = true;
        uint32_t totalProg = 0;
        for (size_t oi = 0; oi < nObj; ++oi) {
            const auto& obj = meta.objectives[oi];
            uint16_t req = obj.requiredCount > 0 ? obj.requiredCount : 1;
            int cnt = getItemCount(obj.targetId);
            q.objProgress[oi] = static_cast<uint16_t>(std::max(0, std::min<int>(req, cnt)));
            totalProg += q.objProgress[oi];
            if (q.objProgress[oi] < req) allDone = false;
        }
        q.progress = static_cast<uint16_t>(std::min<uint32_t>(65535u, totalProg));
        q.complete = allDone ? 1 : 0;
    }
}

bool QuestManager::onTalkNpc(uint16_t npcId, const GameDatabase& db) {
    bool completedAny = false;
    for (auto& q : active) {
        if (q.complete) continue;
        QuestMetaInfo meta = db.questMeta(q.questId);
        if ((meta.completeType == 0 || meta.completeType == 3) &&
            (meta.endNpcId == static_cast<int16_t>(npcId) || meta.endNpcId < 0)) {
            q.progress = 1;
            q.complete = 1;
            completedAny = true;
        }
    }
    return completedAny;
}

bool QuestManager::onEnterMap(int mapId, const GameDatabase& db) {
    bool completedAny = false;
    for (auto& q : active) {
        if (q.complete) continue;
        QuestMetaInfo meta = db.questMeta(q.questId);
        if ((meta.completeType == 6 || meta.completeType == 7) && meta.targetMapId == mapId) {
            q.progress = 1;
            q.complete = 1;
            completedAny = true;
        }
    }
    return completedAny;
}

bool QuestManager::canTurnIn(uint16_t questId) const {
    for (const auto& q : active) {
        if (q.questId == questId) return q.complete != 0;
    }
    return false;
}

bool QuestManager::turnInQuest(uint16_t questId, const GameDatabase& db, QuestRewardInfo& outReward, int heroClass) {
    outReward = {};
    for (size_t i = 0; i < active.size(); ++i) {
        if (active[i].questId == questId) {
            QuestMetaInfo meta = db.questMeta(questId);
            if (active[i].complete == 0 && meta.completeType != 0) return false;
            outReward = db.questRewards(questId, heroClass);
            // 1:1 with QUESTSYSTEM_ChangeQuestState @0x9bc66: repeatable quest (flags & 0x01) resets to state 0
            if ((meta.flags & 0x01u) != 0u) {
                completed.erase(questId);
            } else {
                completed.insert(questId);
            }
            active.erase(active.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

} // namespace inotia3::native
