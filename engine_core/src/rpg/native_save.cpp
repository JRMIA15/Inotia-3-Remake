#include "native_save.hpp"

#include <zlib.h>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace inotia3::native {

namespace {

template <typename T>
void writeVal(std::vector<uint8_t>& buf, const T& v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    buf.insert(buf.end(), p, p + sizeof(T));
}

template <typename T>
bool readVal(const uint8_t* data, size_t size, size_t& off, T& out) {
    if (off + sizeof(T) > size) return false;
    std::memcpy(&out, data + off, sizeof(T));
    off += sizeof(T);
    return true;
}

void writeStr(std::vector<uint8_t>& buf, const std::string& s) {
    uint16_t n = static_cast<uint16_t>(s.size() > 255 ? 255 : s.size());
    writeVal(buf, n);
    buf.insert(buf.end(), s.begin(), s.begin() + n);
}

bool readStr(const uint8_t* data, size_t size, size_t& off, std::string& out) {
    uint16_t n = 0;
    if (!readVal(data, size, off, n) || off + n > size) return false;
    out.assign(reinterpret_cast<const char*>(data + off), n);
    off += n;
    return true;
}

bool writeBufferAtomicDurable(const std::string& path, const uint8_t* data, size_t size) {
    std::error_code ec;
    auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);

    std::string tmp = path + ".tmp";
    bool ok = false;
#ifndef _WIN32
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        size_t written = 0;
        ok = true;
        while (written < size) {
            ssize_t n = ::write(fd, data + written, size - written);
            if (n < 0) {
                if (errno == EINTR) continue;
                ok = false;
                break;
            }
            written += static_cast<size_t>(n);
        }
        if (ok) {
#ifdef __APPLE__
            ok = (::fcntl(fd, F_FULLFSYNC) == 0);
#else
            ok = (::fsync(fd) == 0);
#endif
        }
        if (::close(fd) != 0) ok = false;
    }
    if (ok) {
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
            return false;
        }
        std::string dirPath = parent.empty() ? std::string(".") : parent.string();
        int dirFd = ::open(dirPath.c_str(), O_RDONLY);
        if (dirFd >= 0) {
            ::fsync(dirFd);
            ::close(dirFd);
        }
        return true;
    }
#else
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (ofs) {
            ofs.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
            ofs.flush();
            ok = static_cast<bool>(ofs);
        }
    }
    if (ok) {
        std::filesystem::rename(tmp, path, ec);
        return !ec;
    }
#endif
    std::filesystem::remove(tmp, ec);
    return false;
}

} // namespace

bool NativeSave::saveAtomic(const std::string& path, const NativeSaveState& state) {
    std::vector<uint8_t> payload;
    writeVal(payload, state.mapId);
    writeVal(payload, state.heroX);
    writeVal(payload, state.heroY);
    writeVal(payload, state.gold);
    writeVal(payload, state.shortcutPage);

    for (int i = 0; i < 3; ++i) {
        uint8_t present = state.partyPresent[i] ? 1u : 0u;
        writeVal(payload, present);
        const Entity& e = state.party[i];
        writeVal(payload, e.classId);
        writeVal(payload, e.portraitIdx);
        writeVal(payload, e.level);
        writeVal(payload, e.exp);
        writeVal(payload, e.hp);
        writeVal(payload, e.mp);
        writeVal(payload, e.baseStats);
        writeStr(payload, e.name);
        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
            writeVal(payload, state.inventory.equipped[i][s]);
        }
    }

    uint16_t bagN = static_cast<uint16_t>(state.inventory.bag.size());
    writeVal(payload, bagN);
    for (const auto& st : state.inventory.bag) {
        writeVal(payload, st.itemId);
        writeVal(payload, st.count);
    }
    for (int i = 0; i < Inventory::kShortcutSlots; ++i) {
        writeVal(payload, state.inventory.shortcuts[i].kind);
        writeVal(payload, state.inventory.shortcuts[i].id);
    }

    uint16_t qN = static_cast<uint16_t>(state.quests.size());
    writeVal(payload, qN);
    for (const auto& q : state.quests) {
        writeVal(payload, q.questId);
        writeVal(payload, q.progress);
        writeVal(payload, q.complete);
    }

    uint16_t fN = static_cast<uint16_t>(state.storyFlags.size());
    writeVal(payload, fN);
    for (uint16_t fl : state.storyFlags) writeVal(payload, fl);

    // I3NS v2 fields
    writeVal(payload, state.activePartyIdx);
    uint16_t ceN = static_cast<uint16_t>(state.completedEvents.size());
    writeVal(payload, ceN);
    for (uint16_t ev : state.completedEvents) writeVal(payload, ev);
    uint16_t cqN = static_cast<uint16_t>(state.completedQuests.size());
    writeVal(payload, cqN);
    for (uint16_t qid : state.completedQuests) writeVal(payload, qid);
    uint16_t pnN = static_cast<uint16_t>(state.persistentNpcs.size());
    writeVal(payload, pnN);
    for (const auto& n : state.persistentNpcs) {
        writeVal(payload, n.actorType);
        writeVal(payload, n.actorId);
        writeVal(payload, n.mapId);
        writeVal(payload, n.tileX);
        writeVal(payload, n.tileY);
    }

    // Optional backward-compatible tail: stat/skill points, learned skillLevels, quest objProgress
    for (int i = 0; i < 3; ++i) {
        writeVal(payload, state.party[i].statPoints);
        writeVal(payload, state.party[i].skillPoints);
        uint16_t sc = static_cast<uint16_t>(state.party[i].skillLevels.size());
        writeVal(payload, sc);
        for (const auto& kv : state.party[i].skillLevels) {
            writeVal(payload, kv.first);
            writeVal(payload, kv.second);
        }
    }
    for (const auto& q : state.quests) {
        for (int k = 0; k < 4; ++k) writeVal(payload, q.objProgress[k]);
    }
    for (int i = 0; i < 3; ++i) {
        writeVal(payload, state.party[i].refId);
    }

    // RE-5 backward-compatible tail ("IRE5"): extended ItemStack, storage, reserve mercenaries, recipeBook, worldMapVisited
    const uint32_t kRe5TailMagic = 0x35455249u;
    writeVal(payload, kRe5TailMagic);
    auto writeItemExt = [&](const ItemStack& st) {
        writeVal(payload, st.uid);
        writeVal(payload, st.itemId);
        writeVal(payload, st.count);
        writeVal(payload, st.grade);
        writeVal(payload, st.enchantLevel);
        writeVal(payload, st.metaBits);
        const uint8_t oc = static_cast<uint8_t>(std::min<size_t>(st.optionCount, ItemStack::kMaxItemOptions));
        writeVal(payload, oc);
        for (uint8_t k = 0; k < oc; ++k) {
            writeVal(payload, st.options[k].grade);
            writeVal(payload, st.options[k].optType);
            writeVal(payload, st.options[k].optValue);
        }
    };
    const uint16_t extBagN = static_cast<uint16_t>(state.inventory.bag.size());
    writeVal(payload, extBagN);
    for (uint16_t i = 0; i < extBagN; ++i) writeItemExt(state.inventory.bag[i]);
    for (int p = 0; p < 3; ++p) {
        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
            writeItemExt(state.inventory.equippedItems[p][s]);
        }
    }
    const uint16_t stN = static_cast<uint16_t>(state.inventory.storage.size());
    writeVal(payload, stN);
    for (uint16_t i = 0; i < stN; ++i) writeItemExt(state.inventory.storage[i]);
    for (size_t i = 0; i < MercenaryManager::kMaxReserveSlots; ++i) {
        const auto& rm = state.reserveMercenaries[i];
        const uint8_t occ = rm.occupied ? 1u : 0u;
        const uint8_t bls = rm.blessed ? 1u : 0u;
        writeVal(payload, occ);
        writeVal(payload, bls);
        if (!rm.occupied) continue;
        writeVal(payload, rm.entity.classId);
        writeVal(payload, rm.entity.portraitIdx);
        writeVal(payload, rm.entity.level);
        writeVal(payload, rm.entity.exp);
        writeVal(payload, rm.entity.hp);
        writeVal(payload, rm.entity.mp);
        writeVal(payload, rm.entity.baseStats);
        writeVal(payload, rm.entity.statPoints);
        writeVal(payload, rm.entity.skillPoints);
        writeStr(payload, rm.entity.name);
        for (int s = 0; s < Inventory::kEquipSlots; ++s) writeVal(payload, rm.equipped[s]);
        writeVal(payload, rm.entity.refId);
        const uint16_t skN = static_cast<uint16_t>(rm.entity.skillLevels.size());
        writeVal(payload, skN);
        for (const auto& kv : rm.entity.skillLevels) {
            writeVal(payload, kv.first);
            writeVal(payload, kv.second);
        }
    }
    payload.insert(payload.end(), state.recipeBookBits.begin(), state.recipeBookBits.end());
    payload.insert(payload.end(), state.worldMapVisited.begin(), state.worldMapVisited.end());

    // Optional native-only tail. Older readers stop after worldMapVisited.
    if (state.prologue.present) {
        const auto& backup = state.prologue;
        const auto& e = backup.hero;
        writeVal<uint32_t>(payload, 0x314f5250u); // PRO1
        writeVal(payload, e.pos.x);
        writeVal(payload, e.pos.y);
        writeVal(payload, e.facing);
        writeVal(payload, e.classId);
        writeVal(payload, e.portraitIdx);
        writeVal(payload, e.level);
        writeVal(payload, e.exp);
        writeVal(payload, e.baseStats);
        writeVal(payload, e.statPoints);
        writeVal(payload, e.skillPoints);
        writeStr(payload, e.name);
        writeVal<uint16_t>(payload, static_cast<uint16_t>(e.skillLevels.size()));
        for (const auto& skill : e.skillLevels) {
            writeVal(payload, skill.first);
            writeVal(payload, skill.second);
        }
        for (auto item : backup.equipment) writeVal(payload, item);
        for (const auto& item : backup.equipmentItems) writeItemExt(item);
        for (const auto& sc : backup.shortcuts) {
            writeVal(payload, sc.kind);
            writeVal(payload, sc.id);
        }
        writeVal(payload, backup.page);
    }
    // Independent optional native tail. Departed characters do not occupy a
    // player-controlled mercenary slot, nor do they leave equipment behind.
    if (!state.absentStoryMembers.empty()) {
        if (state.absentStoryMembers.size() > 256) return false;
        writeVal<uint32_t>(payload, 0x31595453u); // STY1
        writeVal<uint16_t>(payload, static_cast<uint16_t>(state.absentStoryMembers.size()));
        for (const auto& entry : state.absentStoryMembers) {
            const auto& e = entry.character;
            writeVal(payload, e.refId);
            writeVal(payload, e.classId);
            writeVal(payload, e.portraitIdx);
            writeVal(payload, e.level);
            writeVal(payload, e.exp);
            writeVal(payload, e.hp);
            writeVal(payload, e.mp);
            writeVal(payload, e.baseStats);
            writeVal(payload, e.statPoints);
            writeVal(payload, e.skillPoints);
            writeStr(payload, e.name);
            writeVal<uint16_t>(payload, static_cast<uint16_t>(e.skillLevels.size()));
            for (const auto& skill : e.skillLevels) {
                writeVal(payload, skill.first);
                writeVal(payload, skill.second);
            }
            for (auto id : entry.equipment) writeVal(payload, id);
            for (const auto& item : entry.equipmentItems) writeItemExt(item);
        }
    }

    // Optional QIT1 tail after PRO1 / STY1. Old saves have no pending grants.
    if (!state.pendingQuestItems.empty()) {
        writeVal<uint32_t>(payload, 0x31544951u);
        writeVal<uint32_t>(payload, static_cast<uint32_t>(state.pendingQuestItems.size()));
        for (auto id : state.pendingQuestItems) writeVal(payload, id);
    }
    // Optional BAR1 after PRO1/STY1/QIT1. The active bar remains in the v2 prefix.
    // Store only non-empty inactive bars, indexed by their serialized owner.
    auto writeBar = [&](uint16_t owner, const Entity& e) {
        for (const auto& entry : e.storedShortcuts) {
            if (!entry.kind) continue;
            writeVal<uint32_t>(payload, 0x31524142u);
            writeVal(payload, owner);
            for (const auto& sc : e.storedShortcuts) {
                writeVal(payload, sc.kind);
                writeVal(payload, sc.id);
            }
            break;
        }
    };
    for (int i = 0; i < 3; ++i)
        if (i != state.activePartyIdx && state.partyPresent[i]) writeBar(i, state.party[i]);
    for (size_t i = 0; i < state.reserveMercenaries.size(); ++i)
        if (state.reserveMercenaries[i].occupied)
            writeBar(static_cast<uint16_t>(3 + i), state.reserveMercenaries[i].entity);
    for (size_t i = 0; i < state.absentStoryMembers.size(); ++i)
        writeBar(static_cast<uint16_t>(3 + state.reserveMercenaries.size() + i), state.absentStoryMembers[i].character);
    // Optional POS1 tail: persist non-default NPC action poses (4=Dead, 5=Knee) without breaking older I3NS v2 saves.
    bool hasAnyPose = false;
    for (const auto& rec : state.persistentNpcs) {
        if (rec.actionPose >= 0) { hasAnyPose = true; break; }
    }
    if (hasAnyPose) {
        writeVal<uint32_t>(payload, 0x31534f50u); // POS1
        writeVal<uint16_t>(payload, static_cast<uint16_t>(state.persistentNpcs.size()));
        for (const auto& rec : state.persistentNpcs) writeVal<int8_t>(payload, rec.actionPose);
    }
    // Optional MEQ1 tail: full ItemStack metadata for reserve mercenaries' equipped gear.
    uint16_t meqCount = 0;
    for (const auto& rm : state.reserveMercenaries) {
        if (rm.occupied) ++meqCount;
    }
    if (meqCount > 0) {
        writeVal<uint32_t>(payload, 0x3151454du); // MEQ1
        writeVal<uint16_t>(payload, meqCount);
        for (size_t i = 0; i < state.reserveMercenaries.size(); ++i) {
            const auto& rm = state.reserveMercenaries[i];
            if (!rm.occupied) continue;
            writeVal<uint8_t>(payload, static_cast<uint8_t>(i));
            for (int s = 0; s < Inventory::kEquipSlots; ++s) {
                writeItemExt(rm.equippedItems[s]);
            }
        }
    }
    // Optional TMB1 tail: dead mercenary tombstones across maps.
    if (!state.tombstones.empty()) {
        const uint16_t tbN = static_cast<uint16_t>(std::min<size_t>(state.tombstones.size(), 32u));
        writeVal<uint32_t>(payload, 0x31424d54u); // TMB1
        writeVal<uint16_t>(payload, tbN);
        for (uint16_t i = 0; i < tbN; ++i) {
            const auto& tb = state.tombstones[i];
            writeVal(payload, tb.mapId);
            writeVal(payload, tb.mercSlot);
            writeVal(payload, tb.x);
            writeVal(payload, tb.y);
        }
    }
    // Optional BAT1 tail. The legacy export and the existing v2 prefix are unchanged.
    if (!state.storyEnemies.empty()) {
        if (state.storyEnemies.size() > 65535) return false;
        writeVal<uint32_t>(payload, 0x31544142u);
        writeVal<uint16_t>(payload, static_cast<uint16_t>(state.storyEnemies.size()));
        for (const auto& enemy : state.storyEnemies) {
            writeVal(payload, enemy.refId);
            writeVal(payload, enemy.x);
            writeVal(payload, enemy.y);
            writeVal(payload, enemy.hp);
        }
    }
    uint32_t crc = static_cast<uint32_t>(crc32(0L, payload.data(), static_cast<uInt>(payload.size())));
    uint32_t magic = kMagic, ver = kVersion, len = static_cast<uint32_t>(payload.size());

    std::vector<uint8_t> outBuf;
    outBuf.reserve(16 + payload.size());
    writeVal(outBuf, magic);
    writeVal(outBuf, ver);
    writeVal(outBuf, len);
    writeVal(outBuf, crc);
    outBuf.insert(outBuf.end(), payload.begin(), payload.end());
    return writeBufferAtomicDurable(path, outBuf.data(), outBuf.size());
}

bool NativeSave::load(const std::string& path, NativeSaveState& out) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    auto sz = ifs.tellg();
    if (sz < 16) return false;
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(raw.data()), sz)) return false;

    size_t off = 0;
    uint32_t magic = 0, ver = 0, len = 0, crc = 0;
    if (!readVal(raw.data(), raw.size(), off, magic) || magic != kMagic) return false;
    if (!readVal(raw.data(), raw.size(), off, ver) || (ver != 1u && ver != kVersion)) return false;
    if (!readVal(raw.data(), raw.size(), off, len) || raw.size() < off + 4u ||
        static_cast<size_t>(len) > raw.size() - off - 4u) return false;
    if (!readVal(raw.data(), raw.size(), off, crc)) return false;

    const uint8_t* p = raw.data() + off;
    uint32_t calc = static_cast<uint32_t>(crc32(0L, p, len));
    if (calc != crc) return false;

    // Older payloads omit inactive bars and story records.
    for (auto& member : out.party) member.storedShortcuts = {};
    out.reserveMercenaries = {};
    out.absentStoryMembers.clear();
    out.storyEnemies.clear();
    out.tombstones.clear();

    size_t po = 0;
    if (!readVal(p, len, po, out.mapId) || !readVal(p, len, po, out.heroX) ||
        !readVal(p, len, po, out.heroY) || !readVal(p, len, po, out.gold) ||
        !readVal(p, len, po, out.shortcutPage)) return false;
    out.inventory.gold = out.gold;
    out.prologue = {};

    for (int i = 0; i < 3; ++i) {
        uint8_t present = 0;
        if (!readVal(p, len, po, present)) return false;
        out.partyPresent[i] = (present != 0);
        Entity& e = out.party[i];
        if (!readVal(p, len, po, e.classId) || !readVal(p, len, po, e.portraitIdx) ||
            !readVal(p, len, po, e.level) || !readVal(p, len, po, e.exp) ||
            !readVal(p, len, po, e.hp) || !readVal(p, len, po, e.mp) ||
            !readVal(p, len, po, e.baseStats) || !readStr(p, len, po, e.name)) return false;
        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
            if (!readVal(p, len, po, out.inventory.equipped[i][s])) return false;
        }
    }

    uint16_t bagN = 0;
    if (!readVal(p, len, po, bagN)) return false;
    out.inventory.bag.resize(bagN);
    for (uint16_t i = 0; i < bagN; ++i) {
        if (!readVal(p, len, po, out.inventory.bag[i].itemId) ||
            !readVal(p, len, po, out.inventory.bag[i].count)) return false;
    }
    for (int i = 0; i < Inventory::kShortcutSlots; ++i) {
        if (!readVal(p, len, po, out.inventory.shortcuts[i].kind) ||
            !readVal(p, len, po, out.inventory.shortcuts[i].id)) return false;
    }

    uint16_t qN = 0;
    if (!readVal(p, len, po, qN)) return false;
    out.quests.resize(qN);
    for (uint16_t i = 0; i < qN; ++i) {
        if (!readVal(p, len, po, out.quests[i].questId) ||
            !readVal(p, len, po, out.quests[i].progress) ||
            !readVal(p, len, po, out.quests[i].complete)) return false;
    }

    uint16_t fN = 0;
    if (!readVal(p, len, po, fN)) return false;
    out.storyFlags.resize(fN);
    for (uint16_t i = 0; i < fN; ++i) {
        if (!readVal(p, len, po, out.storyFlags[i])) return false;
    }

    out.activePartyIdx = 0;
    out.completedEvents.clear();
    out.completedQuests.clear();
    out.persistentNpcs.clear();
    if (ver >= 2u) {
        if (!readVal(p, len, po, out.activePartyIdx)) return false;
        uint16_t ceN = 0;
        if (!readVal(p, len, po, ceN)) return false;
        out.completedEvents.resize(ceN);
        for (uint16_t i = 0; i < ceN; ++i) {
            if (!readVal(p, len, po, out.completedEvents[i])) return false;
        }
        uint16_t cqN = 0;
        if (!readVal(p, len, po, cqN)) return false;
        out.completedQuests.resize(cqN);
        for (uint16_t i = 0; i < cqN; ++i) {
            if (!readVal(p, len, po, out.completedQuests[i])) return false;
        }
        uint16_t pnN = 0;
        if (!readVal(p, len, po, pnN)) return false;
        out.persistentNpcs.resize(pnN);
        for (uint16_t i = 0; i < pnN; ++i) {
            auto& n = out.persistentNpcs[i];
            if (!readVal(p, len, po, n.actorType) || !readVal(p, len, po, n.actorId) ||
                !readVal(p, len, po, n.mapId) || !readVal(p, len, po, n.tileX) ||
                !readVal(p, len, po, n.tileY)) return false;
        }
        // Optional backward-compatible tail: older v2 saves have po == len and remain valid
        if (po < len) {
            for (int i = 0; i < 3; ++i) {
                int sp = 0, skp = 0;
                uint16_t sc = 0;
                if (!readVal(p, len, po, sp) || !readVal(p, len, po, skp) || !readVal(p, len, po, sc)) break;
                out.party[i].statPoints = sp;
                out.party[i].skillPoints = skp;
                out.party[i].skillLevels.clear();
                for (uint16_t k = 0; k < sc; ++k) {
                    uint16_t aid = 0;
                    uint8_t lv = 0;
                    if (!readVal(p, len, po, aid) || !readVal(p, len, po, lv)) break;
                    if (lv > 0) out.party[i].skillLevels[aid] = lv;
                }
            }
            for (auto& q : out.quests) {
                for (int k = 0; k < 4; ++k) {
                    if (!readVal(p, len, po, q.objProgress[k])) break;
                }
            }
            if (po < len) {
                for (int i = 0; i < 3; ++i) {
                    uint16_t rid = 0;
                    if (!readVal(p, len, po, rid)) break;
                    out.party[i].refId = rid;
                }
            }
            // Optional RE-5 tail ("IRE5")
            if (po + 4 <= len) {
                size_t savePo = po;
                uint32_t tailMagic = 0;
                if (readVal(p, len, po, tailMagic) && tailMagic == 0x35455249u) {
                    auto readItemExt = [&](ItemStack& st) -> bool {
                        st = ItemStack{};
                        uint8_t oc = 0;
                        if (!readVal(p, len, po, st.uid) || !readVal(p, len, po, st.itemId) ||
                            !readVal(p, len, po, st.count) || !readVal(p, len, po, st.grade) ||
                            !readVal(p, len, po, st.enchantLevel) || !readVal(p, len, po, st.metaBits) ||
                            !readVal(p, len, po, oc)) return false;
                        st.optionCount = static_cast<uint8_t>(std::min<size_t>(oc, ItemStack::kMaxItemOptions));
                        for (uint8_t k = 0; k < oc; ++k) {
                            uint8_t g = 0, t = 0;
                            uint16_t v = 0;
                            if (!readVal(p, len, po, g) || !readVal(p, len, po, t) || !readVal(p, len, po, v)) return false;
                            if (k < ItemStack::kMaxItemOptions) st.options[k] = {g, t, v};
                        }
                        return true;
                    };
                    std::vector<ItemStack> tmpBag;
                    std::array<std::array<ItemStack, Inventory::kEquipSlots>, 3> tmpEquipItems{};
                    std::vector<ItemStack> tmpStorage;
                    std::array<MercenaryManager::ReserveMercenary, MercenaryManager::kMaxReserveSlots> tmpReserve{};
                    std::array<uint8_t, 7> tmpRecipe{};
                    std::array<uint8_t, 256> tmpVisited{};

                    uint16_t extBagN = 0;
                    if (!readVal(p, len, po, extBagN)) return false;
                    tmpBag.resize(extBagN);
                    for (uint16_t i = 0; i < extBagN; ++i) {
                        if (!readItemExt(tmpBag[i])) return false;
                    }
                    for (int pr = 0; pr < 3; ++pr) {
                        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
                            if (!readItemExt(tmpEquipItems[pr][s])) return false;
                        }
                    }
                    uint16_t stN = 0;
                    if (!readVal(p, len, po, stN)) return false;
                    tmpStorage.resize(stN);
                    for (uint16_t i = 0; i < stN; ++i) {
                        if (!readItemExt(tmpStorage[i])) return false;
                    }
                    for (size_t i = 0; i < MercenaryManager::kMaxReserveSlots; ++i) {
                        uint8_t occ = 0, bls = 0;
                        if (!readVal(p, len, po, occ) || !readVal(p, len, po, bls)) return false;
                        auto& rm = tmpReserve[i];
                        rm.occupied = (occ != 0);
                        rm.blessed = (bls != 0);
                        if (!rm.occupied) continue;
                        if (!readVal(p, len, po, rm.entity.classId) || !readVal(p, len, po, rm.entity.portraitIdx) ||
                            !readVal(p, len, po, rm.entity.level) || !readVal(p, len, po, rm.entity.exp) ||
                            !readVal(p, len, po, rm.entity.hp) || !readVal(p, len, po, rm.entity.mp) ||
                            !readVal(p, len, po, rm.entity.baseStats) || !readVal(p, len, po, rm.entity.statPoints) ||
                            !readVal(p, len, po, rm.entity.skillPoints) || !readStr(p, len, po, rm.entity.name)) return false;
                        rm.entity.alive = (rm.entity.hp > 0);
                        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
                            if (!readVal(p, len, po, rm.equipped[s])) return false;
                        }
                        if (!readVal(p, len, po, rm.entity.refId)) return false;
                        uint16_t skN = 0;
                        if (!readVal(p, len, po, skN)) return false;
                        for (uint16_t k = 0; k < skN; ++k) {
                            uint16_t aid = 0;
                            uint8_t lv = 0;
                            if (!readVal(p, len, po, aid) || !readVal(p, len, po, lv)) return false;
                            if (lv > 0) rm.entity.skillLevels[aid] = lv;
                        }
                    }
                    if (po + tmpRecipe.size() > len) return false;
                    std::memcpy(tmpRecipe.data(), p + po, tmpRecipe.size());
                    po += tmpRecipe.size();
                    if (po + tmpVisited.size() > len) return false;
                    std::memcpy(tmpVisited.data(), p + po, tmpVisited.size());
                    po += tmpVisited.size();

                    out.inventory.bag = std::move(tmpBag);
                    out.inventory.equippedItems = std::move(tmpEquipItems);
                    out.inventory.storage = std::move(tmpStorage);
                    out.reserveMercenaries = std::move(tmpReserve);
                    out.recipeBookBits = tmpRecipe;
                    out.worldMapVisited = tmpVisited;
                    uint32_t tag = 0;
                    if (po + 4 <= len && readVal(p, len, po, tag) && tag == 0x314f5250u) {
                        auto& backup = out.prologue;
                        auto& e = backup.hero;
                        e.id = 1;
                        e.kind = EntityKind::Hero;
                        uint16_t count = 0;
                        if (!readVal(p, len, po, e.pos.x) || !readVal(p, len, po, e.pos.y) ||
                            !readVal(p, len, po, e.facing)) return false;
                        e.prevPos = e.pos;
                        if (!readVal(p, len, po, e.classId) || e.classId < 0 || e.classId >= 6 ||
                            !readVal(p, len, po, e.portraitIdx) || !readVal(p, len, po, e.level) ||
                            !readVal(p, len, po, e.exp) || !readVal(p, len, po, e.baseStats) ||
                            !readVal(p, len, po, e.statPoints) || !readVal(p, len, po, e.skillPoints) ||
                            !readStr(p, len, po, e.name) || !readVal(p, len, po, count)) return false;
                        for (uint16_t k = 0; k < count; ++k) {
                            uint16_t id = 0;
                            uint8_t level = 0;
                            if (!readVal(p, len, po, id) || !readVal(p, len, po, level)) return false;
                            e.skillLevels[id] = level;
                        }
                        for (auto& item : backup.equipment) if (!readVal(p, len, po, item)) return false;
                        for (auto& item : backup.equipmentItems) if (!readItemExt(item)) return false;
                        for (auto& sc : backup.shortcuts) {
                            if (!readVal(p, len, po, sc.kind) || !readVal(p, len, po, sc.id)) return false;
                        }
                        if (!readVal(p, len, po, backup.page)) return false;
                        backup.present = true;
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    if (tag == 0x31595453u) {
                        uint16_t size = 0;
                        if (!readVal(p, len, po, size) || size > 256) return false;
                        out.absentStoryMembers.resize(size);
                        for (auto& entry : out.absentStoryMembers) {
                            auto& e = entry.character;
                            e.kind = EntityKind::Ally;
                            uint16_t skills = 0;
                            if (!readVal(p, len, po, e.refId) ||
                                !readVal(p, len, po, e.classId) || e.classId < 0 || e.classId >= 6 ||
                                !readVal(p, len, po, e.portraitIdx) || !readVal(p, len, po, e.level) ||
                                !readVal(p, len, po, e.exp) || !readVal(p, len, po, e.hp) ||
                                !readVal(p, len, po, e.mp) || !readVal(p, len, po, e.baseStats) ||
                                !readVal(p, len, po, e.statPoints) || !readVal(p, len, po, e.skillPoints) ||
                                !readStr(p, len, po, e.name) || !readVal(p, len, po, skills)) return false;
                            for (uint16_t k = 0; k < skills; ++k) {
                                uint16_t id = 0;
                                uint8_t level = 0;
                                if (!readVal(p, len, po, id) || !readVal(p, len, po, level)) return false;
                                e.skillLevels[id] = level;
                            }
                            for (auto& id : entry.equipment) if (!readVal(p, len, po, id)) return false;
                            for (auto& item : entry.equipmentItems) if (!readItemExt(item)) return false;
                        }
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    out.pendingQuestItems.clear();
                    if (tag == 0x31544951u) {
                        uint32_t count = 0;
                        if (!readVal(p, len, po, count) || count > (len - po) / sizeof(uint16_t)) return false;
                        out.pendingQuestItems.resize(count);
                        for (auto& id : out.pendingQuestItems)
                            if (!readVal(p, len, po, id) || !id) return false;
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    const size_t storyStart = 3 + out.reserveMercenaries.size();
                    int previousOwner = -1;
                    while (tag == 0x31524142u) {
                        uint16_t owner = 0;
                        if (!readVal(p, len, po, owner) || owner <= previousOwner) return false;
                        previousOwner = owner;
                        Entity* e = nullptr;
                        if (owner < 3) {
                            if (!out.partyPresent[owner] || owner == out.activePartyIdx) return false;
                            e = &out.party[owner];
                        } else if (owner < storyStart) {
                            if (!out.reserveMercenaries[owner - 3].occupied) return false;
                            e = &out.reserveMercenaries[owner - 3].entity;
                        } else {
                            if (owner - storyStart >= out.absentStoryMembers.size()) return false;
                            e = &out.absentStoryMembers[owner - storyStart].character;
                        }
                        for (auto& sc : e->storedShortcuts) {
                            if (!readVal(p, len, po, sc.kind) || sc.kind > 2 ||
                                !readVal(p, len, po, sc.id)) return false;
                        }
                        tag = 0;
                        if (po < len && !readVal(p, len, po, tag)) return false;
                    }
                    if (tag == 0x31534f50u) { // POS1
                        uint16_t poseCount = 0;
                        if (readVal(p, len, po, poseCount)) {
                            const size_t n = std::min<size_t>(poseCount, out.persistentNpcs.size());
                            for (size_t k = 0; k < poseCount; ++k) {
                                int8_t ap = -1;
                                if (!readVal(p, len, po, ap)) break;
                                if (k < n) out.persistentNpcs[k].actionPose = ap;
                            }
                        }
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    if (tag == 0x3151454du) { // MEQ1
                        uint16_t meqN = 0;
                        if (!readVal(p, len, po, meqN) || meqN > MercenaryManager::kMaxReserveSlots) return false;
                        for (uint16_t k = 0; k < meqN; ++k) {
                            uint8_t slotIdx = 0;
                            if (!readVal(p, len, po, slotIdx)) return false;
                            for (int s = 0; s < Inventory::kEquipSlots; ++s) {
                                ItemStack tmpItem{};
                                if (!readItemExt(tmpItem)) return false;
                                if (slotIdx < MercenaryManager::kMaxReserveSlots) {
                                    out.reserveMercenaries[slotIdx].equippedItems[s] = tmpItem;
                                }
                            }
                        }
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    if (tag == 0x31424d54u) { // TMB1
                        uint16_t tbN = 0;
                        if (!readVal(p, len, po, tbN) || tbN > 32u) return false;
                        out.tombstones.resize(tbN);
                        for (uint16_t k = 0; k < tbN; ++k) {
                            auto& tb = out.tombstones[k];
                            if (!readVal(p, len, po, tb.mapId) || !readVal(p, len, po, tb.mercSlot) ||
                                !readVal(p, len, po, tb.x) || !readVal(p, len, po, tb.y)) return false;
                        }
                        tag = 0;
                        if (po + 4 <= len && !readVal(p, len, po, tag)) return false;
                    }
                    if (tag == 0x31544142u) { // BAT1
                        uint16_t count = 0;
                        if (!readVal(p, len, po, count) || count > (len - po) / 8) return false;
                        out.storyEnemies.resize(count);
                        for (auto& enemy : out.storyEnemies) {
                            if (!readVal(p, len, po, enemy.refId) || !readVal(p, len, po, enemy.x) ||
                                !readVal(p, len, po, enemy.y) || !readVal(p, len, po, enemy.hp) ||
                                enemy.hp <= 0) return false;
                        }
                    }
                    // Backward compat: backfill equippedItems from equipped IDs for older saves without MEQ1
                    for (auto& rm : out.reserveMercenaries) {
                        if (!rm.occupied) continue;
                        for (int s = 0; s < Inventory::kEquipSlots; ++s) {
                            if (rm.equipped[s] > 0 && rm.equippedItems[s].itemId != rm.equipped[s]) {
                                rm.equippedItems[s] = {};
                                rm.equippedItems[s].itemId = rm.equipped[s];
                                rm.equippedItems[s].count = 1;
                            }
                        }
                    }
                } else {
                    po = savePo;
                }
            }
        }
    }
    return true;
}

namespace {

// 1:1 ENCRYPT_GetKey 256-byte table dumped from libgame.so @0x11fa91
constexpr uint8_t kEncryptKeyTable[256] = {
    0x8c, 0x0d, 0xae, 0x4f, 0xe8, 0x81, 0xd2, 0x53, 0x10, 0x35, 0xd6, 0x77, 0x64, 0xa5, 0x96, 0x2b,
    0x34, 0x1d, 0x9e, 0x5f, 0x60, 0x81, 0xbe, 0x73, 0xe4, 0x35, 0xa2, 0x87, 0x28, 0x69, 0x2a, 0x9b,
    0x78, 0xfd, 0x4e, 0xbf, 0x30, 0x51, 0x8e, 0xe3, 0x74, 0xf5, 0x32, 0xa7, 0xf8, 0xc9, 0xb6, 0x9b,
    0x3c, 0x7d, 0x3e, 0x5f, 0x30, 0x01, 0xde, 0x23, 0x04, 0x85, 0x56, 0x57, 0x48, 0x69, 0xaa, 0x4b,
    0x5c, 0xcd, 0xaa, 0x6d, 0xb2, 0x2b, 0x08, 0xe5, 0x82, 0x57, 0xe0, 0xef, 0xee, 0x1b, 0x34, 0x9d,
    0x62, 0x7b, 0x2e, 0x85, 0x5e, 0xbf, 0x34, 0x0d, 0x7a, 0x61, 0x94, 0xb9, 0xa2, 0x9f, 0x7a, 0xcf,
    0x3a, 0x4f, 0x88, 0xa9, 0xe6, 0x8f, 0xb2, 0x79, 0xb6, 0x2f, 0x78, 0xfd, 0x76, 0xbb, 0x48, 0xcb,
    0xca, 0xff, 0x18, 0xb5, 0x80, 0xe7, 0x50, 0x05, 0x6e, 0x5b, 0x68, 0x5d, 0x06, 0xa9, 0x30, 0xc9,
    0xce, 0x93, 0x20, 0x99, 0xd8, 0x6f, 0xa0, 0x91, 0xe6, 0x3b, 0x94, 0xe3, 0x46, 0xf7, 0xdc, 0x2d,
    0x94, 0xfb, 0xac, 0xa1, 0xe6, 0x43, 0x08, 0x23, 0x68, 0xb3, 0x88, 0xc1, 0xde, 0x2b, 0xd0, 0xeb,
    0xd2, 0xab, 0x0c, 0x7d, 0x32, 0x03, 0x3c, 0x8d, 0xfe, 0xeb, 0xf6, 0x65, 0x16, 0xd7, 0x88, 0xed,
    0xea, 0xbd, 0x2c, 0xe1, 0xda, 0xb7, 0xd0, 0xf1, 0x16, 0xab, 0xe4, 0x15, 0x8a, 0x57, 0x16, 0x17,
    0x4a, 0x6b, 0x6c, 0x9d, 0x7e, 0x1f, 0xae, 0xa1, 0x72, 0x37, 0x20, 0xef, 0xee, 0x9b, 0xf4, 0x11,
    0xec, 0x03, 0xec, 0x81, 0x66, 0x03, 0x30, 0x15, 0x6a, 0x65, 0xea, 0x35, 0xc6, 0x07, 0x38, 0x8d,
    0x3e, 0x75, 0x26, 0x6d, 0x9e, 0x53, 0x44, 0x79, 0x12, 0xf1, 0xa4, 0x45, 0xb6, 0x47, 0xf8, 0x29,
    0xae, 0xab, 0x7c, 0x2d, 0x72, 0x2f, 0x12, 0x51, 0x86, 0x9d, 0x3a, 0x03, 0x64, 0xe9, 0xe2, 0xdb,
};

inline void setBlockDir(std::vector<uint8_t>& buf, int blockIdx, uint16_t absOffset, uint16_t size) {
    // 1:1 SAVE_SetBlockInfo @0x09ce78: offset relative to buf + 8
    size_t dirPos = 8u + static_cast<size_t>(blockIdx) * 4u;
    uint16_t relOff = static_cast<uint16_t>(absOffset - 8u);
    buf[dirPos + 0] = static_cast<uint8_t>(relOff & 0xFFu);
    buf[dirPos + 1] = static_cast<uint8_t>((relOff >> 8) & 0xFFu);
    buf[dirPos + 2] = static_cast<uint8_t>(size & 0xFFu);
    buf[dirPos + 3] = static_cast<uint8_t>((size >> 8) & 0xFFu);
}

inline uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline int16_t readI16(const uint8_t* p) {
    return static_cast<int16_t>(readU16(p));
}

inline uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

} // namespace

bool NativeSave::encryptInotia3Buffer(std::vector<uint8_t>& buf, const char* key, uint8_t seed) {
    const char* useKey = (key && key[0]) ? key : "123";
    const size_t keyLen = std::strlen(useKey);
    const size_t dataLen = buf.size();
    uint32_t plainSum = 0;
    uint32_t encSum = 0;
    for (size_t i = 0; i < dataLen; ++i) {
        uint8_t b = buf[i];
        plainSum += b;
        uint32_t idx = static_cast<uint32_t>(seed) + static_cast<uint32_t>(i);
        uint8_t k = static_cast<uint8_t>(kEncryptKeyTable[idx & 0xFFu] +
                                         static_cast<uint8_t>(useKey[idx % keyLen]));
        uint8_t enc = static_cast<uint8_t>(b ^ k);
        buf[i] = enc;
        encSum += enc;
    }
    buf.push_back(static_cast<uint8_t>(encSum & 0xFFu));
    buf.push_back(seed);
    buf.push_back(static_cast<uint8_t>(plainSum & 0xFFu));
    return true;
}

bool NativeSave::decryptInotia3Buffer(std::vector<uint8_t>& buf, const char* key) {
    if (buf.size() < 4) return false;
    const char* useKey = (key && key[0]) ? key : "123";
    const size_t keyLen = std::strlen(useKey);
    const size_t dataLen = buf.size() - 3u;
    const uint8_t expectEncSum = buf[dataLen];
    const uint8_t seed = buf[dataLen + 1u];
    const uint8_t expectPlainSum = buf[dataLen + 2u];

    uint32_t encSum = 0;
    uint32_t plainSum = 0;
    for (size_t i = 0; i < dataLen; ++i) {
        uint8_t enc = buf[i];
        encSum += enc;
        uint32_t idx = static_cast<uint32_t>(seed) + static_cast<uint32_t>(i);
        uint8_t k = static_cast<uint8_t>(kEncryptKeyTable[idx & 0xFFu] +
                                         static_cast<uint8_t>(useKey[idx % keyLen]));
        uint8_t b = static_cast<uint8_t>(enc ^ k);
        buf[i] = b;
        plainSum += b;
    }
    if ((encSum & 0xFFu) != expectEncSum || (plainSum & 0xFFu) != expectPlainSum) {
        return false;
    }
    buf.resize(dataLen);
    return true;
}

bool NativeSave::saveOriginalSaveDat(const std::string& path, const NativeSaveState& state,
                                     uint8_t slotNumber, const char* key) {
    std::vector<uint8_t> buf(36, 0); // 8B header + 28B 7-block directory

    // Block 0: Information (37B, 1:1 SAVE_SaveInformation @0x09cfb4)
    uint16_t b0Start = static_cast<uint16_t>(buf.size());
    writeVal<uint8_t>(buf, slotNumber);
    writeVal<uint32_t>(buf, 1u);               // connectCount
    writeVal<uint64_t>(buf, 0u);               // createTime
    writeVal<uint64_t>(buf, 0u);               // saveTime
    writeVal<uint32_t>(buf, kLegacyBuildNumber);
    writeVal<uint32_t>(buf, kLegacyVersion);
    writeVal<uint32_t>(buf, 8u);
    setBlockDir(buf, 0, b0Start, static_cast<uint16_t>(buf.size() - b0Start));

    // Block 1: Player (1:1 SAVE_SavePlayer @0x09de80)
    uint16_t b1Start = static_cast<uint16_t>(buf.size());
    writeVal<int16_t>(buf, static_cast<int16_t>(state.mapId));
    writeVal<int8_t>(buf, static_cast<int8_t>(state.activePartyIdx));
    for (int i = 0; i < 3; ++i) {
        writeVal<int8_t>(buf, state.partyPresent[i] ? static_cast<int8_t>(i) : static_cast<int8_t>(-1));
    }
    writeVal<int8_t>(buf, 0); // main slot
    writeVal<int8_t>(buf, 0); // hero slot
    setBlockDir(buf, 1, b1Start, static_cast<uint16_t>(buf.size() - b1Start));

    // Block 2: CharacterAll (simplified hero snapshot)
    uint16_t b2Start = static_cast<uint16_t>(buf.size());
    const Entity& h = state.party[0];
    writeVal<uint8_t>(buf, static_cast<uint8_t>(h.classId));
    writeVal<uint8_t>(buf, static_cast<uint8_t>(h.level));
    writeVal<uint32_t>(buf, h.exp);
    writeVal<int32_t>(buf, h.hp);
    writeVal<int32_t>(buf, h.mp);
    writeVal<int32_t>(buf, h.baseStats.str);
    writeVal<int32_t>(buf, h.baseStats.dex);
    writeVal<int32_t>(buf, h.baseStats.vit);
    writeVal<int32_t>(buf, h.baseStats.intel);
    writeVal<int32_t>(buf, h.baseStats.men);
    setBlockDir(buf, 2, b2Start, static_cast<uint16_t>(buf.size() - b2Start));

    // Block 3: Inventory (gold + SAVE_SaveItem serialized bag)
    uint16_t b3Start = static_cast<uint16_t>(buf.size());
    writeVal<uint32_t>(buf, static_cast<uint32_t>(std::max(0, state.gold)));
    const uint16_t bagN = static_cast<uint16_t>(std::min<size_t>(state.inventory.bag.size(), Inventory::kMaxBagSlots));
    writeVal<uint16_t>(buf, bagN);
    for (uint16_t i = 0; i < bagN; ++i) {
        serializeLegacyItem(buf, state.inventory.bag[i]);
    }
    setBlockDir(buf, 3, b3Start, static_cast<uint16_t>(buf.size() - b3Start));

    // Block 4: Quest (2-bit packed state bitfield)
    uint16_t b4Start = static_cast<uint16_t>(buf.size());
    constexpr uint16_t kMaxQuests = 312u;
    writeVal<uint16_t>(buf, kMaxQuests);
    std::vector<uint8_t> qBits((kMaxQuests + 3u) / 4u, 0);
    auto setQ = [&](uint16_t qid, uint8_t st) {
        if (qid >= kMaxQuests) return;
        size_t byteIdx = qid / 4u;
        int shift = static_cast<int>(qid % 4u) * 2;
        qBits[byteIdx] = static_cast<uint8_t>((qBits[byteIdx] & ~(0x03u << shift)) | ((st & 0x03u) << shift));
    };
    for (const auto& q : state.quests) setQ(q.questId, q.complete ? 2 : 1);
    for (uint16_t qid : state.completedQuests) setQ(qid, 3);
    buf.insert(buf.end(), qBits.begin(), qBits.end());
    setBlockDir(buf, 4, b4Start, static_cast<uint16_t>(buf.size() - b4Start));

    // Block 5: Event (1-bit EVTSYSTEM_pEventState + persistent NPCs)
    uint16_t b5Start = static_cast<uint16_t>(buf.size());
    constexpr uint8_t kEvBytes = 55u; // 436 events -> 55 bytes
    writeVal<uint8_t>(buf, kEvBytes);
    std::vector<uint8_t> evBits(kEvBytes, 0);
    for (uint16_t evId : state.completedEvents) {
        if (evId < kEvBytes * 8u) evBits[evId / 8u] |= static_cast<uint8_t>(1u << (evId % 8u));
    }
    buf.insert(buf.end(), evBits.begin(), evBits.end());
    writeVal<uint8_t>(buf, static_cast<uint8_t>(std::min<size_t>(255, state.persistentNpcs.size())));
    for (size_t i = 0; i < std::min<size_t>(255, state.persistentNpcs.size()); ++i) {
        const auto& n = state.persistentNpcs[i];
        writeVal<uint8_t>(buf, n.actorType);
        writeVal<uint16_t>(buf, n.actorId);
        writeVal<uint16_t>(buf, static_cast<uint16_t>(n.mapId));
        writeVal<uint8_t>(buf, n.tileX);
        writeVal<uint8_t>(buf, n.tileY);
    }
    setBlockDir(buf, 5, b5Start, static_cast<uint16_t>(buf.size() - b5Start));

    // Block 6: ETC (1:1 SAVE_SaveETC @ 0x09da10: recipeBook + visited map + mapNotice)
    uint16_t b6Start = static_cast<uint16_t>(buf.size());
    writeVal<uint16_t>(buf, static_cast<uint16_t>(state.recipeBookBits.size()));
    buf.insert(buf.end(), state.recipeBookBits.begin(), state.recipeBookBits.end());
    writeVal<uint16_t>(buf, 64u);
    buf.insert(buf.end(), state.worldMapVisited.begin(), state.worldMapVisited.end());
    writeVal<uint16_t>(buf, 0u);
    setBlockDir(buf, 6, b6Start, static_cast<uint16_t>(buf.size() - b6Start));

    encryptInotia3Buffer(buf, key, 0x5Au);
    return writeBufferAtomicDurable(path, buf.data(), buf.size());
}

bool NativeSave::loadOriginalSaveDat(const std::string& path, NativeSaveState& out, const char* key) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    auto sz = ifs.tellg();
    if (sz < 40) return false;
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) return false;
    if (!decryptInotia3Buffer(buf, key)) return false;
    if (buf.size() < 36) return false;

    auto blockSpan = [&](int idx, const uint8_t*& ptr, uint16_t& len) -> bool {
        size_t dp = 8u + static_cast<size_t>(idx) * 4u;
        uint16_t rel = readU16(&buf[dp]);
        len = readU16(&buf[dp + 2]);
        size_t absOff = 8u + rel;
        if (absOff + len > buf.size()) return false;
        ptr = &buf[absOff];
        return true;
    };

    const uint8_t* p = nullptr;
    uint16_t len = 0;
    // Block 0: Information
    if (!blockSpan(0, p, len) || len < 33) return false;
    uint32_t buildNum = readU32(p + 21);
    uint32_t ver = readU32(p + 25);
    if (buildNum != kLegacyBuildNumber && ver != kLegacyVersion) return false;

    // A failed native decode may have populated part of the same output.
    if (!blockSpan(1, p, len) || len < 3) return false;
    out = NativeSaveState{};
    // Block 1: Player
    {
        out.mapId = readI16(p);
        out.activePartyIdx = std::max(0, std::min(2, static_cast<int>(static_cast<int8_t>(p[2]))));
    }

    // Block 2: CharacterAll
    if (!blockSpan(2, p, len) || len < 34) return false;
    {
        Entity& h = out.party[0];
        h.classId = p[0];
        h.level = std::max<int>(1, p[1]);
        h.exp = readU32(p + 2);
        h.hp = static_cast<int>(readU32(p + 6));
        h.mp = static_cast<int>(readU32(p + 10));
        h.baseStats.str = static_cast<int>(readU32(p + 14));
        h.baseStats.dex = static_cast<int>(readU32(p + 18));
        h.baseStats.vit = static_cast<int>(readU32(p + 22));
        h.baseStats.intel = static_cast<int>(readU32(p + 26));
        h.baseStats.men = static_cast<int>(readU32(p + 30));
        out.partyPresent[0] = true;
    }

    // Block 3: Inventory (gold + optional SAVE_LoadItem bag)
    if (blockSpan(3, p, len) && len >= 4) {
        out.gold = static_cast<int32_t>(readU32(p));
        out.inventory.gold = out.gold;
        if (len >= 6) {
            size_t b3Off = 4;
            uint16_t bagN = readU16(p + b3Off);
            b3Off += 2;
            out.inventory.bag.clear();
            for (uint16_t i = 0; i < bagN && b3Off < len; ++i) {
                ItemStack st{};
                if (!deserializeLegacyItem(p, len, b3Off, st)) break;
                if (st.itemId > 0 && st.count > 0) out.inventory.bag.push_back(st);
            }
        }
    }

    // Block 4: Quest
    if (blockSpan(4, p, len) && len >= 2) {
        uint16_t qCnt = readU16(p);
        size_t qBytes = (qCnt + 3u) / 4u;
        if (2u + qBytes <= len) {
            out.quests.clear();
            out.completedQuests.clear();
            for (uint16_t q = 0; q < qCnt; ++q) {
                uint8_t st = static_cast<uint8_t>((p[2u + q / 4u] >> ((q % 4u) * 2)) & 0x03u);
                if (st == 1) out.quests.push_back({q, 0, 0});
                else if (st == 2) out.quests.push_back({q, 1, 1});
                else if (st == 3) out.completedQuests.push_back(q);
            }
        }
    }

    // Block 5: Event
    if (blockSpan(5, p, len) && len >= 1) {
        uint8_t evBytes = p[0];
        if (1u + evBytes <= len) {
            out.completedEvents.clear();
            for (uint16_t b = 0; b < evBytes; ++b) {
                for (int bit = 0; bit < 8; ++bit) {
                    if ((p[1u + b] & (1u << bit)) != 0) {
                        out.completedEvents.push_back(static_cast<uint16_t>(b * 8 + bit));
                    }
                }
            }
            size_t off = 1u + evBytes;
            if (off < len) {
                uint8_t nNpcs = p[off++];
                out.persistentNpcs.clear();
                for (uint8_t i = 0; i < nNpcs && off + 7u <= len; ++i) {
                    PersistentNpcRecord rec{};
                    rec.actorType = p[off++];
                    rec.actorId = readU16(&p[off]); off += 2;
                    rec.mapId = readI16(&p[off]); off += 2;
                    rec.tileX = p[off++];
                    rec.tileY = p[off++];
                    out.persistentNpcs.push_back(rec);
                }
            }
        }
    }

    // Block 6: ETC (1:1 SAVE_LoadETC @ 0x09da88: recipeBook + visited map)
    if (blockSpan(6, p, len) && len >= 4) {
        size_t b6Off = 0;
        uint16_t rbLen = readU16(p + b6Off);
        b6Off += 2;
        if (b6Off + rbLen <= len) {
            out.recipeBookBits = {};
            const size_t cp = std::min<size_t>(rbLen, out.recipeBookBits.size());
            std::memcpy(out.recipeBookBits.data(), p + b6Off, cp);
            b6Off += rbLen;
        }
        if (b6Off + 2 <= len) {
            uint16_t wmUnits = readU16(p + b6Off);
            b6Off += 2;
            const size_t wmBytes = static_cast<size_t>(wmUnits) * 4u;
            if (b6Off + wmBytes <= len) {
                out.worldMapVisited = {};
                const size_t cp = std::min<size_t>(wmBytes, out.worldMapVisited.size());
                std::memcpy(out.worldMapVisited.data(), p + b6Off, cp);
            }
        }
    }
    return true;
}

void NativeSave::serializeLegacyItem(std::vector<uint8_t>& buf, const ItemStack& item) {
    // 1:1 SAVE_SaveItem @ 0x09d190
    if (item.itemId == 0 || item.count <= 0) {
        writeVal<uint8_t>(buf, 0u);
        return;
    }
    const uint8_t optCnt = static_cast<uint8_t>(std::min<size_t>(item.optionCount, ItemStack::kMaxItemOptions));
    const uint8_t payloadLen = static_cast<uint8_t>(14u + optCnt * 3u);
    writeVal<uint8_t>(buf, payloadLen);
    writeVal<uint64_t>(buf, item.uid);
    writeVal<uint16_t>(buf, item.itemId);
    writeVal<uint32_t>(buf, item.packLegacyFlags());
    for (uint8_t i = 0; i < optCnt; ++i) {
        const ItemOption& opt = item.options[i];
        const uint8_t header = static_cast<uint8_t>(((opt.grade & 0x03u) << 6) | (opt.optType & 0x3Fu));
        writeVal<uint8_t>(buf, header);
        writeVal<uint16_t>(buf, opt.optValue);
    }
}

SaveSlotSummary NativeSave::summarize(const NativeSaveState& st) {
    SaveSlotSummary out{};
    int heroIdx = (st.activePartyIdx >= 0 && st.activePartyIdx < 3) ? st.activePartyIdx : 0;
    if (!st.partyPresent[static_cast<size_t>(heroIdx)]) heroIdx = 0;
    const Entity& hero = st.party[static_cast<size_t>(heroIdx)];
    out.exists = true;
    out.mapId = st.mapId;
    out.gold = st.gold;
    out.heroClassId = hero.classId;
    out.heroPortrait = hero.portraitIdx;
    out.heroLevel = (hero.level > 0) ? hero.level : 1;
    out.heroName = hero.name;
    return out;
}

bool NativeSave::deserializeLegacyItem(const uint8_t* data, size_t size, size_t& off, ItemStack& out) {
    // 1:1 SAVE_LoadItem @ 0x09d380
    out = ItemStack{};
    uint8_t payloadLen = 0;
    if (!readVal(data, size, off, payloadLen)) return false;
    if (payloadLen == 0) return true;
    if (payloadLen < 14u || off + payloadLen > size) return false;
    uint32_t packedFlags = 0;
    if (!readVal(data, size, off, out.uid) ||
        !readVal(data, size, off, out.itemId) ||
        !readVal(data, size, off, packedFlags)) {
        return false;
    }
    out.unpackLegacyFlags(packedFlags);
    const size_t optBytes = static_cast<size_t>(payloadLen - 14u);
    const size_t optCount = optBytes / 3u;
    out.optionCount = static_cast<uint8_t>(std::min<size_t>(optCount, ItemStack::kMaxItemOptions));
    for (size_t i = 0; i < optCount; ++i) {
        uint8_t header = 0;
        uint16_t val = 0;
        if (!readVal(data, size, off, header) || !readVal(data, size, off, val)) return false;
        if (i < ItemStack::kMaxItemOptions) {
            out.options[i].grade = static_cast<uint8_t>((header >> 6) & 0x03u);
            out.options[i].optType = static_cast<uint8_t>(header & 0x3Fu);
            out.options[i].optValue = val;
        }
    }
    const size_t rem = optBytes % 3u;
    off += rem;
    return true;
}

} // namespace inotia3::native
