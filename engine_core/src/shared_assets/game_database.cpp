#include "game_database.hpp"

#include <algorithm>
#include <cstring>

namespace inotia3 {

uint16_t GameDatabase::readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

int16_t GameDatabase::readI16LE(const uint8_t* p) {
    return static_cast<int16_t>(readU16LE(p));
}

bool GameDatabase::load(const std::string& resDir) {
    std::vector<uint8_t> buf;
    if (!loadAssetFile(resDir + "/game.dat.jpg", buf) || !gameDat_.parse(buf)) {
        return false;
    }
    if (loadAssetFile(resDir + "/memorytext_en.dat.jpg", buf)) {
        textEn_.parse(buf);
    }
    if (loadAssetFile(resDir + "/memorytext_e.dat.jpg", buf)) {
        textEng_.parse(buf);
    }

    rebuildTextCaches();

    // Table 5: PORTRAITBASE (53 x 11 B: +0 u8 ctype, +1 u16 charId, +3 i8 iconIdx)
    portraitIconByKey_.clear();
    if (const GameTable* tPort = table(TableId::PORTRAITBASE); tPort && tPort->rowSize >= 4) {
        for (uint32_t r = 0; r < tPort->rowCount; ++r) {
            const uint8_t* row = &tPort->data[static_cast<size_t>(r) * tPort->rowSize];
            uint32_t key = (static_cast<uint32_t>(row[0]) << 16) | readU16LE(row + 1);
            portraitIconByKey_[key] = static_cast<int8_t>(row[3]);
        }
    }

    // Table 6: CHARACTERSTATEBASE (5 B: +3 flags bit1=debuff, +4 iconIdx)
    stateMeta_.clear();
    if (const GameTable* tSt = table(TableId::CHARACTERSTATEBASE); tSt && tSt->rowSize >= 5) {
        stateMeta_.resize(tSt->rowCount);
        for (uint32_t s = 0; s < tSt->rowCount; ++s) {
            const uint8_t* sr = &tSt->data[static_cast<size_t>(s) * tSt->rowSize];
            BuffMetaInfo sm;
            sm.isDebuff = (sr[3] & 0x02u) != 0u;
            sm.iconIdx = static_cast<int8_t>(sr[4]);
            sm.bodyEffectId = static_cast<int8_t>(sr[0]);
            sm.topEffectId = -1;
            sm.name = sm.isDebuff ? "Status" : "Aura";
            stateMeta_[s] = std::move(sm);
        }
    }

    // Table 52: MAPCOLORBASE (8 x 16B)
    colorSets_.clear();
    if (const GameTable* t = table(TableId::MAPCOLORBASE); t && t->rowSize >= 16) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            const uint8_t* row = &t->data[static_cast<size_t>(r) * t->rowSize];
            MapColorSet cs;
            for (int k = 0; k < 6; ++k) cs.tilePalettes[k] = readU16LE(row + k * 2);
            for (int k = 0; k < 2; ++k) cs.featurePalettes[k] = readU16LE(row + (6 + k) * 2);
            colorSets_.push_back(cs);
        }
    }

    // Table 76 & 77: SOUNDEFFECTBASE & SOUNDBGMBASE
    sfxNames_.clear();
    if (const GameTable* t = table(TableId::SOUNDEFFECTBASE); t && t->rowSize >= 2) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            uint16_t strId = readU16LE(&t->data[static_cast<size_t>(r) * t->rowSize]);
            sfxNames_.push_back(textEng_.get(strId));
        }
    }
    bgmNames_.clear();
    if (const GameTable* t = table(TableId::SOUNDBGMBASE); t && t->rowSize >= 2) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            uint16_t strId = readU16LE(&t->data[static_cast<size_t>(r) * t->rowSize]);
            bgmNames_.push_back(textEng_.get(strId));
        }
    }

    // Table 53: MAPINFOBASE (221 x 10B)
    mapInfos_.clear();
    if (const GameTable* t = table(TableId::MAPINFOBASE); t && t->rowSize >= 10) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            const uint8_t* row = &t->data[static_cast<size_t>(r) * t->rowSize];
            MapInfo mi;
            mi.mapId = static_cast<uint16_t>(r);
            mi.name = foldLatin1Utf8ToAscii(textEn_.get(readU16LE(row)));
            mi.flags = row[2];
            mi.colorSetId = row[3];
            mi.worldNodeId = row[4];
            mi.field5 = row[5];
            mi.ambientSfxId = readI16LE(row + 6);
            mi.bgmId = row[8];
            mi.regionOrArea = row[9];
            mapInfos_.push_back(std::move(mi));
        }
    }

    // Table 45: QUESTDROPBASE (5 B: +0 u16 monsterId, +2 u16 itemId, +4 u8 dropRate)
    questDropMonstersByItem_.clear();
    if (const GameTable* tDrop = table(TableId::QUESTDROPBASE); tDrop && tDrop->rowSize >= 5) {
        for (uint32_t r = 0; r < tDrop->rowCount; ++r) {
            const uint8_t* row = &tDrop->data[static_cast<size_t>(r) * tDrop->rowSize];
            uint16_t monId = readU16LE(row + 0);
            uint16_t itemId = readU16LE(row + 2);
            auto& vec = questDropMonstersByItem_[itemId];
            if (std::find(vec.begin(), vec.end(), monId) == vec.end()) {
                vec.push_back(monId);
            }
        }
    }

    // Pre-index ITEMSTATICOPTBASE for O(1) lookups
    itemStaticOptsByItem_.clear();
    if (const GameTable* tOpt = table(TableId::ITEMSTATICOPTBASE); tOpt && tOpt->rowSize >= 7) {
        for (uint32_t r = 0; r < tOpt->rowCount; ++r) {
            const uint8_t* row = &tOpt->data[static_cast<size_t>(r) * tOpt->rowSize];
            if (row[2] == 255u) continue;
            const uint16_t iid = readU16LE(row);
            const int vMin = static_cast<int>(readU16LE(row + 3));
            const int vMax = static_cast<int>(readU16LE(row + 5));
            itemStaticOptsByItem_[iid].push_back({row[2], static_cast<uint16_t>((vMin + vMax) / 2)});
        }
    }

    // Short-circuit costumePaletteId() when CHARACTERCOSTUMEPALETTEBASE contains only -1 entries
    hasCostumePalettes_ = false;
    if (const GameTable* tPal = table(TableId::CHARACTERCOSTUMEPALETTEBASE); tPal && tPal->rowSize >= 2) {
        for (uint32_t r = 0; r < tPal->rowCount; ++r) {
            if (readI16LE(tPal->data.data() + static_cast<size_t>(r) * tPal->rowSize) >= 0) {
                hasCostumePalettes_ = true;
                break;
            }
        }
    }

    return true;
}

bool GameDatabase::reloadMemoryTextForLanguage(const std::string& resDir, int langId) {
    std::vector<uint8_t> dec;
    const std::string primary = resDir + (langId == 1 ? "/memorytext_fr.dat.jpg" : "/memorytext_en.dat.jpg");
    if (!loadAssetFile(primary, dec)) {
        if (langId == 1 && !loadAssetFile(resDir + "/memorytext_en.dat.jpg", dec)) return false;
        if (langId != 1) return false;
    }
    if (!textEn_.parse(dec)) return false;
    rebuildTextCaches();
    return true;
}

void GameDatabase::rebuildTextCaches() {
    // Table 0: CHARCLASSBASE (6 x 17B)
    classes_.clear();
    if (const GameTable* t = table(TableId::CHARCLASSBASE); t && t->rowSize >= 4) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            const uint8_t* row = &t->data[static_cast<size_t>(r) * t->rowSize];
            CharClassInfo c;
            c.id = static_cast<uint16_t>(r);
            c.name = foldLatin1Utf8ToAscii(textEn_.get(readU16LE(row)));
            c.desc = foldLatin1Utf8ToAscii(textEn_.get(readU16LE(row + 2)));
            size_t copyLen = std::min<size_t>(13, t->rowSize - 4);
            if (copyLen > 0) std::memcpy(c.rawStats.data(), row + 4, copyLen);
            classes_.push_back(std::move(c));
        }
    }

    // Tables 32 (SKILLTRAINBASE) + 25 (ACTDATABASE) -> active + passive skills per class (0..5)
    // 1:1 with SKILLUI_MakeInfoEx @0x0b0540 (tr[2]: 0=active, 1=passive)
    for (auto& vec : classSkills_) vec.clear();
    for (auto& vec : classPassiveSkills_) vec.clear();
    skillAtlasByActId_.clear();
    const GameTable* tTrain = table(TableId::SKILLTRAINBASE);
    const GameTable* tAct = table(TableId::ACTDATABASE);
    if (tTrain && tAct && tTrain->rowSize >= 9 && tAct->rowSize >= 14) {
        for (uint32_t r = 0; r < tTrain->rowCount; ++r) {
            const uint8_t* tr = &tTrain->data[static_cast<size_t>(r) * tTrain->rowSize];
            uint8_t cls = tr[0];
            uint8_t actId = tr[1];
            uint8_t trainCategory = tr[2];
            uint8_t unlockLvl = tr[4];
            uint8_t slotInClass = tr[8];
            if (cls < 6 && slotInClass < 16) {
                skillAtlasByActId_[actId] = static_cast<uint16_t>((cls << 4) | (slotInClass & 0x0Fu));
            }
            if (cls >= 6 || actId >= tAct->rowCount) continue;
            const uint8_t* ar = &tAct->data[static_cast<size_t>(actId) * tAct->rowSize];
            SkillInfo sk;
            sk.classId = cls;
            sk.actId = actId;
            sk.unlockLevel = unlockLvl;
            sk.maxLevel = tr[5] > 0 ? tr[5] : 15;
            sk.stepLevel = tr[7] > 0 ? tr[7] : 3;
            sk.trainId = static_cast<int8_t>(r);
            sk.isPassive = (trainCategory != 0);
            sk.iconId = (slotInClass < 16) ? static_cast<uint16_t>((cls << 4) | (slotInClass & 0x0Fu)) : 0u;
            const uint16_t nameId = readU16LE(ar);
            sk.name = foldLatin1Utf8ToAscii(textEn_.get(nameId));
            // MemoryText EN/FR: each skill has four entries starting with its description.
            // Use name order. Sniping and Ice Sniping have reversed atlas positions.
            if (nameId >= 1258 && nameId < 1258 + 96) {
                sk.description = foldLatin1Utf8ToAscii(textEn_.get(1441 + 4 * (nameId - 1258)));
                auto replaceAll = [&](const std::string& key, const std::string& value) {
                    auto& body = sk.description;
                    for (size_t at = 0; (at = body.find(key, at)) != std::string::npos; at += value.size())
                        body.replace(at, key.size(), value);
                };
                sk.variableEffect = sk.description.find("%d") != std::string::npos;
                replaceAll("$S", "");
                replaceAll("$B", "");
                replaceAll("%%", "%");
                replaceAll("%d", "N");
                replaceAll("detectionand", "detection and");
            }
            uint16_t rawCd = (tAct->rowSize >= 16) ? readU16LE(ar + 14) : 0;
            sk.cooldownSec = sk.isPassive ? 0.0f : (rawCd > 0 ? std::max(0.5f, static_cast<float>(rawCd)) : 3.0f);
            sk.mpCost = sk.isPassive ? 0 : evalActManaCost(actId, 1);
            if (!sk.name.empty()) {
                if (sk.isPassive) {
                    classPassiveSkills_[cls].push_back(std::move(sk));
                } else {
                    classSkills_[cls].push_back(std::move(sk));
                }
            }
        }
    }

    // Table 28: BUFFDATABASE (9 B) mapped via ACTDATABASE -> ACTUNITBASE and BUFFUNITBASE fallback
    buffMeta_.clear();
    if (const GameTable* tBuff = table(TableId::BUFFDATABASE); tBuff && tBuff->rowSize >= 9) {
        buffMeta_.resize(tBuff->rowCount);
        std::vector<std::string> skillNameForBuff(tBuff->rowCount);
        if (tAct && tAct->rowSize >= 19) {
            if (const GameTable* tActUnit = table(TableId::ACTUNITBASE); tActUnit && tActUnit->rowSize >= 4) {
                for (uint32_t a = 0; a < tAct->rowCount; ++a) {
                    const uint8_t* ar = &tAct->data[static_cast<size_t>(a) * tAct->rowSize];
                    uint16_t uStart = readU16LE(ar + 16);
                    uint8_t uCnt = ar[18];
                    std::string anm = foldLatin1Utf8ToAscii(textEn_.get(readU16LE(ar)));
                    if (anm.empty()) continue;
                    for (uint8_t j = 0; j < uCnt; ++j) {
                        uint32_t uidx = static_cast<uint32_t>(uStart) + j;
                        if (uidx >= tActUnit->rowCount) break;
                        const uint8_t* ur = &tActUnit->data[static_cast<size_t>(uidx) * tActUnit->rowSize];
                        if (ur[0] == 2u || ur[0] == 10u || ur[0] == 11u) {
                            uint8_t bid = ur[3];
                            if (bid < skillNameForBuff.size() && skillNameForBuff[bid].empty()) {
                                skillNameForBuff[bid] = anm;
                            }
                        }
                    }
                }
            }
        }
        const GameTable* tBuffUnit = table(TableId::BUFFUNITBASE);
        for (uint32_t b = 0; b < tBuff->rowCount; ++b) {
            const uint8_t* br = &tBuff->data[static_cast<size_t>(b) * tBuff->rowSize];
            BuffMetaInfo bm;
            bm.isDebuff = (br[0] & 0x01u) != 0u;
            bm.iconIdx = static_cast<int8_t>(br[8]);
            bm.bodyEffectId = static_cast<int8_t>(br[6]);
            bm.topEffectId = static_cast<int8_t>(br[7]);
            if (!skillNameForBuff[b].empty()) {
                bm.name = skillNameForBuff[b];
            } else if (tBuffUnit && tBuffUnit->rowSize >= 2 && br[5] > 0u && br[4] < tBuffUnit->rowCount) {
                uint8_t attrId = tBuffUnit->data[static_cast<size_t>(br[4]) * tBuffUnit->rowSize + 1];
                switch (attrId) {
                    case 6:  bm.name = bm.isDebuff ? "EVD Down" : "EVD Up"; break;
                    case 8:  bm.name = bm.isDebuff ? "DEF Down" : "DEF Up"; break;
                    case 11: case 17: bm.name = bm.isDebuff ? "CRIT Down" : "CRIT Up"; break;
                    case 12: bm.name = bm.isDebuff ? "ATK Down" : "ATK Up"; break;
                    case 15: bm.name = bm.isDebuff ? "MDEF Down" : "MDEF Up"; break;
                    case 21: bm.name = bm.isDebuff ? "HP Down" : "HP Up"; break;
                    case 22: bm.name = bm.isDebuff ? "MP Down" : "MP Up"; break;
                    case 23: bm.name = "HP Regen"; break;
                    case 24: bm.name = "MP Regen"; break;
                    default: bm.name = bm.isDebuff ? "Debuff" : "Buff"; break;
                }
            } else {
                bm.name = bm.isDebuff ? "Debuff" : "Buff";
            }
            if (bm.name.size() > 14) bm.name = bm.name.substr(0, 14);
            buffMeta_[b] = std::move(bm);
        }
    }

    // Refresh map names from updated text table
    if (const GameTable* t = table(TableId::MAPINFOBASE); t && t->rowSize >= 10 && mapInfos_.size() == t->rowCount) {
        for (uint32_t r = 0; r < t->rowCount; ++r) {
            const uint8_t* row = &t->data[static_cast<size_t>(r) * t->rowSize];
            mapInfos_[r].name = foldLatin1Utf8ToAscii(textEn_.get(readU16LE(row)));
        }
    }
}

const GameTable* GameDatabase::table(TableId id) const {
    uint32_t idx = static_cast<uint32_t>(id);
    return idx < gameDat_.tables.size() ? &gameDat_.tables[idx] : nullptr;
}

const std::vector<SkillInfo>& GameDatabase::activeSkillsForClass(uint8_t classId) const {
    static const std::vector<SkillInfo> kEmpty;
    return classId < classSkills_.size() ? classSkills_[classId] : kEmpty;
}

const std::vector<SkillInfo>& GameDatabase::passiveSkillsForClass(uint8_t classId) const {
    static const std::vector<SkillInfo> kEmpty;
    return classId < classPassiveSkills_.size() ? classPassiveSkills_[classId] : kEmpty;
}

BuffEffectSummary GameDatabase::evalPassiveSkillBonus(uint16_t actId, int skillLevel) const {
    BuffEffectSummary out{};
    if (skillLevel <= 0) return out;
    const GameTable* tAct = table(TableId::ACTDATABASE);
    const GameTable* tActUnit = table(TableId::ACTUNITBASE);
    if (!tAct || !tActUnit || actId >= tAct->rowCount || tAct->rowSize < 19 || tActUnit->rowSize < 4) {
        return out;
    }
    const uint8_t* ar = &tAct->data[static_cast<size_t>(actId) * tAct->rowSize];
    const uint16_t uStart = readU16LE(ar + 16);
    const uint8_t uCnt = ar[18];
    for (uint8_t j = 0; j < uCnt; ++j) {
        const uint32_t uidx = static_cast<uint32_t>(uStart) + j;
        if (uidx >= tActUnit->rowCount) break;
        const uint8_t* ur = &tActUnit->data[static_cast<size_t>(uidx) * tActUnit->rowSize];
        if (ur[0] == 2u || ur[0] == 10u || ur[0] == 11u) {
            const uint8_t buffId = ur[3];
            if (buffId > 0u) {
                BuffEffectSummary be = evalBuffEffect(buffId, skillLevel);
                out.atkPct += be.atkPct;
                out.defPct += be.defPct;
                out.critBonus += be.critBonus;
                out.evadeBonus += be.evadeBonus;
                out.flatHp += be.flatHp;
                out.flatMp += be.flatMp;
            }
        }
        // Note: rebuildCharAttrs() executes the full 85-row utype==4 CHAR_UpdateAttrFromSkill @0x77014 directly.
    }
    return out;
}

std::string GameDatabase::className(int classId) const {
    if (classId >= 0 && static_cast<size_t>(classId) < classes_.size()) {
        return classes_[static_cast<size_t>(classId)].name;
    }
    return {};
}

const MapColorSet& GameDatabase::mapColorSet(uint8_t colorSetId) const {
    static const MapColorSet kEmpty{};
    if (colorSets_.empty()) return kEmpty;
    return colorSets_[colorSetId < colorSets_.size() ? colorSetId : 0];
}

const MapInfo& GameDatabase::mapInfo(uint16_t mapId) const {
    static const MapInfo kEmpty{};
    return mapId < mapInfos_.size() ? mapInfos_[mapId] : kEmpty;
}

const std::string& GameDatabase::mapName(uint16_t mapId) const {
    return mapInfo(mapId).name;
}

std::string GameDatabase::bgmFilename(uint8_t bgmId) const {
    if (bgmId >= bgmNames_.size() || bgmNames_[bgmId].empty()) return {};
    return bgmNames_[bgmId] + ".ogg.jpg";
}

std::string GameDatabase::sfxFilename(int16_t sfxId) const {
    if (sfxId < 0 || static_cast<size_t>(sfxId) >= sfxNames_.size() || sfxNames_[sfxId].empty()) return {};
    return sfxNames_[sfxId] + ".ogg.jpg";
}

const std::string& GameDatabase::itemName(uint16_t itemId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 2) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(itemId) * t->rowSize]));
}

int GameDatabase::itemIconId(uint16_t itemId) const {
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 9) return -1;
    return static_cast<int>(readU16LE(&t->data[static_cast<size_t>(itemId) * t->rowSize + 7]));
}

int GameDatabase::itemEquipSlot(uint16_t itemId) const {
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tCls = table(TableId::ITEMCLASSBASE);
    if (!tItem || !tCls || itemId >= tItem->rowCount || tItem->rowSize < 3 || tCls->rowSize < 5) return -1;
    uint8_t clsId = tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + 2];
    if (clsId >= tCls->rowCount) return -1;
    uint8_t slot = tCls->data[static_cast<size_t>(clsId) * tCls->rowSize + 4];
    return (slot < 8u) ? static_cast<int>(slot) : -1;
}

int GameDatabase::itemReqLevel(uint16_t itemId) const {
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    if (!tItem || itemId >= tItem->rowCount || tItem->rowSize < 5) return 1;
    return std::max<int>(1, tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + 4]);
}

uint8_t GameDatabase::itemClassMask(uint16_t itemId) const {
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tCls = table(TableId::ITEMCLASSBASE);
    if (!tItem || !tCls || itemId >= tItem->rowCount || tItem->rowSize < 3 || tCls->rowSize < 6) return 0x3Fu;
    uint8_t clsId = tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + 2];
    if (clsId >= tCls->rowCount) return 0x3Fu;
    return tCls->data[static_cast<size_t>(clsId) * tCls->rowSize + 5];
}

bool GameDatabase::isItemStackable(uint16_t itemId) const {
    // 1:1 INVEN_FindSaveSlot @0x8bbb8: ITEMDATABASE[id][+5] bit 0 = stackable (max 99)
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 6) return false;
    return (t->data[static_cast<size_t>(itemId) * t->rowSize + 5] & 0x01u) != 0u;
}

bool GameDatabase::isQuestItem(uint16_t itemId) const {
    // 1:1 INVEN_FindSaveSlot @0x8bb40: ITEMCLASSBASE[+2] & 0x08 -> Quest bag
    return itemId == 34 || itemId == 35 || (itemClassFlags(itemId) & 0x08u) != 0u;
}

bool GameDatabase::isTwoHandedWeapon(uint16_t itemId) const {
    // 1:1 CHAR_EquipItemFromInvenToSlot @0x7b83c: ITEMCLASSBASE[+2] & 0x10 -> 2H weapon
    return (itemClassFlags(itemId) & 0x10u) != 0u;
}

bool GameDatabase::isDualWieldWeapon(uint16_t itemId) const {
    // 1:1 CHAR_EquipItemFromInvenToSlot @0x7b824: ITEMCLASSBASE[+2] & 0x20 -> Dual-wieldable 1H weapon
    return (itemClassFlags(itemId) & 0x20u) != 0u;
}

int GameDatabase::maxCharacterLevel() const {
    // Verified Table 10 CONSTBASE[0] == 110 (Table 81 MAXLEVELBASE is a 6x8 item/start table)
    return std::max(1, static_cast<int>(constBaseValue(0, 110)));
}

void GameDatabase::itemComputedStats(uint16_t itemId, uint8_t grade, uint8_t enchantLevel,
                                     int& outMinDmg, int& outMaxDmg, int& outDef, int& outMagDef) const {
    outMinDmg = outMaxDmg = outDef = outMagDef = 0;
    if (itemId == 0) return;
    int minD = 0;
    const int maxD = itemWeaponDamage(itemId, grade, enchantLevel, &minD);
    if (maxD > 0) {
        outMinDmg = std::max(1, minD);
        outMaxDmg = std::max(outMinDmg, maxD);
    }
    int md = 0;
    const int ad = itemArmorDefense(itemId, grade, enchantLevel, &md);
    outDef = std::max(0, ad);
    outMagDef = std::max(0, md);
}

bool GameDatabase::canEquipItem(uint16_t itemId, int charLevel, int classId, std::string* outReason,
                                int targetSlot) const {
    // 1:1 with CHAR_CanEquipItem @0x07b684
    int slot = itemEquipSlot(itemId);
    if (slot < 0 || slot >= 8) {
        if (outReason) *outReason = "Not equippable";
        return false;
    }
    if ((itemFlags(itemId) & 0x20u) != 0u) {
        if (outReason) *outReason = "Item sealed";
        return false;
    }
    if (targetSlot == 7 && slot == 6) {
        if (!isDualWieldWeapon(itemId) || (classId != 0 && classId != 2)) {
            if (outReason) *outReason = "Cannot dual wield";
            return false;
        }
    }
    int reqLv = itemReqLevel(itemId);
    if (charLevel < reqLv) {
        if (outReason) *outReason = "Requires Lv." + std::to_string(reqLv);
        return false;
    }
    uint8_t mask = itemClassMask(itemId);
    if (classId >= 0 && classId < 6 && ((mask >> classId) & 1u) == 0u) {
        if (outReason) *outReason = "Wrong class";
        return false;
    }
    return true;
}

ItemRecoverInfo GameDatabase::itemRecoverInfo(uint16_t itemId) const {
    ItemRecoverInfo info;
    const GameTable* t = table(TableId::ITEMRECOVERBASE);
    if (!t || t->rowSize < 7) return info;
    for (uint32_t i = 0; i < t->rowCount; ++i) {
        const uint8_t* r = &t->data[static_cast<size_t>(i) * t->rowSize];
        if (readU16LE(r) == itemId) {
            info.type = r[2];
            info.minVal = readU16LE(r + 3);
            info.maxVal = readU16LE(r + 5);
            return info;
        }
    }
    return info;
}

int GameDatabase::itemBuffId(uint16_t itemId) const {
    const auto* t=table(TableId::ITEMBUFFBASE);
    if (t && t->rowSize>=3) {
        for (uint32_t i=0;i<t->rowCount;++i) {
            const auto* row=t->data.data()+size_t(i)*t->rowSize;
            if (readU16LE(row)==itemId) return row[2];
        }
    }
    return -1;
}

bool GameDatabase::itemOptionPercent(uint8_t option) const {
    const auto* t=table(TableId::ITEMOPTINFOBASE);
    return t && t->rowSize>=7 && option<t->rowCount && t->data[size_t(option)*t->rowSize+6]!=0;
}

const std::string& GameDatabase::itemOptionName(uint8_t optId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::ITEMOPTINFOBASE);
    if (!t || optId >= t->rowCount || t->rowSize < 2) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(optId) * t->rowSize]));
}

const char* GameDatabase::equipSlotLabel(int slot0to7) {
    static constexpr const char* kLabels[8] = {
        "Head", "Gloves", "Neck", "Ring", "Body", "Boots", "Weapon", "Offhand"
    };
    return (slot0to7 >= 0 && slot0to7 < 8) ? kLabels[slot0to7] : "Item";
}

const std::string& GameDatabase::actName(uint16_t actId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::ACTDATABASE);
    if (!t || actId >= t->rowCount || t->rowSize < 2) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(actId) * t->rowSize]));
}

int GameDatabase::skillAtlasIndexForAct(uint16_t actId) const {
    auto it = skillAtlasByActId_.find(actId);
    if (it == skillAtlasByActId_.end()) return -1;
    int cls = static_cast<int>((it->second >> 4) & 0x0Fu);
    int slot = static_cast<int>(it->second & 0x0Fu);
    return cls * 16 + slot;
}

const std::string& GameDatabase::monsterName(uint16_t monId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::MONDATABASE);
    if (!t || monId >= t->rowCount || t->rowSize < 2) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(monId) * t->rowSize]));
}

const std::string& GameDatabase::npcName(uint16_t npcId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::NPCINFOBASE);
    if (!t || npcId >= t->rowCount || t->rowSize < 2) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(npcId) * t->rowSize]));
}

const std::string& GameDatabase::questName(uint16_t questId) const {
    static const std::string kEmpty;
    const GameTable* t = table(TableId::QUESTINFOBASE);
    if (!t || questId >= t->rowCount || t->rowSize < 4) return kEmpty;
    return textEn_.get(readU16LE(&t->data[static_cast<size_t>(questId) * t->rowSize + 2]));
}

const std::vector<uint16_t>& GameDatabase::questDropMonstersForItem(uint16_t itemId) const {
    static const std::vector<uint16_t> kEmpty;
    auto it = questDropMonstersByItem_.find(itemId);
    return (it != questDropMonstersByItem_.end()) ? it->second : kEmpty;
}

BuffMetaInfo GameDatabase::buffMeta(uint16_t buffId) const {
    if (buffId < buffMeta_.size()) return buffMeta_[buffId];
    return BuffMetaInfo{"Buff", false, -1};
}

BuffMetaInfo GameDatabase::charStateMeta(uint8_t stateId) const {
    if (stateId < stateMeta_.size()) return stateMeta_[stateId];
    return BuffMetaInfo{"Status", false, -1};
}

int GameDatabase::portraitIconForChar(uint8_t ctype, uint16_t charId, int fallbackClassId) const {
    uint32_t key = (static_cast<uint32_t>(ctype) << 16) | charId;
    if (auto it = portraitIconByKey_.find(key); it != portraitIconByKey_.end()) {
        if (it->second >= 0 && it->second <= 19) return static_cast<int>(it->second);
    }
    if (ctype == 0u) return 0; // Hero (Lucio)
    // Strict lookup (1:1 CHARSYSTEM_FindPortrait @0x844a4): never substitute another character's portrait on miss.
    (void)fallbackClassId;
    return -1;
}

PortraitDrawSpec GameDatabase::portraitSpecForChar(uint8_t ctype, uint16_t charId, int emotion) const {
    // 1:1 with CHARSYSTEM_FindPortrait @0x0844a4 and Portrait_Draw @0x0c6060
    PortraitDrawSpec spec{};
    const GameTable* tPort = table(TableId::PORTRAITBASE);
    if (!tPort || tPort->rowSize < 11) return spec;
    for (uint32_t r = 0; r < tPort->rowCount; ++r) {
        const uint8_t* row = &tPort->data[static_cast<size_t>(r) * tPort->rowSize];
        if (row[0] != ctype || readU16LE(row + 1) != charId) continue;
        spec.rowIdx = static_cast<int>(r);
        spec.miniIconIdx = static_cast<int8_t>(row[3]);
        spec.sheetIdx = static_cast<int>(row[5]);
        spec.basePieceIdx = static_cast<int8_t>(row[6]);
        spec.exprPieceIdx = -1;
        if (spec.rowIdx == 5 && emotion == 3) {
            spec.sheetIdx = 7;
            spec.basePieceIdx = 2;
        } else if (emotion >= 1 && emotion <= 3) {
            spec.exprPieceIdx = static_cast<int8_t>(row[7 + emotion]);
        }
        spec.valid = (spec.sheetIdx >= 0 && spec.sheetIdx < 9 && spec.basePieceIdx >= 0);
        return spec;
    }
    return spec;
}

std::string GameDatabase::cleanGameText(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == '&' && i + 1 < raw.size() && (raw[i + 1] == 'N' || raw[i + 1] == 'n')) {
            out.push_back('\n');
            ++i;
            continue;
        }
        if (c == '$' && i + 1 < raw.size()) {
            ++i;
            continue;
        }
        if (c == '\r') continue;
        if (c < 0x20u && c != '\n') {
            out.push_back(' ');
            continue;
        }
        out.push_back(static_cast<char>(c));
    }
    return foldLatin1Utf8ToAscii(out);
}

QuestMetaInfo GameDatabase::questMeta(uint16_t questId) const {
    QuestMetaInfo meta;
    meta.questId = questId;
    const GameTable* tInfo = table(TableId::QUESTINFOBASE);
    if (!tInfo || questId >= tInfo->rowCount || tInfo->rowSize < 26) return meta;
    const uint8_t* row = &tInfo->data[static_cast<size_t>(questId) * tInfo->rowSize];
    meta.groupId = readU16LE(row + 0);
    meta.title = cleanGameText(textEn_.get(readU16LE(row + 2)));
    meta.beginNpcId = readI16LE(row + 4);
    meta.endNpcId = readI16LE(row + 6);
    meta.targetMapId = readI16LE(row + 8);
    meta.completeType = row[12];
    meta.flags = row[13];
    uint16_t summaryId = readU16LE(row + 14);
    uint16_t altId = readU16LE(row + 16);
    uint16_t compTextId = readU16LE(row + 18);
    std::string rawSummary = textEn_.get(summaryId);
    if (rawSummary.empty() && altId != 0u) rawSummary = textEn_.get(altId);
    meta.summary = cleanGameText(rawSummary);
    if (compTextId != 0u) meta.completeSummary = cleanGameText(textEn_.get(compTextId));

    if (const GameTable* tGrp = table(TableId::QUESTGROUPBASE);
        tGrp && meta.groupId < tGrp->rowCount && tGrp->rowSize >= 3) {
        meta.isMainQuest = (tGrp->data[static_cast<size_t>(meta.groupId) * tGrp->rowSize + 2] != 0u);
    }

    meta.linkStart = readU16LE(row + 20);
    meta.linkCount = row[22];

    uint16_t compStart = readU16LE(row + 23);
    uint8_t compCount = std::min<uint8_t>(row[25], 4u);
    if (compCount > 0u) {
        if (const GameTable* tComp = table(TableId::QUESTCOMPLETEBASE); tComp && tComp->rowSize >= 4) {
            // Shipped Q311 points one past T64. Its summary matches Q310:
            // 20 Condensed Power Crystals. Never override a valid replacement row.
            if (questId == 311 && compStart == 371 && tComp->rowCount == 371 &&
                compCount == 1 && meta.completeType == 1) {
                const auto* last = tComp->data.data() + 370 * tComp->rowSize;
                if (readU16LE(last) == 1064 && readU16LE(last + 2) == 20) --compStart;
            }
            for (uint8_t j = 0; j < compCount; ++j) {
                uint32_t idx = static_cast<uint32_t>(compStart) + j;
                if (idx >= tComp->rowCount) break;
                const uint8_t* crow = &tComp->data[static_cast<size_t>(idx) * tComp->rowSize];
                QuestObjectiveDef obj;
                obj.targetId = readU16LE(crow + 0);
                obj.requiredCount = readU16LE(crow + 2);
                if (tComp->rowSize >= 6) obj.completionEventId = readI16LE(crow + 4);
                meta.objectives.push_back(obj);
            }
        }
    }
    return meta;
}

uint16_t GameDatabase::questCount() const {
    const GameTable* tInfo = table(TableId::QUESTINFOBASE);
    return tInfo ? static_cast<uint16_t>(tInfo->rowCount) : 0u;
}

bool GameDatabase::isQuestReadyToBegin(uint16_t questId,
                                       const std::function<uint8_t(uint16_t)>& getQuestState) const {
    // 1:1 with QUESTSYSTEM_IsReadyToBegin @0x9a7c8
    if (!getQuestState) return false;
    const GameTable* tInfo = table(TableId::QUESTINFOBASE);
    if (!tInfo || questId >= tInfo->rowCount || tInfo->rowSize < 26) return false;
    const uint8_t* row = &tInfo->data[static_cast<size_t>(questId) * tInfo->rowSize];
    const uint8_t completeType = row[12];
    if (completeType == 6u) return false;
    // Offline build: no completion callback for currency exchange, arena,
    // siege or app review. Filter offers/badges only, never mutate old saves.
    if (completeType == 7u && (questId == 284 || questId == 286 ||
                              questId == 287 || questId == 297)) return false;
    if (getQuestState(questId) != 0u) return false;

    const uint16_t linkStart = readU16LE(row + 20);
    const uint8_t linkCount = row[22];
    if (linkCount > 0u) {
        const GameTable* tLink = table(TableId::QUESTLINKBASE);
        if (!tLink || tLink->rowSize < 5 || linkStart + linkCount > tLink->rowCount) return false;
        {
            for (uint8_t k = 0; k < linkCount; ++k) {
                const uint32_t idx = static_cast<uint32_t>(linkStart) + k;
                const uint8_t* lr = &tLink->data[static_cast<size_t>(idx) * tLink->rowSize];
                const uint16_t reqQ = readU16LE(lr + 2);
                const uint8_t reqMin = lr[4];
                if (reqQ >= tInfo->rowCount || getQuestState(reqQ) < reqMin) return false;
            }
        }
    }
    return true;
}

std::vector<uint16_t> GameDatabase::questsOfferedByNpc(
    uint16_t npcId, const std::function<uint8_t(uint16_t)>& getQuestState) const {
    std::vector<uint16_t> mainQuests;
    std::vector<uint16_t> sideQuests;
    if (!getQuestState) return mainQuests;
    const GameTable* tInfo = table(TableId::QUESTINFOBASE);
    const GameTable* tGrp = table(TableId::QUESTGROUPBASE);
    if (!tInfo || tInfo->rowSize < 26) return mainQuests;
    for (uint32_t qid = 0; qid < tInfo->rowCount; ++qid) {
        const uint8_t* row = &tInfo->data[static_cast<size_t>(qid) * tInfo->rowSize];
        if (readI16LE(row + 4) != static_cast<int16_t>(npcId)) continue;
        if (!isQuestReadyToBegin(static_cast<uint16_t>(qid), getQuestState)) continue;
        const uint16_t grpId = readU16LE(row + 0);
        const bool isMain = (tGrp && grpId < tGrp->rowCount && tGrp->rowSize >= 3 &&
                             tGrp->data[static_cast<size_t>(grpId) * tGrp->rowSize + 2] != 0u);
        if (isMain) mainQuests.push_back(static_cast<uint16_t>(qid));
        else sideQuests.push_back(static_cast<uint16_t>(qid));
    }
    mainQuests.insert(mainQuests.end(), sideQuests.begin(), sideQuests.end());
    return mainQuests;
}

bool GameDatabase::hasQuestOfferedByNpc(
    uint16_t npcId, const std::function<uint8_t(uint16_t)>& getQuestState) const {
    if (!getQuestState) return false;
    const GameTable* tInfo = table(TableId::QUESTINFOBASE);
    if (!tInfo || tInfo->rowSize < 26) return false;
    for (uint32_t qid = 0; qid < tInfo->rowCount; ++qid) {
        const uint8_t* row = &tInfo->data[static_cast<size_t>(qid) * tInfo->rowSize];
        if (readI16LE(row + 4) != static_cast<int16_t>(npcId)) continue;
        if (isQuestReadyToBegin(static_cast<uint16_t>(qid), getQuestState)) return true;
    }
    return false;
}

ClassStarterInfo GameDatabase::classStarterInfo(int classId) const {
    classId = ((classId % 6) + 6) % 6;
    ClassStarterInfo ci;
    ci.name = className(classId);
    ci.desc = (static_cast<size_t>(classId) < classes_.size()) ? classes_[classId].desc : "";
    ci.portraitIdx = portraitIconForChar(0, 0, classId);

    const GameTable* t0 = table(TableId::CHARCLASSBASE);
    if (t0 && static_cast<uint32_t>(classId) < t0->rowCount && t0->rowSize >= 17) {
        const uint8_t* r = t0->data.data() + static_cast<size_t>(classId) * t0->rowSize;
        // 1:1 with SELECTCLASS_DrawStat @0xbc1c0: raw CHARCLASSBASE[4..8] values (no /2).
        ci.str = static_cast<int>(r[4]);
        ci.dex = static_cast<int>(r[5]);
        ci.vit = static_cast<int>(r[6]);
        ci.intel = static_cast<int>(r[7]);
        ci.men = static_cast<int>(r[8]);
        ci.luk = static_cast<int>(r[9]);
        ci.starterWeaponId = readU16LE(r + 12);
        ci.starterActId = r[14];
    }
    static const char* kWeaponLabels[6] = {
        "2H Axe / 2H Sword", "Sword & Shield", "Dual Dagger",
        "Bow / Crossbow", "Mace / Staff", "Staff / Orb"
    };
    ci.weaponTypeLabel = kWeaponLabels[classId];

    // 1:1 with CHAR_MakeDisplayInfo @0x07587c & NPCINFOBASE[390..395]: all 6 classes use displayInfo = 0
    NpcAbilityData ab = npcAbilityData(static_cast<uint16_t>(390 + classId));
    ci.showcaseHeadId = ab.headId;
    ci.showcaseArmorId = ab.armorId;
    ci.showcaseWeaponId = (ab.weaponId > 0) ? ab.weaponId : ci.starterWeaponId;
    ci.showcaseOffhandId = ab.offhandId;
    ci.defaultCostume = resolveCharacterCostume(0, ci.showcaseWeaponId, ci.showcaseArmorId,
                                                ci.showcaseOffhandId, ci.showcaseHeadId);
    return ci;
}

MonsterDataInfo GameDatabase::monsterStats(uint16_t monId) const {
    MonsterDataInfo m;
    m.id = monId;
    m.name = monsterName(monId);
    if (m.name.empty()) m.name = "Monster";
    const GameTable* t = table(TableId::MONDATABASE);
    if (!t || monId >= t->rowCount || t->rowSize < 37) return m;
    const uint8_t* r = t->data.data() + static_cast<size_t>(monId) * t->rowSize;
    // 1:1 CHAR_UpdateAttrFromMonster @0x787e4
    m.level = std::max<int>(1, r[2]);
    m.grade = r[3];
    m.attackDelay = (r[5] > 0) ? r[5] : 15u;
    m.moveSpeed = r[6];
    uint32_t rawHp = static_cast<uint32_t>(r[7]) | (static_cast<uint32_t>(r[8]) << 8) |
                     (static_cast<uint32_t>(r[9]) << 16) | (static_cast<uint32_t>(r[10]) << 24);
    m.maxHp = std::max<int>(20, rawHp > 0 ? static_cast<int>(rawHp) : (40 + m.level * 22));
    uint16_t rawDmg = readU16LE(r + 11);
    m.physDmg = std::max<int>(2, rawDmg > 0 ? static_cast<int>(rawDmg) : (2 + m.level * 2));
    m.atkRating = readU16LE(r + 13);
    m.defRating = readU16LE(r + 15);
    uint16_t rawDef = readU16LE(r + 17);
    m.physDef = std::max<int>(1, static_cast<int>(rawDef));
    m.magResPermille = static_cast<int>(r[19]) * 10;
    m.critPermille = static_cast<int>(r[20]) * 10;
    m.evadePermille = static_cast<int>(r[21]) * 10;
    m.bossResist = (m.grade == 2) ? 800 : 0;
    m.sightTiles = (r[22] > 0) ? r[22] : 6u;
    m.monFlags = r[27];
    // 1:1 EXPRESSBASE[22]: "40 15a*+aa*10/+" scaled by monster grade
    const int lvExp = 40 + 15 * m.level + (m.level * m.level) / 10;
    if (rawHp == 0u) m.exp = 0;
    else if (m.grade == 0) m.exp = std::max(2, lvExp / 2);
    else if (m.grade == 1) m.exp = lvExp;
    else m.exp = lvExp * 2;
    m.displayType = static_cast<int8_t>(r[0x17]);
    m.displayInfo = r[0x18];
    m.animTypeId = readU16LE(r + 0x19);
    m.paletteId = readI16LE(r + 0x1d);
    m.sfxHit = readU16LE(r + 33);
    m.sfxDeath = readU16LE(r + 35);
    m.costume.fill(-1);
    if (m.displayType == 3) {
        m.costume = monsterCostume(m.displayInfo);
    } else if (m.displayType == 4) {
        m.costume = resolveCharacterCostume(m.displayInfo, 0, 0, 0, 0);
    }
    if (m.displayType == 0 && m.animTypeId >= 321 && m.animTypeId < 382) {
        // Destructible/interactive object mobs (Bush, Jar, Ore, Barracks, Boxes) use i_npc.dat sec[3]
        m.packIdx = 7;
        m.animIdx = m.animTypeId;
    } else {
        AnimTypeInfo ai = resolveAnimDefForChar(m.animTypeId, 0, 0, 0, 0, m.displayType, m.displayInfo, 0);
        if (ai.valid) {
            m.packIdx = ai.packId;
            m.animIdx = ai.animBaseChunk;
        } else {
            m.packIdx = static_cast<uint8_t>((r[0x17] < 5) ? (2 + r[0x17]) : 2);
            m.animIdx = m.displayInfo;
        }
    }
    return m;
}

int GameDatabase::weaponAttackDelay(uint16_t weaponItemId) const {
    // 1:1 CHAR_UpdateAttrFromEquip @0x74552: T14 ITEMWEAPONBASE[r0 == itemCls][2] (default 10)
    if (weaponItemId == 0) return 10;
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tWeap = table(TableId::ITEMWEAPONBASE);
    if (!tItem || !tWeap || weaponItemId >= tItem->rowCount || tItem->rowSize < 3 || tWeap->rowSize < 3) return 10;
    const uint8_t itemCls = tItem->data[static_cast<size_t>(weaponItemId) * tItem->rowSize + 2];
    for (uint32_t i = 0; i < tWeap->rowCount; ++i) {
        const uint8_t* wr = tWeap->data.data() + static_cast<size_t>(i) * tWeap->rowSize;
        if (wr[0] == itemCls && wr[2] > 0) return static_cast<int>(wr[2]);
    }
    return 10;
}

namespace {
int32_t evalRpnLocal(const std::string& rpn, int32_t a, int32_t b = 0, int32_t c = 0) {
    std::array<int32_t, 32> st{};
    int sp = 0;
    auto push = [&](int32_t v) { if (sp < 32) st[sp++] = v; };
    auto pop = [&]() -> int32_t { return (sp > 0) ? st[--sp] : 0; };
    size_t i = 0, n = rpn.size();
    while (i < n) {
        char ch = rpn[i];
        if (ch == ' ' || ch == '\t') { ++i; continue; }
        if (ch >= 'a' && ch <= 'z') { push(ch == 'a' ? a : (ch == 'b' ? b : (ch == 'c' ? c : 0))); ++i; continue; }
        if (ch >= '0' && ch <= '9') {
            int32_t v = 0;
            while (i < n && rpn[i] >= '0' && rpn[i] <= '9') { v = v * 10 + (rpn[i] - '0'); ++i; }
            push(v); continue;
        }
        // 1:1 CAL_GetType @0x73d54: '-' is ALWAYS binary subtraction, never a negative literal prefix
        int32_t rhs = pop(), lhs = pop();
        switch (ch) {
            case '+': push(lhs + rhs); break;
            case '-': push(lhs - rhs); break;
            case '*': push(lhs * rhs); break;
            case '/': push(rhs != 0 ? lhs / rhs : 0); break;
            case '%': push(rhs != 0 ? lhs % rhs : 0); break;
            default: push(lhs); break;
        }
        ++i;
    }
    return (sp > 0) ? st[sp - 1] : 0;
}
} // namespace

int GameDatabase::neededLevelForSkill(uint16_t actId, int targetSkillLevel) const {
    // 1:1 with CHAR_GetNeededLevelForSkill @0x077e54
    const GameTable* tAct = table(TableId::ACTDATABASE);
    const GameTable* tTr = table(TableId::SKILLTRAINBASE);
    if (!tAct || !tTr || actId >= tAct->rowCount || tAct->rowSize < 23 || tTr->rowSize < 8) return 1;
    int8_t tid = static_cast<int8_t>(tAct->data[static_cast<size_t>(actId) * tAct->rowSize + 22]);
    if (tid < 0 || static_cast<uint32_t>(tid) >= tTr->rowCount) return 1;
    const uint8_t* tr = &tTr->data[static_cast<size_t>(tid) * tTr->rowSize];
    int lv = std::max(1, targetSkillLevel);
    return static_cast<int>(tr[4]) + static_cast<int>(tr[7]) * (lv - 1);
}

int GameDatabase::evalActManaCost(uint16_t actId, int skillLevel) const {
    // 1:1 with ACTDATA_GetMana @0x071840
    const GameTable* tAct = table(TableId::ACTDATABASE);
    const GameTable* tTr = table(TableId::SKILLTRAINBASE);
    if (!tAct || actId >= tAct->rowCount || tAct->rowSize < 23) return 10;
    const uint8_t* r = &tAct->data[static_cast<size_t>(actId) * tAct->rowSize];
    int32_t bUnlock = 1;
    int8_t tid = static_cast<int8_t>(r[22]);
    if (tTr && tid >= 0 && static_cast<uint32_t>(tid) < tTr->rowCount && tTr->rowSize >= 5) {
        bUnlock = tTr->data[static_cast<size_t>(tid) * tTr->rowSize + 4];
    }
    uint16_t manaTid = readU16LE(r + 12);
    const std::string& expr = textEng_.get(manaTid);
    if (expr.empty()) return 10;
    int mp = static_cast<int>(evalRpnLocal(expr, std::max(1, skillLevel), bUnlock));
    return std::max(0, mp);
}

std::array<GameDatabase::SkillChange,3> GameDatabase::skillChanges(uint16_t actId,int currentLevel) const {
    std::array<SkillChange,3> changes{};
    const auto* t=table(TableId::SKILLDESCBASE);
    if (!t || t->rowSize<16) return changes;
    const int unlock=actSkillMeta(actId,1).unlockLevel;
    for (uint32_t i=0;i<t->rowCount;++i) {
        const auto* row=t->data.data()+size_t(i)*t->rowSize;
        if (row[0]!=actId) continue;
        // T31 stores three RPN strings in memorytext_e and three localized
        // labels. The bit mask selects permille display independently per row.
        for (int k=0;k<3;++k) {
            // Some descriptions differ from the action or buff actually
            // executed. Keep the localized label and evaluate the gameplay row.
            uint16_t expr=readU16LE(row+4+k*2);
            if ((actId==20 && k==1) || (actId==96 && k<2) ||
                (actId==98 && k==1) || (actId==24 && k==1)) {
                std::array<ActUnitEntry,8> units{};
                const int n=actUnitsFor(actId,units);
                if (actId==24 && n>=2) expr=units[1].f1Tid;
                else if (n>0) expr=k ? units[0].f2Tid : units[0].f1Tid;
            } else if ((actId==51 && k==2) || (actId==107 && k==0)) {
                std::array<BuffUnitEntry,6> units{};
                if (buffUnitsFor(actId==51 ? 16 : 44,units)>0) expr=units[0].exprTid;
            }
            const auto& formula=textEng_.get(expr);
            if (formula.empty()) continue;
            auto& out=changes[k];
            out.label=foldLatin1Utf8ToAscii(textEn_.get(readU16LE(row+10+k*2)));
            out.percent=(row[3] & (1<<k))!=0;
            out.before=currentLevel>0 ? evalRpnLocal(formula,currentLevel,unlock) : 0;
            out.after=evalRpnLocal(formula,currentLevel+1,unlock);
        }
        break;
    }
    return changes;
}

BuffEffectSummary GameDatabase::evalBuffEffect(uint16_t buffId, int skillLevel) const {
    // 1:1 with CHAR_CreateBuff @0x07cd92 + CHAR_UpdateAttrFromBuff @0x074088
    BuffEffectSummary out;
    const GameTable* tBuff = table(TableId::BUFFDATABASE);
    const GameTable* tBu = table(TableId::BUFFUNITBASE);
    if (!tBuff || buffId >= tBuff->rowCount || tBuff->rowSize < 9) return out;
    const uint8_t* br = &tBuff->data[static_cast<size_t>(buffId) * tBuff->rowSize];
    out.isDebuff = (br[0] & 0x01u) != 0u;
    const int lv = std::max(1, skillLevel);
    const std::string& durExpr = textEng_.get(readU16LE(br + 2));
    if (!durExpr.empty()) {
        int32_t d = evalRpnLocal(durExpr, lv);
        if (d > 0) out.durationSec = static_cast<float>(std::clamp<int32_t>(d, 3, 180));
    }
    if (tBu && tBu->rowSize >= 5) {
        uint32_t uStart = br[4];
        uint32_t uCnt = br[5];
        for (uint32_t k = 0; k < uCnt && (uStart + k) < tBu->rowCount; ++k) {
            const uint8_t* ur = &tBu->data[static_cast<size_t>(uStart + k) * tBu->rowSize];
            if (ur[0] != 0) continue;
            uint8_t attr = ur[1];
            uint8_t op = ur[2];
            int32_t val = 10;
            uint16_t fTid = readU16LE(ur + 3);
            if (fTid < textEng_.strings.size()) {
                const std::string& expr = textEng_.get(fTid);
                if (!expr.empty()) val = evalRpnLocal(expr, lv);
            }
            const bool neg = out.isDebuff || op == 3 || op == 8;
            if (op == 6 || op == 7 || op == 8) {
                int pct = std::clamp<int>(static_cast<int>(val / 10), 0, 80);
                if (neg) pct = -pct;
                if (attr == 3 || attr == 12 || attr == 13 || attr == 18 || attr == 45) out.atkPct += pct;
                else if (attr == 7 || attr == 8 || attr == 15 || attr == 16) out.defPct += pct;
                else if (attr == 10 || attr == 11 || attr == 17) out.critBonus += pct;
                else if (attr == 6) out.evadeBonus += pct;
            } else {
                int dv = neg ? -static_cast<int>(val) : static_cast<int>(val);
                if (attr == 21) out.flatHp += std::clamp(dv, -500, 2000);
                else if (attr == 22) out.flatMp += std::clamp(dv, -500, 2000);
                else if (attr == 10 || attr == 11 || attr == 17) out.critBonus += std::clamp(dv / 10, -40, 40);
                else if (attr == 6) out.evadeBonus += std::clamp(dv / 10, -40, 40);
            }
        }
    }
    return out;
}

int GameDatabase::actUnitsFor(uint16_t actId, std::array<ActUnitEntry, 8>& out,
                              uint8_t* outUnlockLevel, uint8_t* outActCondId) const {
    if (outUnlockLevel) *outUnlockLevel = 1;
    if (outActCondId) *outActCondId = 0;
    const GameTable* tAct = table(TableId::ACTDATABASE);
    const GameTable* tU = table(TableId::ACTUNITBASE);
    if (!tAct || !tU || actId >= tAct->rowCount || tAct->rowSize < 23 || tU->rowSize < 11) return 0;
    const uint8_t* ar = &tAct->data[static_cast<size_t>(actId) * tAct->rowSize];
    if (outActCondId) *outActCondId = ar[6];
    if (outUnlockLevel) {
        const GameTable* tTr = table(TableId::SKILLTRAINBASE);
        const int8_t tid = static_cast<int8_t>(ar[22]);
        if (tTr && tid >= 0 && static_cast<uint32_t>(tid) < tTr->rowCount && tTr->rowSize >= 5) {
            *outUnlockLevel = (tTr->data[static_cast<size_t>(tid) * tTr->rowSize + 4] > 0)
                            ? tTr->data[static_cast<size_t>(tid) * tTr->rowSize + 4] : 1;
        }
    }
    const uint16_t uStart = readU16LE(ar + 16);
    const uint8_t uCnt = std::min<uint8_t>(ar[18], static_cast<uint8_t>(out.size()));
    int count = 0;
    for (uint8_t k = 0; k < uCnt; ++k) {
        const uint32_t idx = static_cast<uint32_t>(uStart) + k;
        if (idx >= tU->rowCount) break;
        const uint8_t* ur = &tU->data[static_cast<size_t>(idx) * tU->rowSize];
        ActUnitEntry e{};
        e.utype = ur[0];
        e.scope = ur[1];
        e.condId = ur[2];
        e.param = ur[3];
        e.op = ur[4];
        e.f1Tid = readU16LE(ur + 5);
        e.f2Tid = readU16LE(ur + 7);
        e.hitEffectId = static_cast<int8_t>(ur[9]);
        e.hitSfxId = ur[10];
        out[static_cast<size_t>(count++)] = e;
    }
    return count;
}

int GameDatabase::buffUnitsFor(uint16_t buffId, std::array<BuffUnitEntry, 6>& out,
                               uint8_t* outFlags, float* outDurationSec,
                               int skillLevel) const {
    if (outFlags) *outFlags = 0;
    if (outDurationSec) *outDurationSec = 12.0f;
    const GameTable* tBuff = table(TableId::BUFFDATABASE);
    const GameTable* tBu = table(TableId::BUFFUNITBASE);
    if (!tBuff || !tBu || buffId >= tBuff->rowCount || tBuff->rowSize < 9 || tBu->rowSize < 5) return 0;
    const uint8_t* br = &tBuff->data[static_cast<size_t>(buffId) * tBuff->rowSize];
    if (outFlags) *outFlags = br[0];
    if (outDurationSec) {
        const std::string& durExpr = textEng_.get(readU16LE(br + 2));
        if (!durExpr.empty()) {
            const int32_t d = evalRpnLocal(durExpr, std::max(1, skillLevel));
            if (d > 0) *outDurationSec = static_cast<float>(std::clamp<int32_t>(d, 1, 180));
        }
    }
    const uint32_t uStart = br[4];
    const uint32_t uCnt = std::min<uint32_t>(br[5], static_cast<uint32_t>(out.size()));
    int count = 0;
    for (uint32_t k = 0; k < uCnt; ++k) {
        const uint32_t idx = uStart + k;
        if (idx >= tBu->rowCount) break;
        const uint8_t* ur = &tBu->data[static_cast<size_t>(idx) * tBu->rowSize];
        out[static_cast<size_t>(count++)] = {ur[0], ur[1], ur[2], readU16LE(ur + 3)};
    }
    return count;
}

ActSkillData GameDatabase::actSkillMeta(uint16_t actId, int skillLevel) const {
    // 1:1 with ACTDATABASE (T25) + ACTUNITBASE (T26) + SKILLTRAINBASE (T32)
    ActSkillData s;
    s.actId = actId;
    s.name = actName(actId);
    const int lv = std::max(1, skillLevel);
    const GameTable* t = table(TableId::ACTDATABASE);
    const GameTable* tTr = table(TableId::SKILLTRAINBASE);
    const GameTable* tU = table(TableId::ACTUNITBASE);
    if (t && actId < t->rowCount && t->rowSize >= 30) {
        const uint8_t* r = t->data.data() + static_cast<size_t>(actId) * t->rowSize;
        int8_t tid = static_cast<int8_t>(r[22]);
        if (tTr && tid >= 0 && static_cast<uint32_t>(tid) < tTr->rowCount && tTr->rowSize >= 8) {
            const uint8_t* tr = &tTr->data[static_cast<size_t>(tid) * tTr->rowSize];
            s.unlockLevel = tr[4] > 0 ? tr[4] : 1;
            s.maxLevel = tr[5] > 0 ? tr[5] : 15;
            s.stepLevel = tr[7] > 0 ? tr[7] : 3;
        }
        s.mpCost = evalActManaCost(actId, lv);
        uint16_t rawCd = readU16LE(r + 14);
        s.cooldownSec = rawCd > 0 ? std::max(0.5f, static_cast<float>(rawCd)) : 3.0f;
        uint8_t dist = r[5];
        s.rangePx = (dist > 0) ? std::max<float>(44.0f, static_cast<float>(dist) * 16.0f) : 48.0f;
        s.isProjectile = (r[7] == 2);
        s.transmitId = static_cast<int8_t>(r[8]);
        s.targetType = r[2];
        s.condition = r[6];
        s.isAoe = (s.targetType == 3);
        int16_t rawHitSfx = readI16LE(r + 28);
        s.actHitSfxId = (rawHitSfx >= 0) ? rawHitSfx : -1;
        s.effectId = 0;
        s.castEffectId1 = static_cast<int8_t>(r[23]);
        s.castEffectId2 = static_cast<int8_t>(r[24]);
        // r[25] is UNVERIFIED in CHAR_ProcessAction; do not spawn as castEffectId3.
        s.castEffectId3 = -1;
        s.castSfxId = readI16LE(r + 26);
        s.triggersShake = (r[10] & 0x08u) != 0u;
        s.hitCount = 0;

        uint16_t uStart = readU16LE(r + 16);
        uint8_t uCnt = r[18];
        if (tU && tU->rowSize >= 11) {
            for (uint8_t k = 0; k < uCnt && (uStart + k) < tU->rowCount; ++k) {
                const uint8_t* ur = &tU->data[static_cast<size_t>(uStart + k) * tU->rowSize];
                uint8_t utype = ur[0];
                uint8_t scope = ur[1];
                const int8_t ueff = static_cast<int8_t>(ur[9]);
                if (ueff >= 0 && s.hitEffectId < 0) s.hitEffectId = ueff;
                const std::string& f1 = textEng_.get(readU16LE(ur + 5));
                const std::string& f2 = textEng_.get(readU16LE(ur + 7));
                if (utype == 0 || utype == 1) {
                    s.isMagic = (utype == 1);
                    if (scope == 3 || scope == 9) s.isAoe = true;
                    s.scaleOp = ur[4];
                    int32_t v1 = f1.empty() ? 1000 : evalRpnLocal(f1, lv, s.unlockLevel);
                    int32_t v2 = f2.empty() ? 0 : evalRpnLocal(f2, lv, s.unlockLevel);
                    s.scalePermille = std::max<int32_t>(100, v1);
                    s.flatBonus = std::max<int32_t>(0, v2);
                    s.damageMult = std::max(0.5f, static_cast<float>(s.scalePermille) / 1000.0f);
                    s.hitCount++;
                } else if (utype == 2) {
                    s.buffId = ur[3];
                    s.buffTargetSelf = (scope == 1);
                    s.buffDurationSec = evalBuffEffect(s.buffId, lv).durationSec;
                } else if (utype == 3) {
                    if (scope == 3 || scope == 9) s.isAoe = true;
                    int32_t st = f2.empty() ? 2 : evalRpnLocal(f2, lv, s.unlockLevel);
                    s.stunSec = std::clamp(static_cast<float>(st), 1.0f, 6.0f);
                } else if (utype == 5) {
                    s.isHeal = true;
                    s.healPermille = f1.empty() ? 1500 : evalRpnLocal(f1, lv, s.unlockLevel);
                    s.healFlat = f2.empty() ? 0 : evalRpnLocal(f2, lv, s.unlockLevel);
                }
            }
        }
        if (s.hitCount == 0) s.hitCount = 1;
        if (!s.isHeal && (s.name.find("Heal") != std::string::npos || s.name.find("Cure") != std::string::npos)) {
            s.isHeal = true;
            s.healPermille = 1500;
        }
    }
    return s;
}

ActTransmitData GameDatabase::actTransmitInfo(uint16_t actId) const {
    // 1:1 with ACTDATABASE[+8] -> T27 ACTTRANSMITBASE (41x8B) & T30 ACTTRANSMIT_ADDBASE (14x13B)
    ActTransmitData out{};
    const GameTable* tAct = table(TableId::ACTDATABASE);
    const GameTable* tTx = table(TableId::ACTTRANSMITBASE);
    if (!tAct || !tTx || actId >= tAct->rowCount || tAct->rowSize < 30 || tTx->rowSize < 8) return out;
    const uint8_t* ar = tAct->data.data() + static_cast<size_t>(actId) * tAct->rowSize;
    const int8_t tid = static_cast<int8_t>(ar[8]);
    if (tid < 0 || static_cast<uint32_t>(tid) >= tTx->rowCount) return out;
    const uint8_t* tr = tTx->data.data() + static_cast<size_t>(tid) * tTx->rowSize;
    out.valid = true;
    out.transmitId = tid;
    out.mode = tr[0];
    out.flags = tr[1];
    out.visualId = readU16LE(tr + 2);
    out.param4 = tr[4];
    out.impactEffectId = static_cast<int8_t>(tr[5]);
    out.param6 = tr[6];
    out.addIdx = static_cast<int8_t>(tr[7]);
    out.spawnOffsetX = 0;
    out.spawnOffsetY = -12;
    out.speedPxPerSec = 240.0f;
    const GameTable* tAdd = table(TableId::ACTTRANSMIT_ADDBASE);
    if (out.addIdx >= 0 && tAdd && static_cast<uint32_t>(out.addIdx) < tAdd->rowCount && tAdd->rowSize >= 13) {
        const uint8_t* addr = tAdd->data.data() + static_cast<size_t>(out.addIdx) * tAdd->rowSize;
        out.spawnOffsetX = readI16LE(addr + 1);
        out.spawnOffsetY = readI16LE(addr + 3);
        const uint8_t stepSpd = addr[10];
        if (stepSpd > 0) {
            out.speedPxPerSec = std::clamp(static_cast<float>(stepSpd) * 16.0f, 96.0f, 640.0f);
        }
    }
    return out;
}

EffectInfoData GameDatabase::effectInfo(uint16_t effectId) const {
    EffectInfoData out;
    const GameTable* t = table(TableId::EFFECTINFOBASE);
    if (!t || effectId >= t->rowCount || t->rowSize < 5) return out;
    const uint8_t* r = t->data.data() + static_cast<size_t>(effectId) * t->rowSize;
    out.valid = true;
    out.animChunkIdx = readU16LE(r + 0);
    out.flags = r[2];
    out.layer = static_cast<int8_t>(r[3]);
    out.packId = static_cast<int8_t>(r[4]);
    return out;
}

uint8_t GameDatabase::basicAttackActId(int classId, uint16_t weaponItemId) const {
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    if (weaponItemId > 0 && tItem && weaponItemId < tItem->rowCount && tItem->rowSize >= 3) {
        uint8_t itemCls = tItem->data[static_cast<size_t>(weaponItemId) * tItem->rowSize + 2];
        if (itemCls == 11) return 6;  // Bow (ITEMCLASSBASE[11])
        if (itemCls == 12) return 7;  // Crossbow (ITEMCLASSBASE[12])
        if (itemCls == 9 || itemCls == 10) return (classId == 4) ? 8 : 9; // Staff / Wand / Orb
    }
    if (classId == 3) return 6;
    if (classId == 4) return 8;
    if (classId == 5) return 9;
    return 2;
}

int16_t GameDatabase::weaponHitSfxId(uint16_t weaponItemId, int classId, bool crit, bool miss) const {
    // 1:1 CHAR_PlayHitSound @0x7dda0 + T13 ITEMCLASSBASE[+8/+10/+12]
    if (classId == 4 || classId == 5) return miss ? 55 : (crit ? 43 : 42);
    if (weaponItemId == 0) return miss ? 55 : (crit ? 44 : 45);
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tCls = table(TableId::ITEMCLASSBASE);
    if (!tItem || !tCls || weaponItemId >= tItem->rowCount || tItem->rowSize < 3 || tCls->rowSize < 14) {
        return miss ? 55 : (crit ? 44 : 45);
    }
    const uint8_t itemCls = tItem->data[static_cast<size_t>(weaponItemId) * tItem->rowSize + 2];
    if (itemCls >= tCls->rowCount) return miss ? 55 : (crit ? 44 : 45);
    const uint8_t* cr = tCls->data.data() + static_cast<size_t>(itemCls) * tCls->rowSize;
    const int16_t sfx = miss ? readI16LE(cr + 12) : (crit ? readI16LE(cr + 10) : readI16LE(cr + 8));
    return (sfx >= 0) ? sfx : (miss ? 55 : (crit ? 44 : 45));
}

int16_t GameDatabase::actHitSfxId(uint16_t actId) const {
    // 1:1 ACTDATABASE[+28..29] (CHAR_PlayHitSound @0x07de72) then ACTUNITBASE[+10]
    const GameTable* tAct = table(TableId::ACTDATABASE);
    if (tAct && actId < tAct->rowCount && tAct->rowSize >= 30) {
        const uint8_t* ar = tAct->data.data() + static_cast<size_t>(actId) * tAct->rowSize;
        const int16_t dbSfx = readI16LE(ar + 28);
        if (dbSfx >= 0) return dbSfx;
    }
    const GameTable* tU = table(TableId::ACTUNITBASE);
    if (!tAct || !tU || actId >= tAct->rowCount || tAct->rowSize < 19 || tU->rowSize < 11) return -1;
    const uint8_t* ar = tAct->data.data() + static_cast<size_t>(actId) * tAct->rowSize;
    const uint16_t uStart = readU16LE(ar + 16);
    const uint8_t uCnt = ar[18];
    for (uint8_t k = 0; k < uCnt; ++k) {
        const uint32_t idx = static_cast<uint32_t>(uStart) + k;
        if (idx >= tU->rowCount) break;
        const uint8_t sfx = tU->data[static_cast<size_t>(idx) * tU->rowSize + 10];
        if (sfx != 255u) return static_cast<int16_t>(sfx);
    }
    return -1;
}

int GameDatabase::faceOffsetForChar(uint8_t charType, uint16_t refId, int classId) const {
    (void)classId;
    if (charType == 0) return 36;
    if (charType == 2) {
        const GameTable* tNpc = table(TableId::NPCINFOBASE);
        if (tNpc && refId < tNpc->rowCount && tNpc->rowSize >= 14) {
            return 34;
        }
        return 34;
    }
    if (charType == 1) {
        const GameTable* tMon = table(TableId::MONDATABASE);
        if (tMon && refId < tMon->rowCount && tMon->rowSize >= 37) {
            const uint8_t grade = tMon->data[static_cast<size_t>(refId) * tMon->rowSize + 3];
            return (grade >= 2) ? 48 : 34;
        }
    }
    return 36;
}

std::string GameDatabase::ambientSfxFilename(int16_t ambientSfxId) const {
    if (ambientSfxId < 0) return {};
    return sfxFilename(static_cast<uint16_t>(ambientSfxId));
}

QuestRewardInfo GameDatabase::questRewards(uint16_t questId, int heroClass) const {
    QuestRewardInfo info;
    info.exp = info.gold = 0;
    const auto* quests = table(TableId::QUESTINFOBASE);
    const auto* rewards = table(TableId::QUESTREWARDBASE);
    if (!quests || quests->rowSize < 29 || questId >= quests->rowCount ||
        !rewards || rewards->rowSize < 5 || heroClass < 0 || heroClass >= 6) return info;
    // QUESTSYSTEM_CheckReward @0x9aee8 / ApplyReward @0x9b120.
    // T67 byte 4 is the recipient class mask, not a quest number.
    const auto* q = quests->data.data() + static_cast<size_t>(questId) * quests->rowSize;
    info.exp = readU16LE(q + 10);
    const uint32_t first = readU16LE(q + 26);
    const uint32_t end = std::min<uint32_t>(first + q[28], rewards->rowCount);
    for (uint32_t i = first; i < end; ++i) {
        const auto* row = rewards->data.data() + static_cast<size_t>(i) * rewards->rowSize;
        if (!(row[4] & (1u << heroClass))) continue;
        const uint16_t item = readU16LE(row);
        const uint16_t amount = readU16LE(row + 2);
        if (!item) info.gold += amount;
        else if (amount && !isBackpackItem(item)) info.items.emplace_back(item, amount);
    }
    // 1:1 with QUESTSYSTEM_IsReadyToBegin @0x09a7c8: QUESTLINKBASE[+2] is prerequisite quest ID,
    // NOT a next quest to auto-accept.
    info.nextQuestId = 0;
    return info;
}

std::string GameDatabase::npcGreetingText(uint16_t npcId) const {
    // 1:1 with NPCSYSTEM_CheckFunctionDisplay @0x09869c & NPCSYSTEM_MakeFunctionList @0x0988cc
    // NPCDESCBASE (Table 49): u16[+0] npcId, u16[+2] textId
    const GameTable* t = table(TableId::NPCDESCBASE);
    if (!t || t->rowSize < 4) return {};
    for (uint32_t i = 0; i < t->rowCount; ++i) {
        const uint8_t* r = t->data.data() + static_cast<size_t>(i) * t->rowSize;
        if (readU16LE(r + 0) == npcId) {
            const uint16_t tid = readU16LE(r + 2);
            return textString(tid);
        }
    }
    return {};
}

std::array<int16_t,20> GameDatabase::monsterCostume(uint8_t displayInfo) const {
    std::array<int16_t,20> costume;
    costume.fill(-1);
    const GameTable* tMc = table(TableId::MONSTERCOSTUMEBASE);
    if (tMc && displayInfo < tMc->rowCount && tMc->rowSize >= 3) {
        // 1:1 CHAR_CalculateCostumePartsIndex dt==3 jump table @0x0765d2..0x076614
        const uint8_t* mc = tMc->data.data() + static_cast<size_t>(displayInfo) * tMc->rowSize;
        const int8_t c0 = static_cast<int8_t>(mc[0]);
        const int8_t c1 = static_cast<int8_t>(mc[1]);
        const int8_t c2 = static_cast<int8_t>(mc[2]);
        costume[0] = c2;
        costume[1] = c1;
        costume[2] = c0;
        costume[3] = (c2 == -1) ? -1 : 5;
        for (int k = 4; k <= 10; ++k) {
            costume[k] = c1;
        }
    }
    return costume;
}

NpcDataInfo GameDatabase::npcInfo(uint16_t npcId) const {
    NpcDataInfo info;
    info.id = npcId;
    info.name = npcName(npcId);
    const GameTable* t = table(TableId::NPCINFOBASE);
    if (!t || npcId >= t->rowCount || t->rowSize < 9) return info;
    const uint8_t* r = t->data.data() + static_cast<size_t>(npcId) * t->rowSize;
    info.flags = r[2];
    info.displayType = static_cast<int8_t>(r[3]);
    info.displayInfo = r[4];
    info.animTypeId = readU16LE(r + 5);
    info.paletteId = readI16LE(r + 7);
    info.spritePack = r[3];
    info.animIdx = r[4];
    info.descId = readU16LE(r + 5);
    if (r[3] == 4) {
        info.usesCharPack = true;
        NpcAbilityData ab = npcAbilityData(npcId);
        info.costume = resolveCharacterCostume(r[4], ab.weaponId, ab.armorId, ab.offhandId, ab.headId);
    } else if (r[3] == 3) {
        info.usesCharPack = false;
        info.costume = monsterCostume(info.displayInfo);
    } else if (r[3] == 2) {
        info.usesCharPack = false;
        info.costume.fill(-1);
    } else {
        info.usesCharPack = false;
        info.costume.fill(-1);
        info.costume[0] = r[4];
    }
    return info;
}

bool GameDatabase::checkAnimCondition(uint8_t condId, int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                                      int8_t displayType, uint16_t displayInfo, uint32_t stateFlags) const {
    // 1:1 with CHAR_CheckCondition @0x076904
    const GameTable* tCond = table(TableId::CONDITIONBASE);
    if (!tCond || condId >= tCond->rowCount || tCond->rowSize < 5) return false;
    const uint8_t* cr = tCond->data.data() + static_cast<size_t>(condId) * tCond->rowSize;
    const int8_t type = static_cast<int8_t>(cr[0]);
    const uint32_t mask = static_cast<uint32_t>(cr[1]) |
                          (static_cast<uint32_t>(cr[2]) << 8) |
                          (static_cast<uint32_t>(cr[3]) << 16) |
                          (static_cast<uint32_t>(cr[4]) << 24);
    if (type == 0) return true;
    if (type == 1) {
        return (classId >= 0 && classId < 32) ? (((mask >> classId) & 1u) != 0u) : false;
    }
    if (type == 2 || type == 3) {
        uint16_t itemId = (type == 2) ? weaponItemId : offhandItemId;
        if (itemId == 0 && displayType == 4) {
            const GameTable* tCost = table(TableId::CHARACTERCOSTUMEBASE);
            if (tCost && displayInfo < tCost->rowCount && tCost->rowSize >= 10) {
                const uint8_t* costRow = tCost->data.data() + static_cast<size_t>(displayInfo) * tCost->rowSize;
                int16_t defItem = readI16LE(costRow + (type == 2 ? 6 : 8));
                if (defItem >= 0) itemId = static_cast<uint16_t>(defItem);
            }
        }
        if (itemId == 0) return (mask == 0u);
        const GameTable* tItem = table(TableId::ITEMDATABASE);
        if (!tItem || itemId >= tItem->rowCount || tItem->rowSize < 3) return (mask == 0u);
        uint8_t itemCls = tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + 2];
        return (itemCls < 32) && (((mask >> itemCls) & 1u) != 0u);
    }
    if (type == 4) {
        return (mask < 32) && (((stateFlags >> mask) & 1u) != 0u);
    }
    return false;
}

AnimTypeInfo GameDatabase::resolveAnimDefForChar(uint16_t animTypeId, uint8_t actionKind,
                                                 int classId, uint16_t weaponItemId, uint16_t offhandItemId,
                                                 int8_t displayType, uint16_t displayInfo,
                                                 uint32_t stateFlags) const {
    // 1:1 with CHAR_FindAnimationDefine @0x077234 (tr+2 is uint8_t count, NOT uint16_t!)
    AnimTypeInfo out;
    const GameTable* tType = table(TableId::ANIMATIONTYPEBASE);
    const GameTable* tDef = table(TableId::ANIMATIONDEFINEBASE);
    if (!tType || !tDef || animTypeId >= tType->rowCount || tType->rowSize < 3 || tDef->rowSize < 8) return out;
    const uint8_t* tr = tType->data.data() + static_cast<size_t>(animTypeId) * tType->rowSize;
    uint16_t startIdx = readU16LE(tr + 0);
    uint8_t count = tr[2];
    if (count == 0 || startIdx >= tDef->rowCount) return out;
    uint32_t endIdx = std::min<uint32_t>(tDef->rowCount, static_cast<uint32_t>(startIdx) + count);

    const uint8_t* best = nullptr;
    const uint8_t* actionFallback = nullptr;
    for (uint32_t i = startIdx; i < endIdx; ++i) {
        const uint8_t* dr = tDef->data.data() + static_cast<size_t>(i) * tDef->rowSize;
        if (dr[0] != actionKind) continue;
        if (!actionFallback) actionFallback = dr;
        uint16_t m0 = readU16LE(dr + 1);
        uint16_t m1 = readU16LE(dr + 3);
        bool ok0 = (m0 == 0u);
        for (uint8_t b = 0; !ok0 && b < 16; ++b) {
            if (((m0 >> b) & 1u) && checkAnimCondition(b, classId, weaponItemId, offhandItemId, displayType, displayInfo, stateFlags)) {
                ok0 = true;
            }
        }
        if (!ok0) continue;
        bool ok1 = (m1 == 0u);
        for (uint8_t b = 0; !ok1 && b < 16; ++b) {
            if (((m1 >> b) & 1u) && checkAnimCondition(b, classId, weaponItemId, offhandItemId, displayType, displayInfo, stateFlags)) {
                ok1 = true;
            }
        }
        if (ok1) {
            best = dr;
            break;
        }
    }
    if (!best) {
        if (!actionFallback && actionKind > 2) return out;
        best = actionFallback ? actionFallback : (tDef->data.data() + static_cast<size_t>(startIdx) * tDef->rowSize);
    }
    out.valid = true;
    out.packId = best[5];
    out.animBaseChunk = readU16LE(best + 6);
    // CHAR_Process 0x7f754 reads two directional effect tracks from T37.
    const auto* tracks = table(TableId::ACTIVEANIMATIONBASE);
    if (tDef->rowSize >= 10 && tracks && tracks->rowSize >= 7) {
        const uint16_t index = readU16LE(best + 8);
        if (index < tracks->rowCount) {
            const auto* row = tracks->data.data() + static_cast<size_t>(index) * tracks->rowSize;
            for (int i = 0; i < 2; ++i) {
                out.effectBase[i] = static_cast<int16_t>(readU16LE(row + 1 + 3 * i));
                out.effectFrame[i] = static_cast<int8_t>(row[3 + 3 * i]);
            }
        }
    }
    return out;
}

AnimTypeInfo GameDatabase::resolveAnimDef(uint16_t animTypeId, uint8_t actionKind, uint32_t) const {
    return resolveAnimDefForChar(animTypeId, actionKind, 0, 0, 0, 4, 0, 0);
}

AnimTypeInfo GameDatabase::animTypeInfo(uint16_t animTypeId) const {
    return resolveAnimDef(animTypeId, 0, 0);
}

int16_t GameDatabase::costumePaletteId(uint8_t slotGroup, int16_t variant, int classId, bool isNpc, uint8_t npcFlags) const {
    // 1:1 with CHAR_GetCostumePaletteID @0x74794
    if (!hasCostumePalettes_) return -1;
    if (variant < 0) return -1;
    const GameTable* tGrp = table(TableId::CHARACTERCOSTUMEGROUPBASE);
    const GameTable* tPal = table(TableId::CHARACTERCOSTUMEPALETTEBASE);
    if (!tGrp || !tPal || slotGroup >= tGrp->rowCount || tGrp->rowSize < 6 || tPal->rowSize < 2) return -1;
    const uint8_t* gr = tGrp->data.data() + static_cast<size_t>(slotGroup) * tGrp->rowSize;
    uint32_t baseOff = static_cast<uint32_t>(gr[5]);
    uint32_t palRow = baseOff + static_cast<uint32_t>(variant);
    if (palRow >= tPal->rowCount) return -1;
    int16_t palBase = readI16LE(tPal->data.data() + static_cast<size_t>(palRow) * tPal->rowSize);
    if (palBase < 0) return -1;
    if (!isNpc) return palBase;
    if ((npcFlags & 0x0Au) != 0u) return static_cast<int16_t>(palBase + (classId % 6) + 1);
    return static_cast<int16_t>(palBase + 7);
}

NpcAbilityData GameDatabase::npcAbilityData(uint16_t npcId) const {
    NpcAbilityData out;
    const GameTable* t = table(TableId::NPCABILITYBASE);
    if (!t || t->rowSize < 6) return out;
    for (uint32_t i = 0; i < t->rowCount; ++i) {
        const uint8_t* r = t->data.data() + static_cast<size_t>(i) * t->rowSize;
        if (readU16LE(r + 0) != npcId) continue;
        uint8_t type = r[2];
        uint8_t sub = r[3];
        uint16_t val = readU16LE(r + 4);
        if (type == 0) {
            out.classId = sub;
            out.level = (val > 0) ? static_cast<int>(val) : 1;
        } else if (type == 1) {
            out.hasStats = true;
            if (sub == 0) out.str = val;
            else if (sub == 1) out.dex = val;
            else if (sub == 2) out.vit = val;
            else if (sub == 3) out.intel = val;
            else if (sub == 4) out.men = val;
            else if (sub == 5) out.luk = val;
        } else if (type == 2) {
            if (sub < 8) out.equipSlots[sub] = val;
            if (sub == 0) out.headId = val;
            else if (sub == 4) out.armorId = val;
            else if (sub == 6) out.weaponId = val;
            else if (sub == 7) out.offhandId = val;
        } else if (type == 3) {
            // CHARSYSTEM_ApplyNPCInfo opens the slot even if the action isn't learned.
            out.openSkills.push_back(sub);
            if (!val) continue;
            out.skills.emplace_back(static_cast<uint16_t>(sub), static_cast<uint8_t>(std::min<uint16_t>(val, 255)));
        }
    }
    return out;
}

std::array<int16_t, 20> GameDatabase::resolveCharacterCostume(uint16_t displayInfo,
                                                              uint16_t weaponItemId,
                                                              uint16_t armorItemId,
                                                              uint16_t shieldItemId,
                                                              uint16_t headItemId) const {
    // 1:1 with CHAR_CalculateCostumePartsIndex @0x076591..0x0768b4
    std::array<int16_t, 20> out;
    out.fill(-1);
    const GameTable* tCost = table(TableId::CHARACTERCOSTUMEBASE);
    const GameTable* tGrp = table(TableId::CHARACTERCOSTUMEGROUPBASE);
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    if (!tCost || displayInfo >= tCost->rowCount || tCost->rowSize < 10) {
        out[0] = 0;
        out[1] = 0;
        out[2] = static_cast<int16_t>(displayInfo % 73);
        out[4] = static_cast<int16_t>(displayInfo % 17);
        return out;
    }

    const uint8_t* cr = tCost->data.data() + static_cast<size_t>(displayInfo) * tCost->rowSize;
    const uint8_t crFlags = cr[0];
    const int8_t faceIdx = static_cast<int8_t>(cr[1]);
    const int8_t hairIdx = static_cast<int8_t>(cr[2]);
    const int8_t altHairIdx = static_cast<int8_t>(cr[3]);
    const int16_t defArmorItem = readI16LE(cr + 4);
    const int16_t defWeaponItem = readI16LE(cr + 6);
    const int16_t defOffhandItem = readI16LE(cr + 8);
    const int16_t defaultHair = (altHairIdx != -1) ? altHairIdx : hairIdx;

    auto itemU8 = [&](uint16_t itemId, size_t off) -> uint8_t {
        if (!tItem || itemId >= tItem->rowCount || off >= tItem->rowSize) return 0u;
        return tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + off];
    };
    auto itemI8 = [&](uint16_t itemId, size_t off) -> int8_t {
        return static_cast<int8_t>(itemU8(itemId, off));
    };
    auto equipForSlot = [&](int8_t eqSlot) -> uint16_t {
        if (eqSlot == 0) return headItemId;
        if (eqSlot == 4) return armorItemId;
        if (eqSlot == 6) return weaponItemId;
        if (eqSlot == 7) return shieldItemId;
        return 0;
    };

    const uint32_t grpCount = tGrp ? std::min<uint32_t>(20u, tGrp->rowCount) : 0u;
    for (uint32_t g = 0; g < 20u; ++g) {
        int8_t eqSlot = -1;
        uint32_t mask = 0;
        if (g < grpCount && tGrp->rowSize >= 5) {
            const uint8_t* gr = tGrp->data.data() + static_cast<size_t>(g) * tGrp->rowSize;
            eqSlot = static_cast<int8_t>(gr[0]);
            mask = static_cast<uint32_t>(gr[1]) |
                   (static_cast<uint32_t>(gr[2]) << 8) |
                   (static_cast<uint32_t>(gr[3]) << 16) |
                   (static_cast<uint32_t>(gr[4]) << 24);
        }

        if (g == 0u || g == 1u) {
            const size_t varOff = (g == 1u) ? 14u : 13u;
            if ((crFlags & 0x02u) != 0u) {
                out[g] = (defArmorItem >= 0) ? itemU8(static_cast<uint16_t>(defArmorItem), varOff) : 0;
            } else if (armorItemId > 0 && itemU8(armorItemId, 2) < 32 && ((mask >> itemU8(armorItemId, 2)) & 1u) != 0u) {
                out[g] = itemU8(armorItemId, varOff);
            } else {
                out[g] = (defArmorItem >= 0) ? itemU8(static_cast<uint16_t>(defArmorItem), varOff) : 0;
            }
        } else if (g == 2u) {
            if ((crFlags & 0x01u) != 0u) {
                out[g] = defaultHair;
            } else if (headItemId > 0 && itemI8(headItemId, 16) == 1) {
                out[g] = defaultHair;
            } else if (headItemId > 0 && itemU8(headItemId, 2) < 32 && ((mask >> itemU8(headItemId, 2)) & 1u) != 0u) {
                out[g] = itemU8(headItemId, 13);
            } else {
                out[g] = defaultHair;
            }
        } else if (g == 3u) {
            if ((crFlags & 0x01u) == 0u && headItemId > 0 && itemI8(headItemId, 16) == 1) {
                out[g] = itemU8(headItemId, 13);
            } else {
                out[g] = -1;
            }
        } else if (g == 4u || g == 13u) {
            if ((crFlags & 0x01u) == 0u && headItemId > 0 && itemI8(headItemId, 16) == 2) {
                out[g] = -1;
            } else {
                out[g] = faceIdx;
            }
        } else {
            if (eqSlot < 0) {
                out[g] = -1;
                continue;
            }
            uint16_t eqItem = equipForSlot(eqSlot);
            if (eqItem > 0) {
                uint8_t cls = itemU8(eqItem, 2);
                out[g] = (cls < 32 && ((mask >> cls) & 1u) != 0u) ? static_cast<int16_t>(itemU8(eqItem, 13)) : -1;
            } else if (eqSlot == 6 && defWeaponItem >= 0) {
                uint16_t wid = static_cast<uint16_t>(defWeaponItem);
                uint8_t cls = itemU8(wid, 2);
                out[g] = (cls < 32 && ((mask >> cls) & 1u) != 0u) ? static_cast<int16_t>(itemU8(wid, 13)) : -1;
            } else if (eqSlot == 7 && defOffhandItem >= 0) {
                uint16_t oid = static_cast<uint16_t>(defOffhandItem);
                uint8_t cls = itemU8(oid, 2);
                out[g] = (cls < 32 && ((mask >> cls) & 1u) != 0u) ? static_cast<int16_t>(itemU8(oid, 13)) : -1;
            } else {
                out[g] = -1;
            }
        }
    }
    return out;
}

std::vector<MonsterDropEntry> GameDatabase::monsterDropTable(uint16_t monId) const {
    std::vector<MonsterDropEntry> out;
    const GameTable* tQ = table(TableId::QUESTDROPBASE);
    if (tQ && tQ->rowSize >= 5) {
        for (uint32_t i = 0; i < tQ->rowCount; ++i) {
            const uint8_t* r = tQ->data.data() + static_cast<size_t>(i) * tQ->rowSize;
            if (readU16LE(r + 0) == monId) {
                uint16_t itemId = readU16LE(r + 2);
                uint8_t pct = (r[4] > 0) ? r[4] : 100;
                if (itemId > 0 && !isBackpackItem(itemId)) out.push_back({itemId, pct, true});
            }
        }
    }
    const GameTable* tD = table(TableId::MONSTERDROPBASE);
    if (tD && tD->rowSize >= 5) {
        for (uint32_t i = 0; i < tD->rowCount; ++i) {
            const uint8_t* r = tD->data.data() + static_cast<size_t>(i) * tD->rowSize;
            if (readU16LE(r + 0) == monId) {
                uint16_t itemId = readU16LE(r + 2);
                uint8_t pct = (r[4] > 0) ? r[4] : 25;
                if (itemId > 0 && !isBackpackItem(itemId)) out.push_back({itemId, pct, false});
            }
        }
    }
    return out;
}

std::vector<MonsterSkillEntry> GameDatabase::monsterSkillsFor(uint16_t monId) const {
    // 1:1 CHARBOSS_ProcessAIOnCombat @ 0x08149c..0x081614:
    // MONDATABASE[monId][+0x1c] -> MONSKILLTYPEBASE[+0/+2] -> MONSKILLBASE (+0 actId, +2 delayTicks, +6 shoutTextId, +8 shoutFlag)
    std::vector<MonsterSkillEntry> out;
    const GameTable* tMon = table(TableId::MONDATABASE);
    const GameTable* tType = table(TableId::MONSKILLTYPEBASE);
    const GameTable* tSkill = table(TableId::MONSKILLBASE);
    if (!tMon || !tType || !tSkill || monId >= tMon->rowCount || tMon->rowSize < 0x1d ||
        tType->rowSize < 3 || tSkill->rowSize < 9) {
        return out;
    }
    const int8_t skillTypeId = static_cast<int8_t>(
        tMon->data[static_cast<size_t>(monId) * tMon->rowSize + 0x1c]);
    if (skillTypeId < 0 || static_cast<uint32_t>(skillTypeId) >= tType->rowCount) return out;
    const uint8_t* tr = tType->data.data() + static_cast<size_t>(skillTypeId) * tType->rowSize;
    const uint16_t startIdx = readU16LE(tr);
    const uint8_t count = tr[2];
    for (uint8_t k = 0; k < count; ++k) {
        const uint32_t rowIdx = static_cast<uint32_t>(startIdx) + k;
        if (rowIdx >= tSkill->rowCount) break;
        const uint8_t* sr = tSkill->data.data() + static_cast<size_t>(rowIdx) * tSkill->rowSize;
        if (sr[0] == 0) continue;
        MonsterSkillEntry entry;
        entry.actId = sr[0];
        entry.delayTicks = sr[2];
        entry.shoutTextId = readU16LE(sr + 6);
        entry.shoutFlag = sr[8];
        out.push_back(entry);
    }
    return out;
}

std::string GameDatabase::formulaText(uint16_t formulaIdx) const {
    const GameTable* t = table(static_cast<TableId>(9)); // Table 9: FORMULABASE (30x2B)
    if (!t || formulaIdx >= t->rowCount || t->rowSize < 2) return "";
    uint16_t tid = readU16LE(t->data.data() + static_cast<size_t>(formulaIdx) * t->rowSize);
    return textEng_.get(tid);
}

bool GameDatabase::lookupAnimAreaBox(int displayType, int animType, AreaBox& out) const {
    out = AreaBox{};
    if (animType < 0) return false;
    if (displayType == 0) {
        const GameTable* t = table(TableId::ANIMATIONAREABASE);
        if (!t || t->rowSize < 8) return false;
        for (uint32_t i = 0; i < t->rowCount; ++i) {
            const uint8_t* r = &t->data[static_cast<size_t>(i) * t->rowSize];
            if (readU16LE(r) == static_cast<uint16_t>(animType)) {
                out.left = static_cast<int8_t>(r[4]);
                out.right = static_cast<int8_t>(r[5]);
                out.top = static_cast<int8_t>(r[6]);
                out.bottom = static_cast<int8_t>(r[7]);
                return true;
            }
        }
        return false;
    }
    const GameTable* t = table(TableId::ANIMATIONTYPEBASE);
    if (!t || static_cast<uint32_t>(animType) >= t->rowCount || t->rowSize < 9) return false;
    const uint8_t* r = &t->data[static_cast<size_t>(animType) * t->rowSize];
    out.left = static_cast<int8_t>(r[5]);
    out.right = static_cast<int8_t>(r[6]);
    out.top = static_cast<int8_t>(r[7]);
    out.bottom = static_cast<int8_t>(r[8]);
    return true;
}

int GameDatabase::monsterBaseExp(uint16_t monId) const {
    // 1:1 PARTY_AddExperience @0x991ec:
    // grade == 0 -> EXPRESSBASE[12] = physDmg + maxHp / 40
    // grade >= 1 -> EXPRESSBASE[11] = physDmg + maxHp / 10
    const MonsterDataInfo ms = monsterStats(monId);
    const int div = (ms.grade >= 1) ? 10 : 40;
    return std::max(1, ms.physDmg + ms.maxHp / div);
}

void GameDatabase::rollMonsterDrops(uint16_t monId, uint8_t monLevel, uint8_t monGrade,
                                    int itemChanceBonus, std::vector<MonsterDropRoll>& out) const {
    // 1:1 CHARSYSTEM_DropItem @0x84624 using T71 DROPINFOBASE (5 independent 1-in-10000 rolls)
    static uint32_t rng = 0x13579bdfu;
    auto randomBelow = [](unsigned limit) -> int {
        if (limit == 0u) return 0;
        rng = rng * 1664525u + 1013904223u;
        return static_cast<int>((static_cast<uint64_t>(rng) * limit) >> 32);
    };
    const int chanceScale = std::max(100, 1000 + itemChanceBonus);
    const GameTable* tDropInfo = table(TableId::DROPINFOBASE);
    const GameTable* tMon = table(TableId::MONDATABASE);
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tMisc = table(TableId::DROPMISCBASE);
    uint32_t rowIdx = 0u;
    if (monId == 258u) rowIdx = 5u;
    else if (monId == 259u) rowIdx = 6u;
    else if (monId == 257u) rowIdx = 3u;
    else if (monGrade == 0u) rowIdx = 0u;
    else if (monGrade == 1u) rowIdx = 1u;
    else if (monGrade == 2u) {
        rowIdx = (tMon && monId < tMon->rowCount && tMon->rowSize > 32 &&
                  static_cast<int8_t>(tMon->data[static_cast<size_t>(monId) * tMon->rowSize + 32]) >= 0)
                     ? 8u : 2u;
    } else if (monGrade == 3u) rowIdx = 10u;
    else rowIdx = 11u;
    if (!tDropInfo || tDropInfo->rowSize < 13 || rowIdx >= tDropInfo->rowCount) return;
    const uint8_t* dr = &tDropInfo->data[static_cast<size_t>(rowIdx) * tDropInfo->rowSize];
    auto rollRate = [&](int off) -> bool {
        const int rate = readU16LE(dr + off);
        return rate > 0 && (1 + randomBelow(9999)) < (rate * chanceScale) / 1000;
    };
    const int lv = std::max<int>(1, monLevel);

    // 1) Money ground drop (EXPRESSBASE[16])
    if (rollRate(0)) {
        const std::string f16 = formulaText(16);
        int amt = f16.empty() ? 0 : (static_cast<int>(evalRpnLocal(f16, lv, 1)) * (50 + randomBelow(51))) / 100;
        if (amt <= 0) amt = std::max(1, lv * 4 + randomBelow(static_cast<unsigned>(std::max(1, lv * 3))));
        out.push_back({true, 0, 1, amt});
    }
    // 2) Random Equipment drop (ITEMSYSTEM_MakeEquip)
    if (rollRate(2) && tItem && tItem->rowSize >= 7) {
        const int rolled = (2 * lv - 20 + randomBelow(11) + randomBelow(11)) / 2;
        const int lo = std::max(1, rolled - 10);
        const int hi = std::max(lo, rolled + lv / 10);
        const int draw = randomBelow(100);
        const int group = (draw < 20) ? 0 : (draw < 75 ? 1 : 2);
        uint16_t selected = 0;
        unsigned count = 0;
        for (uint32_t i = 1; i < tItem->rowCount; ++i) {
            const uint8_t* ir = tItem->data.data() + static_cast<size_t>(i) * tItem->rowSize;
            if (ir[4] < lo || ir[4] > hi || (ir[6] & 0x10u) != 0u || (ir[5] & 0x02u) != 0u) continue;
            const uint16_t id = static_cast<uint16_t>(i);
            if (isBackpackItem(id)) continue;
            const uint8_t flags = itemClassFlags(id);
            if ((group == 0 && !(flags & 0x02u)) ||
                (group == 1 && !(flags & 0x04u)) ||
                (group == 2 && ir[2] != 23u && ir[2] != 24u)) continue;
            if (randomBelow(++count) == 0) selected = id;
            if (count == 64u) break;
        }
        if (selected != 0) out.push_back({false, selected, 1, 0});
    }
    // 3) Misc drop (T74 DROPMISCBASE grouped weighted selector)
    if (rollRate(4) && tMisc && tMisc->rowSize >= 6) {
        const uint32_t first = readU16LE(dr + 10);
        const uint32_t cnt = dr[12];
        if (first + cnt <= tMisc->rowCount) {
            int ticket = randomBelow(10001);
            bool inGroup = false, chosen = false;
            for (uint32_t i = first; i < first + cnt; ++i) {
                const uint8_t* entry = tMisc->data.data() + static_cast<size_t>(i) * tMisc->rowSize;
                if (entry[5] & 1u) inGroup = true;
                if (!chosen && lv >= entry[4]) {
                    ticket -= static_cast<int>(readU16LE(entry + 2));
                    chosen = true;
                    if (ticket < 0) {
                        const uint16_t id = readU16LE(entry);
                        if (id != 0 && !isBackpackItem(id)) {
                            out.push_back({false, id, 1, 0});
                        }
                        break;
                    }
                }
                if (entry[5] & 2u) inGroup = false;
                if (!inGroup) chosen = false;
            }
        }
    }
    // 4) Unique Equipment drop (ITEMSYSTEM_MakeUnique)
    if (rollRate(6) && tItem && tItem->rowSize >= 7) {
        uint16_t selected = 0;
        unsigned count = 0;
        for (uint32_t i = 1; i < tItem->rowCount; ++i) {
            const uint8_t* ir = tItem->data.data() + static_cast<size_t>(i) * tItem->rowSize;
            if (ir[4] > lv || (ir[6] & 0x10u) != 0u || (ir[5] & 0x08u) == 0u) continue;
            const uint16_t id = static_cast<uint16_t>(i);
            if (isBackpackItem(id)) continue;
            if (randomBelow(++count) == 0) selected = id;
        }
        if (selected != 0) out.push_back({false, selected, 1, 0});
    }
    // 5) Fixed monster drop (T73 MONSTERDROPBASE)
    if (rollRate(8)) {
        auto fixed = monsterDropTable(monId);
        for (const auto& fd : fixed) {
            if (fd.isQuestDrop) continue;
            if (randomBelow(10000) < static_cast<int>(fd.chancePct) * 100) {
                out.push_back({false, fd.itemId, 1, 0});
            }
        }
    }
}

int GameDatabase::itemAbilityLevel(uint16_t itemId) const {
    // 1:1 ITEMSYSTEM_GetAbilityLevel @0x8db6c
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 6) return 1;
    const uint8_t* r = &t->data[static_cast<size_t>(itemId) * t->rowSize];
    int lv = static_cast<int>(r[4]);
    if ((r[5] & 0x04u) != 0u) lv += 10;
    else if ((r[5] & 0x08u) != 0u) lv += 5;
    return std::max(1, lv);
}

int GameDatabase::itemGradeScale(int baseVal, uint8_t grade) const {
    // 1:1 ITEMSYSTEM_GetGradeValue @0x8ded8
    if (baseVal <= 0) return baseVal;
    const GameTable* tGrade = table(TableId::ITEMGRADEBASE);
    if (!tGrade || tGrade->rowCount == 0 || tGrade->rowSize < 3) return baseVal;
    const uint8_t g = (grade < tGrade->rowCount) ? grade : static_cast<uint8_t>(tGrade->rowCount - 1);
    const int pct = static_cast<int>(static_cast<int8_t>(tGrade->data[static_cast<size_t>(g) * tGrade->rowSize + 2]));
    int delta = (baseVal * pct) / 100;
    const int minStep = static_cast<int>(g) - 2;
    if ((delta > minStep && delta < 0) || (delta < minStep && delta >= 0)) {
        delta = minStep;
    }
    return baseVal + delta;
}

int GameDatabase::itemEnchantScale(int baseVal, uint8_t enchantLevel) const {
    // 1:1 ITEMSYSTEM_GetEnchantValue @0x8df20
    if (baseVal <= 0 || enchantLevel == 0) return baseVal;
    const int rate = static_cast<int>(constBaseValue(8, 5));
    int v = baseVal;
    for (uint8_t i = 0; i < enchantLevel; ++i) {
        v = (v * (100 + rate)) / 100;
    }
    const int gain = std::max(v - baseVal, static_cast<int>(enchantLevel));
    return baseVal + gain;
}

bool GameDatabase::isShieldItem(uint16_t itemId) const {
    if (itemId == 0) return false;
    return (itemClassFlags(itemId) & 0x40u) != 0u;
}

bool GameDatabase::isDoubleAttackReady(int classId, uint16_t offhandItemId) const {
    // 1:1 CHAR_IsDoubleAttackOn @0x743f4: only class 0 (Black Knight) or 2 (Shadow Hunter) with offhand weapon
    if ((classId != 0 && classId != 2) || offhandItemId == 0) return false;
    return (itemClassFlags(offhandItemId) & 0x02u) != 0u;
}

int GameDatabase::itemWeaponDamage(uint16_t itemId, uint8_t grade, uint8_t enchantLevel,
                                   int* outMinDmg, int* outHitMod,
                                   int* outCritBonus, int* outDualBonus) const {
    if (outMinDmg) *outMinDmg = 0;
    if (outHitMod) *outHitMod = 0;
    if (outCritBonus) *outCritBonus = 0;
    if (outDualBonus) *outDualBonus = 0;
    if (itemId == 0 || (itemClassFlags(itemId) & 0x02u) == 0u) return 0;
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tWeap = table(TableId::ITEMWEAPONBASE);
    if (!tItem || !tWeap || itemId >= tItem->rowCount || tItem->rowSize < 16 || tWeap->rowSize < 13) return 0;
    const uint8_t* ir = &tItem->data[static_cast<size_t>(itemId) * tItem->rowSize];
    const int8_t wIdx = static_cast<int8_t>(ir[15]);
    if (wIdx < 0 || static_cast<uint32_t>(wIdx) >= tWeap->rowCount) return 0;
    const uint8_t* wr = &tWeap->data[static_cast<size_t>(wIdx) * tWeap->rowSize];
    const std::string& expr = textEng_.get(readU16LE(wr + 5));
    int val = expr.empty() ? (8 + itemAbilityLevel(itemId) * 3)
                           : static_cast<int>(evalRpnLocal(expr, itemAbilityLevel(itemId)));
    val = itemGradeScale(val, grade);
    val = itemEnchantScale(val, enchantLevel);
    const int maxDmg = std::max(1, val);
    if (outMinDmg) *outMinDmg = std::max(1, (maxDmg * static_cast<int>(wr[12])) / 100);
    if (outHitMod) *outHitMod = static_cast<int>(static_cast<int8_t>(wr[3]));
    if (outCritBonus) *outCritBonus = static_cast<int>(wr[4]);
    if (outDualBonus) *outDualBonus = static_cast<int>(readU16LE(wr + 10));
    return maxDmg;
}

int GameDatabase::itemArmorDefense(uint16_t itemId, uint8_t grade, uint8_t enchantLevel,
                                   int* outMagDef, int* outEvadeMod) const {
    if (outMagDef) *outMagDef = 0;
    if (outEvadeMod) *outEvadeMod = 0;
    if (itemId == 0 || (itemClassFlags(itemId) & 0x04u) == 0u) return 0;
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    const GameTable* tDef = table(TableId::ITEMDEFENSEBASE);
    if (!tItem || !tDef || itemId >= tItem->rowCount || tItem->rowSize < 16 || tDef->rowSize < 7) return 0;
    const uint8_t* ir = &tItem->data[static_cast<size_t>(itemId) * tItem->rowSize];
    const int8_t dIdx = static_cast<int8_t>(ir[15]);
    if (dIdx < 0 || static_cast<uint32_t>(dIdx) >= tDef->rowCount) return 0;
    const uint8_t* dr = &tDef->data[static_cast<size_t>(dIdx) * tDef->rowSize];
    const int aLv = itemAbilityLevel(itemId);
    int defVal = 0;
    const std::string& defExpr = textEng_.get(readU16LE(dr + 2));
    if (!defExpr.empty()) {
        defVal = static_cast<int>(evalRpnLocal(defExpr, aLv));
        defVal = itemGradeScale(defVal, grade);
        defVal = itemEnchantScale(defVal, enchantLevel);
    }
    if (outMagDef) {
        const std::string& mdefExpr = textEng_.get(readU16LE(dr + 4));
        if (!mdefExpr.empty()) {
            int md = static_cast<int>(evalRpnLocal(mdefExpr, aLv));
            md = itemGradeScale(md, grade);
            md = itemEnchantScale(md, enchantLevel);
            *outMagDef = std::max(0, md);
        }
    }
    if (outEvadeMod) *outEvadeMod = static_cast<int>(static_cast<int8_t>(dr[6]));
    return std::max(0, defVal);
}

GameDatabase::ItemOptionMeta GameDatabase::itemOptionMeta(uint8_t optType) const {
    ItemOptionMeta out{};
    const GameTable* t = table(TableId::ITEMOPTINFOBASE);
    if (!t || optType >= t->rowCount || t->rowSize < 4) return out;
    const uint8_t* r = &t->data[static_cast<size_t>(optType) * t->rowSize];
    out.kind = static_cast<int8_t>(r[2]);
    out.targetId = static_cast<int8_t>(r[3]);
    return out;
}

int GameDatabase::itemStaticOptions(uint16_t itemId, std::array<ItemStaticOpt, 8>& out) const {
    auto it = itemStaticOptsByItem_.find(itemId);
    if (it == itemStaticOptsByItem_.end()) return 0;
    const auto& vec = it->second;
    const int count = std::min<int>(static_cast<int>(vec.size()), static_cast<int>(out.size()));
    for (int i = 0; i < count; ++i) {
        out[static_cast<size_t>(i)] = vec[static_cast<size_t>(i)];
    }
    return count;
}

int GameDatabase::itemBasePower(uint16_t itemId, int& outDef, int& outMagDef) const {
    outDef = 0;
    outMagDef = 0;
    if (itemId == 0) return 0;
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 6) return 0;
    const uint8_t* r = t->data.data() + static_cast<size_t>(itemId) * t->rowSize;
    int lv = std::max<int>(1, r[4]); // Real equip level at +4 (CHAR_CanEquipItem @0x07b6e0)
    int slot = itemEquipSlot(itemId);
    if (slot == 6) {
        int wd = itemWeaponDamage(itemId, 2, 0);
        return (wd > 0) ? wd : (8 + lv * 3);
    }
    if (slot >= 0 && slot < 8) {
        int md = 0;
        int ad = itemArmorDefense(itemId, 2, 0, &md);
        if (ad > 0 || md > 0) {
            outDef = ad;
            outMagDef = md;
            return 0;
        }
        outDef = 4 + lv * 2;
        outMagDef = 2 + lv;
    }
    return 0;
}

uint8_t GameDatabase::itemClassId(uint16_t itemId) const {
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 3) return 0;
    return t->data[static_cast<size_t>(itemId) * t->rowSize + 2];
}

uint8_t GameDatabase::itemClassFlags(uint16_t itemId) const {
    const uint8_t clsId = itemClassId(itemId);
    const GameTable* tCls = table(TableId::ITEMCLASSBASE);
    if (!tCls || clsId >= tCls->rowCount || tCls->rowSize < 3) return 0;
    return tCls->data[static_cast<size_t>(clsId) * tCls->rowSize + 2];
}

uint8_t GameDatabase::itemFlags(uint16_t itemId) const {
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 7) return 0;
    return t->data[static_cast<size_t>(itemId) * t->rowSize + 6];
}

int16_t GameDatabase::constBaseValue(uint16_t idx, int16_t fallback) const {
    const GameTable* t = table(TableId::CONSTBASE);
    if (!t || idx >= t->rowCount || t->rowSize < 2) return fallback;
    return readI16LE(t->data.data() + static_cast<size_t>(idx) * t->rowSize);
}

int GameDatabase::itemBasePrice(uint16_t itemId, uint8_t optionCount, uint8_t enchantLevel, uint8_t grade) const {
    // 1:1 ITEM_GetPrice @ 0x08e258
    if (itemId == 0) return 0;
    const GameTable* t = table(TableId::ITEMDATABASE);
    if (!t || itemId >= t->rowCount || t->rowSize < 13) return 0;
    const uint8_t clsFlags = itemClassFlags(itemId);
    if ((clsFlags & 0x01u) != 0u) {
        const int aLv = itemAbilityLevel(itemId);
        int v = aLv;
        int mult = 1;
        if ((clsFlags & 0x02u) != 0u) {
            v = itemWeaponDamage(itemId, grade, enchantLevel);
            mult = 10;
        } else if ((clsFlags & 0x04u) != 0u) {
            v = itemArmorDefense(itemId, grade, enchantLevel);
            mult = 1;
        }
        return std::max(1, (v * aLv * mult * (10 + static_cast<int>(optionCount))) / 10);
    }
    const uint8_t* r = t->data.data() + static_cast<size_t>(itemId) * t->rowSize;
    const uint32_t rawPrice = static_cast<uint32_t>(r[9]) |
                              (static_cast<uint32_t>(r[10]) << 8) |
                              (static_cast<uint32_t>(r[11]) << 16) |
                              (static_cast<uint32_t>(r[12]) << 24);
    return static_cast<int>(rawPrice > 10000000u ? 0u : rawPrice);
}

int GameDatabase::itemBuyPrice(uint16_t itemId, bool isStallNpc, uint8_t optionCount, uint8_t enchantLevel, uint8_t grade) const {
    // 1:1 ITEM_GetBuyPrice @ 0x08e398: stall NPC is 2.5x ((base * 25) / 10)
    const int base = itemBasePrice(itemId, optionCount, enchantLevel, grade);
    if (base <= 0) return 0;
    return isStallNpc ? ((base * 25) / 10) : base;
}

int GameDatabase::itemSellPrice(uint16_t itemId, uint8_t optionCount, uint8_t enchantLevel, uint8_t grade) const {
    // 1:1 ITEM_GetSellPrice @ 0x08e388: (ITEM_GetPrice * 4) / 17 (~23.53%)
    const int base = itemBasePrice(itemId, optionCount, enchantLevel, grade);
    if (base <= 0) return 0;
    return (base * 4) / 17;
}

bool GameDatabase::isItemSellable(uint16_t itemId) const {
    if (itemId == 0) return false;
    // Bit 0x40 in ITEMDATABASE[+6] marks unsellable/non-deal items (DEALSYSTEM_MakeSale @ 0x085abe)
    return (itemFlags(itemId) & 0x40u) == 0u;
}

std::vector<uint16_t> GameDatabase::dealItemsForNpc(uint16_t npcId, int heroLevel, int mapLevel, uint32_t* rngSeed) const {
    // 1:1 DEALSYSTEM_MakeSaleList @ 0x085d60 & DEALSYSTEM_MakeSale @ 0x085a08
    std::vector<uint16_t> out;
    const GameTable* tDeal = table(TableId::DEALINFOBASE);
    const GameTable* tItem = table(TableId::ITEMDATABASE);
    if (!tDeal || !tItem || tDeal->rowSize < 8 || tItem->rowSize < 7) return out;

    uint32_t localSeed = static_cast<uint32_t>(npcId) * 2654435761u ^ static_cast<uint32_t>(std::max(1, heroLevel));
    uint32_t& rng = rngSeed ? *rngSeed : localSeed;
    auto randomBelow = [&](unsigned limit) -> int {
        if (limit == 0u) return 0;
        rng = rng * 1664525u + 1013904223u;
        return static_cast<int>((static_cast<uint64_t>(rng) * limit) >> 32);
    };
    auto pushUnique = [&](uint16_t id) {
        if (id == 0 || isBackpackItem(id) || out.size() >= 50u) return;
        for (uint16_t existing : out) {
            if (existing == id) return;
        }
        out.push_back(id);
    };

    constexpr size_t kMaxSaleSlots = 50u;
    for (uint32_t i = 0; i < tDeal->rowCount && out.size() < kMaxSaleSlots; ++i) {
        const uint8_t* r = tDeal->data.data() + static_cast<size_t>(i) * tDeal->rowSize;
        if (readU16LE(r) != npcId) continue;
        const uint8_t cat = r[2];
        const uint8_t mode = r[3];
        const uint16_t arg0 = readU16LE(r + 4);
        const uint16_t arg1 = readU16LE(r + 6);
        if (mode == 0) {
            if (arg0 > 0 && arg0 < tItem->rowCount && !isBackpackItem(arg0)) out.push_back(arg0);
        } else if (mode == 1) {
            for (uint32_t id = 1; id < tItem->rowCount && out.size() < kMaxSaleSlots; ++id) {
                const uint8_t* ir = tItem->data.data() + static_cast<size_t>(id) * tItem->rowSize;
                if ((ir[6] & 0x40u) != 0u) continue;
                if (ir[4] < arg0 || ir[4] > arg1) continue;
                const uint16_t itemId = static_cast<uint16_t>(id);
                if (isBackpackItem(itemId)) continue;
                const uint8_t cf = itemClassFlags(itemId);
                bool match = false;
                if (cat == 1) match = (cf & 0x02u) != 0u;
                else if (cat == 2) match = (cf & 0x04u) != 0u;
                else if (cat == 3) match = (cf & 0x01u) != 0u && (cf & 0x06u) == 0u;
                else match = (cf & 0x06u) != 0u;
                if (match) out.push_back(itemId);
            }
        } else if (mode == 3 || mode == 5) {
            const int baseLv = (mode == 3) ? mapLevel : heroLevel;
            const int targetLv = std::max(1, baseLv + static_cast<int>(static_cast<int16_t>(arg0)));
            const int lo = std::max(1, targetLv - 10);
            const int hi = std::max(lo, targetLv + targetLv / 10);
            for (uint16_t slot = 0; slot < arg1 && out.size() < kMaxSaleSlots; ++slot) {
                const int draw = randomBelow(100);
                const int group = (draw < 20) ? 0 : (draw < 75 ? 1 : 2);
                uint16_t selected = 0;
                unsigned count = 0;
                for (uint32_t id = 1; id < tItem->rowCount; ++id) {
                    const uint8_t* ir = tItem->data.data() + static_cast<size_t>(id) * tItem->rowSize;
                    if (ir[4] < lo || ir[4] > hi || (ir[6] & 0x40u) != 0u ||
                        (ir[6] & 0x10u) != 0u || (ir[5] & 0x02u) != 0u) continue;
                    const uint16_t itemId = static_cast<uint16_t>(id);
                    if (isBackpackItem(itemId)) continue;
                    const uint8_t cf = itemClassFlags(itemId);
                    if ((group == 0 && !(cf & 0x02u)) ||
                        (group == 1 && !(cf & 0x04u)) ||
                        (group == 2 && ir[2] != 23u && ir[2] != 24u)) continue;
                    if (randomBelow(++count) == 0) selected = itemId;
                    if (count == 64u) break;
                }
                pushUnique(selected);
            }
        } else if (mode == 4) {
            const GameTable* tDropInfo = table(TableId::DROPINFOBASE);
            const GameTable* tMisc = table(TableId::DROPMISCBASE);
            if (!tDropInfo || tDropInfo->rowCount <= 7u || tDropInfo->rowSize < 13 ||
                !tMisc || tMisc->rowSize < 6) continue;
            const uint8_t* dr = tDropInfo->data.data() + 7u * tDropInfo->rowSize;
            const uint32_t first = readU16LE(dr + 10);
            const uint32_t cnt = dr[12];
            if (first + cnt > tMisc->rowCount) continue;
            const int targetLv = std::max(1, mapLevel + static_cast<int>(static_cast<int16_t>(arg0)));
            for (uint16_t slot = 0; slot < arg1 && out.size() < kMaxSaleSlots; ++slot) {
                int ticket = randomBelow(10001);
                bool inGroup = false, chosen = false;
                for (uint32_t m = first; m < first + cnt; ++m) {
                    const uint8_t* entry = tMisc->data.data() + static_cast<size_t>(m) * tMisc->rowSize;
                    if (entry[5] & 1u) inGroup = true;
                    if (!chosen && targetLv >= entry[4]) {
                        ticket -= static_cast<int>(readU16LE(entry + 2));
                        chosen = true;
                        if (ticket < 0) {
                            const uint16_t itemId = readU16LE(entry);
                            if (itemId > 0 && itemId < tItem->rowCount &&
                                (tItem->data[static_cast<size_t>(itemId) * tItem->rowSize + 6] & 0x40u) == 0u) {
                                pushUnique(itemId);
                            }
                            break;
                        }
                    }
                    if (entry[5] & 2u) inGroup = false;
                    if (!inGroup) chosen = false;
                }
            }
        }
    }
    return out;
}

std::vector<uint8_t> GameDatabase::npcFuncIds(uint16_t npcId) const {
    // 1:1 NPCSYSTEM_MakeFunctionList @ 0x098ac2: NPCFUNCLINKBASE (Table 48: u16[+0] npcId, u8[+2] funcId)
    std::vector<uint8_t> out;
    const GameTable* tLink = table(TableId::NPCFUNCLINKBASE);
    if (!tLink || tLink->rowSize < 3) return out;
    for (uint32_t i = 0; i < tLink->rowCount; ++i) {
        const uint8_t* r = tLink->data.data() + static_cast<size_t>(i) * tLink->rowSize;
        if (readU16LE(r) == npcId) out.push_back(r[2]);
    }
    return out;
}

uint8_t GameDatabase::npcFuncType(uint8_t funcId) const {
    const GameTable* tFunc = table(TableId::NPCFUNCBASE);
    if (!tFunc || funcId >= tFunc->rowCount || tFunc->rowSize < 3) return 255;
    return tFunc->data[static_cast<size_t>(funcId) * tFunc->rowSize + 2];
}

std::string GameDatabase::npcFuncLabel(uint8_t funcId) const {
    const GameTable* tFunc = table(TableId::NPCFUNCBASE);
    if (!tFunc || funcId >= tFunc->rowCount || tFunc->rowSize < 3) return {};
    const uint16_t textId = readU16LE(tFunc->data.data() + static_cast<size_t>(funcId) * tFunc->rowSize);
    return textString(textId);
}

bool GameDatabase::isShopNpc(uint16_t npcId) const {
    const GameTable* tDeal = table(TableId::DEALINFOBASE);
    if (!tDeal || tDeal->rowSize < 8) return false;
    for (uint32_t i = 0; i < tDeal->rowCount; ++i) {
        const uint8_t* r = tDeal->data.data() + static_cast<size_t>(i) * tDeal->rowSize;
        if (readU16LE(r) == npcId) return true;
    }
    return false;
}

bool GameDatabase::isMixtureNpc(uint16_t npcId) const {
    const auto funcs = npcFuncIds(npcId);
    for (uint8_t fid : funcs) {
        if (fid == 32) return true;
        const std::string lbl = npcFuncLabel(fid);
        if (lbl.find("Fusion") != std::string::npos ||
            lbl.find("Mix") != std::string::npos ||
            lbl.find("Craft") != std::string::npos ||
            lbl.find("Combin") != std::string::npos ||
            lbl.find("Alchem") != std::string::npos ||
            lbl.find("Forg") != std::string::npos) {
            return true;
        }
    }
    const std::string& nm = npcName(npcId);
    if (nm.empty()) return false;
    return nm.find("Fusion") != std::string::npos ||
           nm.find("Mixture") != std::string::npos ||
           nm.find("Blacksmith") != std::string::npos ||
           nm.find("Alchemy") != std::string::npos;
}

bool GameDatabase::isInnNpc(uint16_t npcId) const {
    const auto funcs = npcFuncIds(npcId);
    for (uint8_t fid : funcs) {
        if (fid == 0u) return true; // NPCFUNCBASE[0] == "Break Time" (Inn/Rest)
        const std::string lbl = npcFuncLabel(fid);
        if (lbl.find("Rest") != std::string::npos ||
            lbl.find("Inn") != std::string::npos ||
            lbl.find("Repos") != std::string::npos ||
            lbl.find("Auberge") != std::string::npos) {
            return true;
        }
    }
    const std::string& nm = npcName(npcId);
    return nm.find("Inn") != std::string::npos ||
           nm.find("Auberge") != std::string::npos;
}

bool GameDatabase::isStorageNpc(uint16_t npcId) const {
    const auto funcs = npcFuncIds(npcId);
    for (uint8_t fid : funcs) {
        const std::string lbl = npcFuncLabel(fid);
        if (lbl.find("Bank") != std::string::npos ||
            lbl.find("Storage") != std::string::npos ||
            lbl.find("Warehouse") != std::string::npos ||
            lbl.find("Vault") != std::string::npos ||
            lbl.find("Banque") != std::string::npos ||
            lbl.find("Coffre") != std::string::npos) {
            return true;
        }
    }
    const std::string& nm = npcName(npcId);
    return nm.find("Storage") != std::string::npos ||
           nm.find("Bank") != std::string::npos ||
           nm.find("Warehouse") != std::string::npos ||
           nm.find("Banque") != std::string::npos;
}

size_t GameDatabase::mixtureRecipeCount() const {
    const GameTable* t = table(TableId::MIXTUREBASE);
    return t ? t->rowCount : 0u;
}

MixtureRecipeInfo GameDatabase::mixtureRecipe(uint16_t idx) const {
    // 1:1 MIXSYSTEM_MakeItem @ 0x095c70, GetStuffItem @ 0x095ae4, GetStuffCount @ 0x095b68
    MixtureRecipeInfo info;
    const GameTable* t = table(TableId::MIXTUREBASE);
    if (!t || idx >= t->rowCount || t->rowSize < 25) return info;
    const uint8_t* r = t->data.data() + static_cast<size_t>(idx) * t->rowSize;
    info.recipeId = idx;
    info.resultItemId = readU16LE(r + 0x04);
    static constexpr size_t kItemOff[5] = {0x0a, 0x0d, 0x10, 0x13, 0x16};
    static constexpr size_t kCountOff[5] = {0x0c, 0x0f, 0x12, 0x15, 0x18};
    for (int s = 0; s < 5; ++s) {
        info.ingredients[static_cast<size_t>(s)].itemId = readI16LE(r + kItemOff[s]);
        info.ingredients[static_cast<size_t>(s)].count = r[kCountOff[s]];
    }
    info.isSpecial = (info.ingredients[4].itemId >= 0);
    return info;
}

bool GameDatabase::isMercenarySoulItem(uint16_t itemId) const {
    // 1:1 ITEMSYSTEM_IsMercenarySeal @ 0x08ed10: 30, 31, 857 (0x359), 980..985 (0x3d4..0x3d9)
    return itemId == 30u || itemId == 31u || itemId == 857u ||
           (itemId >= 980u && itemId <= 985u);
}

bool GameDatabase::isBlessedMercenarySeal(uint16_t itemId) const {
    // 1:1 ITEMSYSTEM_IsBlessedMercenarySeal @ 0x08fbc4: 857 (0x359), 980..985 (0x3d4..0x3d9)
    return itemId == 857u || (itemId >= 980u && itemId <= 985u);
}

bool GameDatabase::isRecipeBookItem(uint16_t itemId) const {
    // 1:1 ITEMSYSTEM_IsRecipeBook @ 0x08ed38
    return itemId == 32u;
}

bool GameDatabase::isSkillBookItem(uint16_t itemId) const {
    // 1:1 ITEMSYSTEM_IsSkillBook @ 0x08ed70
    return itemId == 366u;
}

size_t GameDatabase::worldMapNodeCount() const {
    const GameTable* t = table(TableId::WORLDMAPBASE);
    return t ? t->rowCount : 0u;
}

WorldMapNodeInfo GameDatabase::worldMapNode(uint8_t nodeId) const {
    // 1:1 WORLDMAP_GetNextFocusID @ 0x066b34: r[0]=targetMapId, r[1..4]=i8 neighbors[U,D,L,R], u16(r+5)=x, u16(r+7)=y
    WorldMapNodeInfo info;
    const GameTable* t = table(TableId::WORLDMAPBASE);
    if (!t || nodeId >= t->rowCount || t->rowSize < 9) return info;
    const uint8_t* r = t->data.data() + static_cast<size_t>(nodeId) * t->rowSize;
    info.nodeId = nodeId;
    info.targetMapId = static_cast<int16_t>(r[0]);
    for (int d = 0; d < 4; ++d) {
        info.neighbors[static_cast<size_t>(d)] = static_cast<int8_t>(r[1 + d]);
    }
    info.x = static_cast<int16_t>(readU16LE(r + 5));
    info.y = static_cast<int16_t>(readU16LE(r + 7));
    if (info.targetMapId >= 0 && static_cast<size_t>(info.targetMapId) < mapInfos_.size()) {
        info.name = mapInfos_[static_cast<size_t>(info.targetMapId)].name;
    }
    return info;
}

int GameDatabase::worldMapNodeForMap(int mapId) const {
    if (mapId < 0 || static_cast<size_t>(mapId) >= mapInfos_.size()) return 0;
    const uint8_t wn = mapInfos_[static_cast<size_t>(mapId)].worldNodeId;
    return (wn != 255 && wn < worldMapNodeCount()) ? static_cast<int>(wn) : 0;
}

int GameDatabase::worldMapNextNode(int nodeId, int dir0to3) const {
    if (nodeId < 0 || static_cast<size_t>(nodeId) >= worldMapNodeCount() || dir0to3 < 0 || dir0to3 > 3) {
        return nodeId;
    }
    const WorldMapNodeInfo n = worldMapNode(static_cast<uint8_t>(nodeId));
    const int8_t next = n.neighbors[static_cast<size_t>(dir0to3)];
    return (next >= 0 && static_cast<size_t>(next) < worldMapNodeCount()) ? static_cast<int>(next) : nodeId;
}

bool GameDatabase::isSpecialNpc(uint16_t npcId) const {
    // 1:1 CHAR_IsSpecialNPC @0x7b62c: NPCINFOBASE[+2] & 0x04
    const GameTable* tNpc = table(TableId::NPCINFOBASE);
    if (!tNpc || npcId >= tNpc->rowCount || tNpc->rowSize < 3) return false;
    return (tNpc->data[static_cast<size_t>(npcId) * tNpc->rowSize + 2] & 0x04u) != 0u;
}

bool GameDatabase::isStoryCompanionNpc(uint16_t npcId) const {
    const GameTable* tNpc = table(TableId::NPCINFOBASE);
    if (!tNpc || npcId >= tNpc->rowCount || tNpc->rowSize < 3) return false;
    return (tNpc->data[static_cast<size_t>(npcId) * tNpc->rowSize + 2] & 0x02u) != 0u;
}

bool GameDatabase::portalStoneLanding(int mapId, int& outTx, int& outTy) const {
    const GameTable* tPortal = table(TableId::PORTALINFOBASE);
    if (!tPortal || tPortal->rowSize < 3) return false;
    for (uint32_t i = 0; i < tPortal->rowCount; ++i) {
        const uint8_t* r = tPortal->data.data() + static_cast<size_t>(i) * tPortal->rowSize;
        if (r[0] == mapId) {
            outTx = static_cast<int>(r[1]);
            outTy = static_cast<int>(r[2]);
            return true;
        }
    }
    return false;
}

std::vector<uint16_t> GameDatabase::randomBossCandidates(int maxTier) const {
    // 1:1 CHARSYSTEM_ProduceRandomBoss @0x84db0: (r[27] & 0x40) && int8(r[32]) >= 0 && int8(r[32]) <= tier
    std::vector<uint16_t> out;
    const GameTable* tMon = table(TableId::MONDATABASE);
    if (!tMon || tMon->rowSize < 33) return out;
    for (uint32_t id = 0; id < tMon->rowCount; ++id) {
        const uint8_t* r = tMon->data.data() + static_cast<size_t>(id) * tMon->rowSize;
        const int8_t tier = static_cast<int8_t>(r[32]);
        if ((r[27] & 0x40u) != 0u && tier >= 0 && tier <= maxTier) {
            out.push_back(static_cast<uint16_t>(id));
        }
    }
    if (out.empty()) {
        for (uint32_t id = 0; id < tMon->rowCount; ++id) {
            const uint8_t* r = tMon->data.data() + static_cast<size_t>(id) * tMon->rowSize;
            if ((r[27] & 0x40u) != 0u && static_cast<int8_t>(r[32]) >= 0) {
                out.push_back(static_cast<uint16_t>(id));
            }
        }
    }
    return out;
}

} // namespace inotia3
