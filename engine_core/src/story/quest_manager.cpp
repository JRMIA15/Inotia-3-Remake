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

namespace {
// QUESTSYSTEM_ApplyPrepare +0xb8: type 2 uses T64 in addition to T66.
// The reagent for Q17 has a zero count, as in the objective UI it needs one.
bool supplyDelivery(const QuestMetaInfo& meta, Inventory& inv, const GameDatabase& db) {
    if (meta.objectives.empty()) return false;
    for (const auto& obj : meta.objectives) {
        int missing = std::max<int>(1, obj.requiredCount) - inv.itemCount(obj.targetId);
        if (missing <= 0) continue;
        // Preserve items deposited by earlier builds instead of issuing duplicates.
        for (size_t i = 0; i < inv.storage.size() && missing > 0;) {
            if (inv.storage[i].itemId != obj.targetId) { ++i; continue; }
            if (!inv.withdrawFromStorage(static_cast<int>(i))) return false;
            missing = std::max<int>(1, obj.requiredCount) - inv.itemCount(obj.targetId);
        }
        if (missing > 0 && !inv.addItem(obj.targetId, missing, &db)) return false;
    }
    return true;
}
}

bool QuestManager::restoreDeliveries(Inventory& inv, const GameDatabase& db) {
    bool restored = true;
    for (const auto& q : active) {
        if (isCompleted(q.questId)) continue;
        const auto meta = db.questMeta(q.questId);
        if (meta.completeType != 2) continue;
        if (!supplyDelivery(meta, inv, db)) restored = false;
    }
    reconcileItems([&](uint16_t item) { return inv.itemCount(item); }, db);
    return restored;
}

bool QuestManager::startWithSupplies(uint16_t id, Inventory& inv, const GameDatabase& db) {
    if (isActive(id)) return true;
    if (isCompleted(id)) return false;
    const auto* info = db.table(TableId::QUESTINFOBASE);
    if (!info || id >= info->rowCount || info->rowSize < 32) return false;
    const auto* row = info->data.data() + id * info->rowSize;
    const unsigned first = row[29] | (row[30] << 8);
    const unsigned count = row[31];
    const bool delivery = row[12] == 2;
    if (!count && !delivery) return acceptQuest(id);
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
    if (delivery && !supplyDelivery(db.questMeta(id), pending, db)) return false;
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

const uint8_t* QuestManager::objectChange(uint16_t id, bool monster, const GameDatabase& db) const {
    const auto* rows = db.table(TableId::QUESTOBJECTCHANGEBASE);
    if (!rows || rows->rowSize < 11 || id == 0xffff) return nullptr;
    for (size_t i = 0; i < rows->rowCount; ++i) {
        const auto* p = rows->data.data() + i * rows->rowSize;
        const uint16_t npc = p[4] | (p[5] << 8);
        if ((monster ? (p[2] | (p[3] << 8)) : npc) != id) continue;
        for (const auto& q : active) {
            if (q.complete || q.questId != (p[0] | (p[1] << 8))) continue;
            const auto m = db.questMeta(q.questId);
            for (size_t k = 0; k < m.objectives.size() && k < 4; ++k)
                if (m.objectives[k].targetId == npc && q.objProgress[k] < m.objectives[k].requiredCount)
                    return p;
        }
    }
    return nullptr;
}

bool QuestManager::onMonsterKilled(uint16_t monId, const GameDatabase& db) {
    return advanceTarget(4, monId, db);
}

// QUESTSYSTEM_OnEvent uses separate T64 counters for object interactions and kills.
bool QuestManager::advanceTarget(uint8_t type, uint16_t target, const GameDatabase& db) {
    bool completedAny = false;
    for (auto& q : active) {
        if (q.complete) continue;
        QuestMetaInfo meta = db.questMeta(q.questId);
        if (meta.completeType != type) continue;
        bool matched = false;
        const size_t nObj = std::min<size_t>(meta.objectives.size(), 4u);
        for (size_t oi = 0; oi < nObj; ++oi) {
            const auto& obj = meta.objectives[oi];
            if (obj.targetId == target) {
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

// QUESTSYSTEM_IsComplete 0x9a942: a completed T64 +4 event satisfies
// only its own objective, even if a full bag prevented receiving the item.
static uint16_t itemProgress(const QuestObjectiveDef& obj, uint16_t required, int count,
                             const std::unordered_set<uint16_t>& eventIds) {
    if (obj.completionEventId >= 0 && eventIds.count(static_cast<uint16_t>(obj.completionEventId)))
        return required;
    return static_cast<uint16_t>(std::clamp(count, 0, static_cast<int>(required)));
}

bool QuestManager::onItemChanged(uint16_t itemId, int newCount, const GameDatabase& db, const std::unordered_set<uint16_t>& eventIds) {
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
                q.objProgress[oi] = itemProgress(obj, req, newCount, eventIds);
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

void QuestManager::reconcileItems(const std::function<int(uint16_t)>& getItemCount, const GameDatabase& db, const std::unordered_set<uint16_t>& eventIds) {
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
            q.objProgress[oi] = itemProgress(obj, req, cnt, eventIds);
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
        if (meta.completeType == 0 &&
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
