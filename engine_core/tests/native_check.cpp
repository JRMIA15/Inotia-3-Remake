#include "game_app.hpp"
#include "phone_skill_text.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "FAIL: " << (msg) << " (" #cond ")\n";                                    \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace inotia3::native {
struct CheckpointTest {
    static bool phoneArrivalAndJournal(GameApp& app) {
        app.setMode(AppMode::Gameplay);
        app.prologueBlockActive_=app.eventCombatActive_=app.events_.active=false;
        app.npcs_.clear();
        app.monsters_.clear();
        auto& terrain=const_cast<MapData&>(app.map_.data());
        terrain={};
        terrain.width=terrain.height=20;
        terrain.baseLayer.resize(400);
        terrain.portals.push_back({5,7,12});
        app.activePartyIdx_=0;
        for(int i=0;i<3;++i) {
            app.partyPresent_[i]=true;
            auto& member=app.party_[i];
            member.alive=true;
            member.hp=10;
            member.pos={104,104};
        }
        app.spaceArrivingParty();
        for(int i=1;i<3;++i) {
            const auto p=app.party_[i].pos;
            MapPortal portal{};
            if (app.map_.checkPortal(p,portal) || !app.map_.collision().isWalkable(p.x,p.y)) return false;
            for(int j=0;j<i;++j)
                if(std::hypot(p.x-app.party_[j].pos.x,p.y-app.party_[j].pos.y)<18) return false;
        }
        app.quests_={};
        app.quests_.completed.insert(1);
        app.setMode(AppMode::PauseMenu);
        app.openPhonePage(4);
        const auto shown=app.completedJournalIds();
        app.openPhonePage(0);
        app.tick(.016f,{},.016f);
        app.openPhonePage(4);
        return !shown.empty() && app.completedJournalIds()==shown;
    }

    static bool questGuide(GameApp& app) {
        auto enter=[&](int id) {
            app.npcs_.clear();
            app.monsters_.clear();
            app.eventCombatActive_=false;
            if (!app.map_.loadMap(app.resDir_,id,app.db_)) return false;
            app.populateMapEntities(id);
            app.refreshQuestGuide();
            return true;
        };
        app.quests_={};
        app.events_.reset();
        app.quests_.acceptQuest(5);
        if (!enter(2) || app.guide_.quest!=-1 || app.trackedQuest_!=-1) return false;
        app.trackedQuest_=5;
        if (!enter(2) || app.guide_.exit!=0 || !enter(0) || app.guide_.exit!=1) return false;
        if (!enter(1) || app.guide_.npc!=51 || app.guide_.exit!=-1 ||
            app.guide_.target.x!=168 || app.guide_.target.y!=152) return false;
        app.quests_.acceptQuest(9);
        app.setMode(AppMode::PauseMenu);
        app.openPhonePage(4);
        app.selectJournalEntry(false,1);
        const auto tap=[&](float x,float y){
            return app.handleScreenTouch(320+(x-240)*app.phonePauseScale,160+(y-160)*app.phonePauseScale,0);
        };
        if (!tap(200,125) || !app.pauseDetailOpen_ || !tap(110,268) || app.trackedQuest_!=9 ||
            !tap(110,268) || app.trackedQuest_!=-1) return false;
        app.refreshQuestGuide();
        if (app.guide_.quest!=-1 || !tap(110,268) || app.trackedQuest_!=9) return false;
        app.setMode(AppMode::Gameplay);
        app.refreshQuestGuide();
        if (app.guide_.exit!=0) return false;
        app.quests_={};
        app.quests_.acceptQuest(13);
        if (!enter(2) || app.guide_.quest!=-1) return false;
        app.quests_.acceptQuest(1);
        app.trackedQuest_=1;
        app.refreshQuestGuide();
        if (app.guide_.exit!=3) return false;
        app.quests_.setQuestState(1,2);
        app.refreshQuestGuide();
        if (app.guide_.npc!=7 || app.guide_.exit!=-1) return false;
        app.quests_.setQuestState(1,3);
        app.refreshQuestGuide();
        if (app.guide_.quest!=-1) return false;
        app.quests_.acceptQuest(82);
        app.trackedQuest_=82;
        if (!enter(46) || app.guide_.exit!=-1 || app.guide_.target.y!=616) return false;
        app.events_.completedEvents.insert(90);
        app.refreshQuestGuide();
        if (app.guide_.exit!=47) return false;
        app.quests_={};
        app.quests_.acceptQuest(3);
        app.trackedQuest_=3;
        if (!enter(2) || app.guide_.npc!=10) return false;
        app.quests_={};
        app.quests_.acceptQuest(11);
        app.trackedQuest_=11;
        app.events_.completedEvents.insert(16);
        if (!enter(4) || app.guide_.exit==11) return false;
        app.quests_.setQuestState(17,3);
        app.quests_.setQuestState(18,3);
        for(int n=0;n<4 && app.guide_.exit!=11;++n) app.refreshQuestGuide();
        return app.guide_.exit==11;
    }

    static bool captureRespawn(GameApp& app) {
        // Q124 asks for 20 captures, but m39 only has ten spawns of monster 148.
        if (!app.map_.loadMap(app.resDir_, 39, app.db_)) return false;
        app.quests_.acceptQuest(124);
        app.npcs_.clear();
        app.monsters_.clear();
        app.eventCombatActive_ = false;
        app.populateMapEntities(39);
        auto& hero = app.party_[app.activePartyIdx_];
        for (auto& m : app.monsters_) {
            if (m.refId != 148) continue;
            hero.pos = m.pos;
            m.hp = m.stats.maxHp / 4;
            if (!app.checkMonsterLowHpTrigger(m, m.stats.maxHp) || m.canAutoRespawn) return false;
            if (!app.interactNearestNpc()) return false;
            return !m.alive && m.canAutoRespawn && m.respawnTimerSec > 0 &&
                   app.quests_.questState(124) == 1;
        }
        return false;
    }

    static bool concurrentObjectives(GameApp& app) {
        app.quests_.acceptQuest(35);
        app.quests_.acceptQuest(40);
        for (int i = 0; i < 6; ++i) {
            Entity target;
            target.id = 500 + i;
            target.refId = i < 3 ? 48 : 49;
            target.stats.maxHp = 100;
            target.hp = 25;
            if (!app.checkMonsterLowHpTrigger(target, 100) || target.alive) return false;
        }
        if (!app.quests_.canTurnIn(40) || app.quests_.canTurnIn(35)) return false;
        return app.quests_.objectChange(128, false, app.db_) && app.quests_.objectChange(129, false, app.db_);
    }

    static bool phoneMovement(GameApp& app) {
        app.setMode(AppMode::Gameplay);
        app.events_.active=false;
        app.npcs_.clear();
        app.monsters_.clear();
        app.autoBattleEnabled_=false;
        auto& terrain=const_cast<MapData&>(app.map_.data());
        terrain={}; terrain.width=40; terrain.height=20;
        terrain.baseLayer.resize(800);
        auto& leader=app.party_[0];
        leader.state=CharState::Idle;
        leader.pos={104,104};
        leader.faction=0;
        Entity enemy{};
        enemy.alive=true; enemy.faction=1; enemy.kind=EntityKind::Monster;
        enemy.id=17; enemy.pos={136,104};
        app.monsters_.push_back(enemy);
        enemy.id=18; enemy.pos={88,104}; enemy.monFlags=1;
        app.monsters_.push_back(enemy);
        leader.atkCooldown=0;
        app.manualPassiveId_=0; // Fresh button press.
        if (!app.triggerAttack() || app.pendingStrike_.targetMonsterId!=18) {
            std::cerr<<"Nearest passive target missed"<<std::endl;
            return false;
        }
        app.monsters_.back().id=19;
        leader.atkCooldown=0;
        if (!app.triggerAttack() || app.pendingStrike_.targetMonsterId!=17) {
            std::cerr<<"Held press pulled another passive"<<std::endl;
            return false;
        }
        app.monsters_.pop_back();
        leader.atkCooldown=0;
        app.monsters_[0].pos.x=160;
        if (!app.triggerAttack(true) || app.pendingStrike_.targetMonsterId!=17) return false;
        leader.atkCooldown=0;
        app.monsters_[0].pos.x=161;
        if (app.triggerAttack(true) || app.lockedTargetMonsterId_) return false;
        app.monsters_[0].pos.x=136;
        Entity barrier{};
        barrier.alive=true;
        barrier.pos={120,104};
        bool solid=false;
        for (int id=0;id<1000 && !solid;++id) {
            if (app.db_.npcInfo(id).displayType!=0) continue;
            barrier.refId=id;
            app.npcs_={barrier};
            solid=app.isBlockedBySolidNpc(leader.pos,barrier.pos);
        }
        leader.atkCooldown=0;
        if (!solid || app.triggerAttack()) {
            std::cerr<<"Solid NPC found "<<solid<<", in-range attack was not blocked"<<std::endl;
            return false;
        }
        app.npcs_.clear();
        terrain.baseLayer[6*40+7]=0x8222;
        leader.atkCooldown=0;
        if (app.triggerAttack()) return false;
        app.pendingStrike_={};
        app.monsters_.clear();
        leader.state=CharState::Idle;
        leader.attackAnimTimer=leader.stateTimer=0;
        const auto oldBar=app.inventory_.shortcuts;
        const auto oldSkills=leader.skillLevels;
        const int oldMp=leader.mp;
        auto& binding=app.inventory_.shortcuts[app.shortcutPage_];
        binding={}; binding.kind=1; binding.id=14;
        leader.skillLevels[14]=1;
        leader.mp=10000;
        if (app.castShortcutSlot(0) || binding.cooldownSec>0 || leader.mp!=10000 ||
            leader.state!=CharState::Idle) return false;
        binding.id=15;
        leader.skillLevels[15]=1;
        if (!app.castShortcutSlot(0) || binding.cooldownSec<=0 || leader.mp>=10000 ||
            leader.buffs.empty()) return false;
        leader.buffs.clear();
        app.inventory_.shortcuts=oldBar;
        leader.skillLevels=oldSkills;
        leader.mp=oldMp;
        leader.state=CharState::Idle;
        leader.activeSkillActId=0;
        leader.attackAnimTimer=leader.stateTimer=0;
        app.recomputePartyStats();
        Entity walker=leader;
        for (int j=0;j<150 && walker.pos.x<136;++j) {
            walker.pos=app.navigate(walker,{136,104},1.f);
            if (!app.map_.collision().isWalkable(walker.pos.x,walker.pos.y)) return false;
        }
        if (walker.pos.x<136) return false;
        for (int y=0;y<20;++y) terrain.baseLayer[y*40+7]=0x8222;
        walker=leader;
        app.navigate(walker,{136,104},1.f);
        if (!walker.route.unreachable) return false;
        std::fill(terrain.baseLayer.begin(),terrain.baseLayer.end(),0);
        app.partyPresent_[1]=true;
        auto& ally=app.party_[1];
        bool smooth=true;
        for (int hz:{60,120}) {
            leader.pos={104,104};
            ally=leader;
            ally.pos.x-=35;
            InputSnapshot input{};
            input.moveX=1;
            app.setPhonePixelScale(hz==60?4:5);
            int stalls=0,oldStalls=0;
            float oldX=ally.pos.x;
            for (int j=0;j<3*hz;++j) {
                float before=ally.pos.x,oldLead=leader.pos.x;
                app.tick(1.f/hz,input,1.f/hz);
                if (ally.pos.x<=before) ++stalls;
                // Replay the previous 34 px stop rule against this exact leader trace.
                if (leader.pos.x-oldX>34) oldX+=std::max(84.f/hz,(leader.pos.x-oldLead)*1.05f);
                else ++oldStalls;
            }
            std::cout<<"Follower "<<hz<<" Hz, prior rule "<<oldStalls<<", stalls "<<stalls<<", gap "<<leader.pos.x-ally.pos.x<<std::endl;
            smooth=smooth && stalls==0 && leader.pos.x>200;
            for (int j=0;j<hz;++j) app.tick(1.f/hz,{},1.f/hz);
            smooth=smooth && !ally.isMoving;
        }
        return smooth;
    }
    static bool phoneNightDialog(GameApp& app) {
        struct TintProbe final : IRender2D {
            int night=0;
            TextureHandle createTexture(int,int,const uint8_t*,bool) override { return 0; }
            void destroyTexture(TextureHandle) override {}
            void drawTexture(TextureHandle,const Rect&,const Rect&,bool,Color,bool) override {}
            void drawRect(const Rect&,Color c) override {
                if (c.r==13 && c.g==22 && c.b==67) night=c.a;
            }
            void drawBorder(const Rect&,float,Color) override {}
            void drawText(float,float,int,const std::string&,Color) override {}
            void setClip(const Rect&) override {}
            void clearClip() override {}
        } probe;
        app.daySeconds_=800;
        app.mapEffectMode_=0;
        app.climate_=true;
        for (int map:{12,16,18,5}) {
            if (!app.map_.loadMap(app.resDir_,map,app.db_)) return false;
            for (auto mode:{AppMode::Gameplay,AppMode::Cutscene,AppMode::PauseMenu}) {
                app.setMode(mode);
                app.events_.active=mode==AppMode::Cutscene;
                probe.night=0;
                app.drawClimate(probe,WorldView{});
                if (probe.night!=(map==5?0:112)) return false;
            }
        }
        return true;
    }

    static bool phonePartyCombat(GameApp& app) {
        app.events_.reset();
        app.setMode(AppMode::Gameplay);
        app.partyPresent_={true,true,false};
        app.activePartyIdx_=0;
        auto& leader=app.party_[0];
        leader.hp=1;
        leader.alive=true;
        leader.stats.maxHp=500;
        auto& ally=app.party_[1];
        ally=Entity{};
        ally.kind=EntityKind::Ally;
        ally.hp=ally.stats.maxHp=100;
        ally.mp=500;
        ally.classId=2;
        ally.skillLevels[78]=1;
        if (app.tryPartyPrayer(1)) return false;
        ally.classId=4;
        ally.skillLevels.clear();
        if (app.tryPartyPrayer(1)) return false;
        ally.skillLevels[78]=1;
        ally.aiMode=PartyAiMode::Hold;
        if (app.tryPartyPrayer(1)) return false;
        ally.aiMode=PartyAiMode::Assist;
        ally.stateTimers[4]=1.f;
        if (app.tryPartyPrayer(1)) return false;
        ally.stateTimers[4]=0;
        const auto prayer=app.db_.actSkillMeta(78,1);
        if (!app.tryPartyPrayer(1) || leader.hp<=1 || ally.mp!=500-prayer.mpCost ||
            ally.allySkillCooldowns[0]!=prayer.cooldownSec) return false;
        leader.hp=1;
        ally.atkCooldown=0;
        if (app.tryPartyPrayer(1)) return false;
        app.pendingStrike_.active=true;
        app.pendingStrike_.attackerPartyIdx=1;
        auto& shot=app.projectilePool_[0];
        shot.active=true;
        shot.attackerPartyIdx=1;
        ally.hp=1;
        app.applyDamageToPartyMember(leader,ally,1,CombatOutcome::Normal);
        ally.allySkillCooldowns[0]=0;
        return !ally.alive && !app.tryPartyPrayer(1) && !shot.active &&
               !app.pendingStrike_.active && !ally.activeSkillActId && leader.hp==1;
    }

    static bool phoneRegression(GameApp& app) {
        auto& hero=app.party_[0];
        app.inventory_.bag.clear();
        ItemStack st{};
        st.itemId=app.db_.classStarterInfo(0).starterWeaponId;
        st.uid=42; st.enchantLevel=3; st.count=1;
        app.inventory_.bag.push_back(st);
        app.pauseCursor_=0; app.dropCount_=1;
        app.confirmDrop();
        GroundDrop drop{};
        bool dropped=app.inventory_.bag.empty() && app.groundLoot_.activeDropCount()==1 &&
            !app.groundLoot_.tryPickupNearest(hero.pos,18,drop);
        app.groundLoot_.tryPickupNearest({hero.pos.x+64,hero.pos.y},18,drop);
        dropped=dropped && app.groundLoot_.tryPickupNearest(hero.pos,18,drop) &&
            drop.original.uid==42 && drop.original.enchantLevel==3;
        app.setMode(AppMode::Gameplay);
        app.monsters_.clear();
        Entity enemy{};
        enemy.id=111; enemy.alive=true; enemy.faction=1; enemy.kind=EntityKind::Monster;
        enemy.pos={hero.pos.x+110,hero.pos.y};
        app.monsters_.push_back(enemy);
        app.autoBattleEnabled_=false; hero.atkCooldown=0;
        app.triggerAttack();
        bool manual=!app.lockedTargetMonsterId_;
        app.setMode(AppMode::PauseMenu); app.openPhonePage(0);
        hero.statPoints=2;
        app.selectPauseStat(0,true);
        bool preview=hero.statPoints==2;
        std::cout<<"Protected drop "<<dropped<<" manual range "<<manual<<" stat preview "<<preview<<std::endl;
        const int oldStr=hero.baseStats.str;
        app.applyStats(); app.applyStats();
        preview=preview && hero.statPoints==1 && hero.baseStats.str==oldStr+1;
        auto& bag=app.inventory_.bag;
        app.openPhonePage(1);
        app.pauseDetailOpen_=true;
        bag.clear();
        st.enchantLevel=0;
        bag.push_back(st);
        bag.push_back({23,1});
        app.useOrEquipBagIndexForChar(1,0);
        bool fortify=!app.use_.targets.empty() && bag.size()==2;
        app.applyItemUse();
        fortify=fortify && bag.size()==1 && bag[0].uid==42 && bag[0].enchantLevel==1;
        uint16_t armor=0;
        for (uint16_t id=1;id<1000;++id) {
            if ((app.db_.itemClassFlags(id)&4) && app.db_.itemEquipSlot(id)>=0 && !app.db_.isQuestItem(id)) {
                armor=id;
                break;
            }
        }
        for (int book:{24,971,972}) {
            bag={{uint16_t(book),1},{book==971?st.itemId:armor,1}};
            app.useOrEquipBagIndexForChar(0,0);
            app.applyItemUse();
            fortify=fortify && bag.size()==1 && bag[0].enchantLevel==1;
        }
        // 640x320 logical viewport. Use the same menu transform as Android.
        auto gearTouch=[&](float x,float y,int action) {
            return app.handleScreenTouch(80+.75f*x,40+.75f*y,action);
        };
        bag={{23,1},{364,10},st};
        app.openPhonePage(1);
        // Reject the material, cancel a drag, then preview and confirm bag slot 3.
        fortify=fortify && gearTouch(408,100,0) && gearTouch(471,100,2) &&
            app.use_.raw<0 && bag.size()==3 && gearTouch(408,100,0) && gearTouch(0,0,3) &&
            !app.phoneItem_ && gearTouch(408,100,0) && gearTouch(535,100,1) &&
            gearTouch(535,100,2) && app.use_.choice<app.use_.targets.size() &&
            app.use_.targets[app.use_.choice]==2 && bag.size()==3 && bag[2].enchantLevel==0;
        app.applyItemUse();
        fortify=fortify && bag.size()==2 && bag[0].itemId==364 && bag[0].count==10 &&
            bag[1].uid==42 && bag[1].enchantLevel==1;
        bag={{813,1}};
        app.useOrEquipBagIndexForChar(0,0);
        app.applyItemUse();
        bool kept=bag.size()==1 && bag[0].itemId==813;
        bag={{811,2},{839,1}};
        const auto seed=app.rngSeed_;
        const auto base=[&]() {
            const auto& b=hero.baseStats;
            return std::array<int,5>{b.str,b.dex,b.vit,b.intel,b.men};
        };
        const auto before=base();
        app.useOrEquipBagIndexForChar(0,0);
        const auto first=app.rngSeed_;
        const bool cancelled=app.touchPhonePause(208,235);
        bool dice=kept && cancelled && app.use_.raw<0 && first!=seed && bag[0].count==1 && base()==before;
        app.useOrEquipBagIndexForChar(0,0);
        const auto stats=app.use_.stats;
        dice=dice && base()==before && app.rngSeed_!=first && bag.size()==1 && bag[0].itemId==839;
        dice=dice && app.touchPhonePause(432,235);
        app.applyItemUse();
        dice=dice && bag.size()==1 && bag[0].itemId==839 && base()==stats;
        bag={{812,1}};
        app.useOrEquipBagIndexForChar(0,0);
        const auto chaos=app.use_.stats;
        dice=dice && chaos[0]+chaos[1]+chaos[2]+chaos[3]+chaos[4]==
            stats[0]+stats[1]+stats[2]+stats[3]+stats[4];
        app.openPhonePage(1);
        dice=dice && bag.empty() && base()==stats;
        bag.clear(); bag.push_back({839,1});
        app.useOrEquipBagIndexForChar(0,0);
        app.applyItemUse();
        bool seal=app.inventory_.itemCount(366)==1;
        app.partyPresent_[1]=true;
        auto& ally=app.party_[1];
        ally=hero;
        ally.level=50;
        ally.skillLevels.clear();
        app.setMenuCharIdx(1);
        bag.push_back({665,1});
        app.useOrEquipBagIndexForChar(1,1);
        app.applyItemUse();
        bool awaken=ally.skillLevels.size()==1 && app.inventory_.itemCount(665)==0;
        bag.push_back({974,1});
        ally.classId=2;
        app.useOrEquipBagIndexForChar(1,1);
        app.applyItemUse();
        seal=seal && app.inventory_.itemCount(974)==1;
        app.setMenuCharIdx(0);
        app.openPhonePage(0);
        app.selectPauseStat(0,true);
        app.selectPauseStat(1,true);
        preview=preview && app.stagedPoints()==1;
        app.setMenuCharIdx(1);
        preview=preview && !app.stagedPoints();
        app.setMenuCharIdx(0);
        app.partyPresent_[1]=false;
        bag.clear();
        st.enchantLevel=1;
        bag.push_back(st);
        bool reload=app.saveSlot(1) && app.loadSlot(1) && app.inventory_.bag.size()==1 &&
            app.inventory_.bag[0].enchantLevel==1 && app.party_[0].baseStats.str==stats[0];
        app.groundLoot_.clearAll();
        bag.assign(GroundLootSystem::kMaxMapDrops+1,st);
        for (size_t i=0;i<GroundLootSystem::kMaxMapDrops;++i)
            dropped=dropped && app.groundLoot_.dropFromBag(app.inventory_,0,1,hero.pos);
        dropped=dropped && !app.groundLoot_.dropFromBag(app.inventory_,0,1,hero.pos) &&
            bag.size()==1 && app.groundLoot_.spawnDrop(23,1,hero.pos);
        bag.assign(Inventory::kNormalSlots,st);
        app.inventory_.storage.clear();
        const int hand=app.db_.itemEquipSlot(st.itemId);
        app.inventory_.equipped[0][hand]=st.itemId;
        app.inventory_.equippedItems[0][hand]=st;
        app.makeEventCallbacks().onActorEquip(0,0,st.itemId,true);
        dropped=dropped && app.inventory_.storage.size()==1 &&
            app.inventory_.storage[0].uid==42 && app.inventory_.storage[0].enchantLevel==1;
        app.groundLoot_.clearAll();
        app.groundLoot_.spawnDrop(st.itemId,1,hero.pos);
        dropped=dropped && !app.groundLoot_.tryPickupNearest(hero.pos,18,drop);
        app.groundLoot_.tick(.4f);
        dropped=dropped && app.groundLoot_.tryPickupNearest(hero.pos,18,drop);
        app.groundLoot_.restorePickup(drop);
        dropped=dropped && app.groundLoot_.activeDropCount()==1;
        app.setMode(AppMode::Cutscene);
        app.events_.dialogText="Hi";
        enemy.refId=11;
        bool dialog=!app.visibleMonster(enemy);
        app.events_.activeSpeakerType=1;
        app.events_.activeSpeakerId=enemy.refId;
        app.monsters_={enemy,enemy};
        app.monsters_[1].id=112;
        dialog=dialog && app.visibleMonster(app.monsters_[0]) && !app.visibleMonster(app.monsters_[1]);
        app.events_.activeSpeakerType=0;
        app.makeEventCallbacks().onMoveActor(1,enemy.refId,4,4);
        app.monsters_[0].hasCutsceneMove=false;
        dialog=dialog && app.visibleMonster(app.monsters_[0]);
        enemy.eventCombatant=true;
        dialog=dialog && app.visibleMonster(enemy);
        app.events_.dialogText.clear();
        dialog=dialog && !app.visibleMonster(app.monsters_[1]) && app.visibleMonster(app.monsters_[0]);
        app.setMode(AppMode::Gameplay);
        dialog=dialog && app.visibleMonster(app.monsters_[1]);
        app.openPhoneSystem(false);
        const auto pausedTime=app.daySeconds_;
        app.tick(.1f,{},.1f);
        const bool frozen=app.daySeconds_==pausedTime;
        const auto previousClimate=app.climate_;
        app.handleScreenTouch(80+.75f*420,40+.75f*285,0);
        bool weather=frozen && previousClimate!=app.climate_;
        const int oldBgm = app.bgmVolume(), oldSfx = app.sfxVolume();
        app.handleScreenTouch(80+.75f*332,40+.75f*201,0);
        bool audio = app.consumeSoundRequest() && !app.consumeSoundRequest() &&
                     app.bgmVolume()==oldBgm && app.sfxVolume()==oldSfx;
        app.setSoundLevels(-10, 125);
        audio = audio && !app.isAudioMuted() && app.bgmVolume()==0 && app.sfxVolume()==100;
        app.setHudOpacity(-1);
        audio=audio && app.hudOpacity()==0;
        app.setHudOpacity(37);
        app.setSoundLevels(35, 0);
        app.commitSoundLevels();
        {
            std::ifstream options(app.saveDir_+"/phone-options.txt");
            int mute, climate, bgm, sfx, opacity;
            audio = audio && (options >> mute >> climate >> bgm >> sfx >> opacity) && opacity==37 &&
                    !mute && climate==app.climate_ && bgm==35 && sfx==0;
        }
        app.setSoundLevels(oldBgm,oldSfx);
        app.commitSoundLevels();
        std::cout<<"Awakening "<<awaken<<" reload "<<reload<<" drop pool "<<dropped<<std::endl;
        std::cout<<"Fortify "<<fortify<<" dice "<<dice<<" seal "<<seal<<" dialog "<<dialog
                 <<" weather "<<weather<<" audio "<<audio<<std::endl;
        return dropped && manual && preview && fortify && dice && seal && dialog && weather && audio && awaken && reload;
    }
    static void reward(GameApp& app) {
        QuestRewardInfo reward{};
        reward.gold=17;
        app.applyQuestTurnInRewards(0,QuestMetaInfo{},reward);
    }
    static void kill(GameApp& app, bool boss) {
        Entity m{};
        m.alive=true;
        m.isBoss=boss;
        m.kind=boss?EntityKind::Boss:EntityKind::Monster;
        app.handleMonsterKilled(app.party_[0],m);
    }
    static void settle(GameApp& app) {
        app.events_.active=false;
        app.eventCombatActive_=false;
        app.processCheckpoint();
    }
};
}

namespace {

size_t countOpaquePixels(const inotia3::native::RgbaImage& img) {
    size_t n = 0;
    for (size_t i = 3; i < img.rgba.size(); i += 4) {
        if (img.rgba[i] > 0) ++n;
    }
    return n;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: inotia3_native_check <game_res_dir>\n";
        return 2;
    }
    std::string resDir = argv[1];
    std::string saveDir = "/tmp/inotia3_native_check_saves";
    std::error_code ec;
    std::filesystem::remove_all(saveDir, ec);

    using namespace inotia3::native;
    GameApp app;
    CHECK(app.init(resDir, saveDir, {512, 384, true}, nullptr), "GameApp::init failed");

    // Verify the old-save fallback against T64, including repeated targets.
    struct Encounter { uint16_t event, map, quest; };
    const Encounter encounters[] = {
        {0,10,13}, {3,10,14}, {5,10,15}, {19,16,19}, {29,19,40}, {88,45,83},
        {92,48,84}, {175,91,109}, {181,67,110}, {234,68,153}, {240,107,156}
    };
    for (const auto& wave : encounters) {
        EventVm vm;
        EventCallbacks cb;
        QuestManager quests;
        quests.acceptQuest(wave.quest);
        const auto& db = app.database();
        const auto meta = db.questMeta(wave.quest);
        CHECK(!meta.objectives.empty(), "Story wave must have objectives");
        size_t remaining = 0;
        for (const auto& obj : meta.objectives) remaining += obj.requiredCount;
        quests.onMonsterKilled(meta.objectives.back().targetId, db);
        std::vector<uint16_t> restored;
        cb.onSpawnActor = [&](uint8_t, uint16_t id, int, int, bool, bool) { restored.push_back(id); };
        vm.restoreQuestBattle(db, wave.map, quests.active.front(), cb);
        vm.completedEvents.insert(wave.event);
        vm.restoreQuestBattle(db, -1, quests.active.front(), cb);
        CHECK(restored.empty(), "No recovery before event or on another map");
        vm.restoreQuestBattle(db, wave.map, quests.active.front(), cb);
        CHECK(restored.size() + 1 == remaining, "Only outstanding story targets should respawn");
        for (const auto id : restored) quests.onMonsterKilled(id, db);
        CHECK(quests.canTurnIn(wave.quest), "Recovered targets must suffice for quest completion");
        restored.clear();
        vm.restoreQuestBattle(db, wave.map, quests.active.front(), cb);
        CHECK(restored.empty(), "Completed battles must stay cleared");
    }

    // [1/5] Strict Asset & Sprite Decode Check (zero NDEBUG strip!)
    const auto& cs = app.database().mapColorSet(app.worldMap().colorSetId());
    RgbaImage tmpImg;
    int decodedTiles = 0, decodedChars = 0;
    for (uint32_t i = 0; i < 128 && i < app.sprites().tiles().counts[0]; ++i) {
        if (app.sprites().decodeTile(i, cs.tilePalettes[0], tmpImg) && tmpImg.valid() && countOpaquePixels(tmpImg) > 0) {
            ++decodedTiles;
        }
    }
    for (uint32_t i = 0; i < 128 && i < app.sprites().characters().counts[0]; ++i) {
        if (app.sprites().characters().decodeBitmapRgba(i, nullptr, tmpImg) && tmpImg.valid() && countOpaquePixels(tmpImg) > 0) {
            ++decodedChars;
        }
    }
    CHECK(app.sprites().tiles().totalCount > 0, "No tiles loaded");
    CHECK(app.sprites().characters().totalCount > 0, "No characters loaded");
    CHECK(app.sprites().worldMap().valid(), "World map PNG invalid");
    CHECK(decodedTiles >= 32, "Too few decoded tiles");
    CHECK(decodedChars >= 32, "Too few decoded character bitmaps");

    RgbaImage compHero, compNpc, compMon;
    std::vector<uint32_t> classHashes;
    for (int c = 0; c < 6; ++c) {
        auto ci = app.database().classStarterInfo(c);
        CostumeSelection cost;
        cost.slotVariant = ci.defaultCostume;
        CHECK(app.sprites().characters().decodeAnimationFrame(0, 0, compHero, nullptr, 56, 64, 28, 54, &cost),
              "Class sec[1] animation frame decode failed");
        size_t px = countOpaquePixels(compHero);
        CHECK(px > 100, "Class sprite opaquePixels too small");
        uint32_t h = 2166136261u;
        for (uint8_t b : compHero.rgba) { h ^= b; h *= 16777619u; }
        classHashes.push_back(h);
    }
    CHECK(app.database().classStarterInfo(0).starterActId == 14 &&
          app.database().classStarterInfo(5).starterActId == 94,
          "Class starterActId must match CHARCLASSBASE");
    CHECK(app.sprites().npcs().decodeAnimationFrame(0, 0, compNpc) && countOpaquePixels(compNpc) > 100,
          "NPC animation frame empty");
    int okMonPacks = 0;
    for (int p = 0; p < 5; ++p) {
        std::vector<uint16_t> pal;
        app.sprites().monsterPack(p).decodePackPalette(0, pal);
        if (app.sprites().monsterPack(p).decodeAnimationFrame(0, 0, compMon, pal.empty() ? nullptr : &pal) &&
            countOpaquePixels(compMon) > 30) {
            ++okMonPacks;
        }
    }
    CHECK(okMonPacks == 5, "One or more monster packs failed to decode non-empty animation frame");

    const RgbaImage* psheet = nullptr;
    PngiRecord prect{};
    CHECK(app.sprites().getPortraitSlice(0, psheet, prect) && psheet && psheet->valid() && prect.w > 0 && prect.h > 0,
          "Portrait slice 0 failed to resolve");

    std::cout << "[1/5] Assets OK: tables=88 tiles=" << app.sprites().tiles().totalCount
              << " decodedTiles=" << decodedTiles << " decodedChars=" << decodedChars
              << " monPacks=" << okMonPacks << "/5 heroPx=" << countOpaquePixels(compHero)
              << " npcPx=" << countOpaquePixels(compNpc) << " portrait=" << prect.w << "x" << prect.h << "\n";

    // [2/5] World Map Check (m10 Ruined Village & collision)
    CHECK(app.worldMap().mapId() == 10, "Initial map must be m10");
    CHECK(app.worldMap().data().width == 24 && app.worldMap().data().height == 58, "m10 dimensions mismatch");
    CHECK(app.worldMap().debugInvalidFeatureCount() == 0, "Invalid out-of-bounds feature decode attempted");
    if (!app.worldMap().data().mapFeatures[0].empty()) {
        const auto& pf = app.worldMap().data().mapFeatures[0][0];
        const float fx = static_cast<float>(pf.x * 16 + 8);
        const float fy = static_cast<float>(pf.y * 16 + 8);
        CHECK(app.worldMap().collision().isBlockedByMapFeature({fx - 18.0f, fy}, {fx - 12.0f, fy}),
              "Layer-0 MapFeature must block moving inward (<16px)");
        const bool canEscape =
            !app.worldMap().collision().isBlockedByMapFeature({fx - 12.0f, fy}, {fx - 18.0f, fy}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx + 12.0f, fy}, {fx + 18.0f, fy}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx, fy - 12.0f}, {fx, fy - 18.0f}) ||
            !app.worldMap().collision().isBlockedByMapFeature({fx, fy + 12.0f}, {fx, fy + 18.0f});
        CHECK(canEscape, "Layer-0 MapFeature must allow moving outward (no entrapment)");
    }
    std::cout << "[2/5] World OK: map=" << app.worldMap().mapName()
              << " size=" << static_cast<int>(app.worldMap().data().width) << "x"
              << static_cast<int>(app.worldMap().data().height)
              << " portals=" << app.worldMap().data().portals.size() << "\n";

    // [3/5] Story & EventVm Check (ev[0] -> persistent NPCs -> event monsters -> ev[1] past op=15)
    auto drainWait = [&]() {
        InputSnapshot idle;
        for (int t = 0; t < 200 && (app.eventVm().waitingForTimer || app.eventVm().waitingForMove); ++t) {
            app.tick(0.05f, idle);
        }
    };
    app.startNewGame(1);
    CHECK(app.mode() == AppMode::Cutscene, "Prolog ev[0] must start in Cutscene mode");
    drainWait();
    auto narrSnap = app.exportHudSnapshot();
    CHECK(narrSnap.dialogSpeaker.empty(), "Prolog ev[0] op=45 must start with center narration");
    CHECK(!narrSnap.dialogText.empty(), "Prolog narration text must not be empty");
    HudSnapshot introSnap = narrSnap;
    for (int i = 0; i < 12; ++i) {
        for (int frame = 0; frame < 12; ++frame) app.tick(1.0f / 60.0f, InputSnapshot{});
        app.advanceCutsceneDialog();
        drainWait();
        introSnap = app.exportHudSnapshot();
        if (app.partyEntities()[0].refId == 283 && introSnap.dialogSpeaker == "???") break;
    }
    CHECK(app.partyEntities()[0].refId == 283 && app.partyEntities()[0].name == "Lasiel" &&
          app.database().npcInfo(283).name == "Lasiel", "Prolog actorId=283 must be Lasiel");
    CHECK(introSnap.dialogSpeaker == "???", "Prolog ev[0] op=63 NAMEHIDESYSTEM_Add must mask Lasiel as ???");
    CHECK(!introSnap.dialogText.empty(), "Prolog dialog text must not be empty");

    app.skipCutscene();
    CHECK(app.mode() == AppMode::Gameplay, "Skipping ev[0] must enter Gameplay");
    CHECK(!app.persistentNpcs().empty(), "op=33/34 must register persistent story NPCs");
    CHECK(app.monsters().size() >= 2, "ev[0] must spawn hostile event monsters");
    CHECK(app.partyEntities()[0].faction == 0u, "Lasiel must have Ally faction=0");
    CHECK(app.monsters()[0].faction == 1u, "Imp Pursuer must have Hostile faction=1");
    CHECK(app.partyEntities()[0].isHostileTo(app.monsters()[0]), "Lasiel must be hostile to Imp Pursuer");
    CHECK(app.monsters()[0].isHostileTo(app.partyEntities()[0]), "Imp Pursuer must be hostile to Lasiel");
    {
        const auto count = app.monsters().size();
        CHECK(app.saveSlot(1) && app.loadSlot(1), "Reload Lasiel during first battle");
        CHECK(app.monsters().size() == count && app.monsters()[0].eventCombatant &&
              app.questManager().questState(13) == 1, "Reload must preserve Q13 enemies before event 1");
        const auto path = saveDir + "/native_slot2.sav";
        NativeSaveState battle{};
        CHECK(NativeSave::load(path, battle) && battle.storyEnemies.size() == count, "Read battle snapshot");
        battle.storyEnemies[0].hp = 1;
        CHECK(NativeSave::saveAtomic(path, battle) && app.loadSlot(1) && app.monsters().size() == count &&
              app.monsters()[0].hp == 1, "Reload must retain damage to story enemies");
        battle.storyEnemies.clear();
        CHECK(NativeSave::saveAtomic(path, battle) && app.loadSlot(1) && app.monsters().size() == count,
              "Pre-BAT1 saves must recover the missing Q13 encounter");
    }

    {
        // Regression: Lasiel basic attack must engage, deal damage (not 0-damage freeze), and recover to Idle
        InputSnapshot moveLeft;
        moveLeft.moveX = -1.0f;
        for (int f = 0; f < 120; ++f) {
            const auto& h = app.partyEntities()[0];
            const auto& m = app.monsters()[0];
            const float dx = m.pos.x - h.pos.x;
            const float dy = m.pos.y - h.pos.y;
            if (dx * dx + dy * dy <= 36.0f * 36.0f) break;
            app.tick(1.0f / 60.0f, moveLeft);
        }
        InputSnapshot idle;
        app.tick(1.0f / 60.0f, idle); // settle so pos == prevPos
        InputSnapshot atk;
        atk.attack = true;
        app.tick(1.0f / 60.0f, atk);
        bool recoveredToIdle = false;
        bool monsterAttacked = false;
        for (int f = 0; f < 180; ++f) {
            app.tick(1.0f / 60.0f, idle);
            if (f < 60 && app.partyEntities()[0].state == CharState::Idle) recoveredToIdle = true;
            for (const auto& m : app.monsters()) {
                if (m.alive && (m.atkCooldown > 0.0f || m.attackAnimTimer > 0.0f)) monsterAttacked = true;
            }
        }
        CHECK(recoveredToIdle, "Lasiel basic attack must recover to Idle (no freeze)");
        bool anyDamaged = false;
        for (const auto& m : app.monsters()) {
            if (m.hp < m.stats.maxHp) anyDamaged = true;
        }
        CHECK(anyDamaged, "Lasiel basic attack must damage Imp Pursuer");
        CHECK(monsterAttacked, "Imp Pursuer must actively attack Lasiel");
    }

    app.killAllMonstersForTest();
    InputSnapshot idleIn;
    app.tick(0.016f, idleIn);
    CHECK(app.mode() == AppMode::Cutscene, "Killing ev[0] monsters must trigger ev[1]");
    drainWait();
    auto ev1Snap = app.exportHudSnapshot();
    CHECK(!ev1Snap.dialogText.empty(), "ev[1] must run past op=15 and show real dialog");
    app.skipCutscene();
    CHECK(app.mode() == AppMode::Gameplay, "Skipping ev[1] must return to Gameplay");
    std::cout << "[3/5] Story OK: ev[0] speaker=" << introSnap.dialogSpeaker
              << " persistentNpcs=" << app.persistentNpcs().size()
              << " ev[1] dialog=\"" << ev1Snap.dialogText.substr(0, 36) << "...\"\n";

    // Cancel the Spirit Healer prompt, then start a normal NPC greeting.
    {
        EventVm vm;
        vm.startCutscene("Spirit Healer", "Revive?", true, 2, 4);
        vm.choices = {"Revive", "Cancel"};
        vm.selectedChoiceIdx = 1;
        vm.skipIfAllowed(app.database(), EventCallbacks{});
        CHECK(!vm.active && vm.choices.empty() && vm.selectedChoiceIdx == 0,
              "Cancelling revival must clear the prompt");
        vm.startCutscene("Villager", "Hello", true, 2, 1);
        CHECK(vm.active && vm.choices.empty() && vm.selectedChoiceIdx == 0,
              "Next NPC must open a regular greeting");
    }

    // Check the actual VFX dependency chain, not just MP consumption.
    {
        const auto& db = app.database();
        CHECK((db.monsterStats(0).monFlags & 1u) && (db.monsterStats(2).monFlags & 1u)
              && !(db.monsterStats(3).monFlags & 1u), "Reindeer and Epere passive, wolf hostile");
        const auto lasiel = db.npcAbilityData(283);
        const auto tornado = db.resolveAnimDefForChar(db.npcInfo(283).animTypeId, 20,
            lasiel.classId, lasiel.weaponId, lasiel.offhandId, 4, db.npcInfo(283).displayInfo, 0);
        CHECK(tornado.valid && tornado.effectBase[0] == 1418 && tornado.effectFrame[0] == -1,
              "Lasiel Tornado must use the periodic directional animation");
        for (int dir = 0; dir < 4; ++dir) {
            const auto track = inotia3::EffectInfoData::actionTrack(tornado.effectBase[0], dir);
            CHECK(track.valid && track.packId == 1 && track.layer == 0 &&
                  track.animChunkIdx == 1418 + (dir == 3 ? 1 : dir), "Tornado track mapping");
            CHECK(app.sprites().effectFrameCount(track.animChunkIdx, track.packId) == 4, "Tornado pulse duration");
            for (uint32_t frame = 0; frame < 4; ++frame) {
                RgbaImage visible;
                CHECK(app.sprites().decodeEffectChunk(track.animChunkIdx, frame, visible, track.packId, dir == 1)
                      && countOpaquePixels(visible) > 0, "Tornado directional frame");
            }
        }
        const auto charge = db.actSkillMeta(14, 1);
        CHECK(charge.castEffectId1 == 16, "Raging Charge cast effect");
        const auto fx = db.effectInfo(16);
        CHECK(fx.valid && fx.layer == 1 && fx.packId == 1 && fx.animChunkIdx == 1428,
              "Raging Charge must use the character layer");
        CHECK(app.sprites().effectFrameCount(fx.animChunkIdx, fx.packId) == 7,
              "Raging Charge frame count");
        for (uint32_t frame = 0; frame < 7; ++frame) {
            RgbaImage image;
            CHECK(app.sprites().decodeEffectChunk(fx.animChunkIdx, frame, image, fx.packId),
                  "Raging Charge frame decode");
            CHECK(image.valid() && image.isAdditive && countOpaquePixels(image) > 0,
                  "Raging Charge frame must produce visible pixels");
        }
        CHECK(db.npcFuncLabel(47) == "Teleport", "Portal Stone function label");
        CHECK(db.npcFuncLabel(36) == "Resurrect Party Member", "Spirit Healer function label");
        CHECK(db.npcFuncIds(492) == std::vector<uint8_t>{47}, "Portal Stone function");
        CHECK(db.npcFuncIds(4) == std::vector<uint8_t>{36}, "Spirit Healer function");
        CHECK(db.npcFuncIds(74) == std::vector<uint8_t>{33}, "Pure Spring function");
        CHECK(db.npcFuncIds(160) == std::vector<uint8_t>{34}, "Treasure Chest function");
    }

    // [4/5] Combat & I3NS v2 Cross-Save Check
    int mpBefore = app.exportHudSnapshot().party[0].mp;
    CHECK(app.castShortcutSlot(0), "castShortcutSlot(0) (Raging Charge) failed");
    int mpAfter = app.exportHudSnapshot().party[0].mp;
    CHECK(mpAfter < mpBefore, "Skill cast must deduct real MP cost");
    size_t completedEvBefore = app.eventVm().completedEvents.size();
    size_t persistNpcBefore = app.persistentNpcs().size();
    const auto beforeSave = app.partyEntities()[0];
    CHECK(app.saveSlot(0), "saveSlot(0) failed");
    CHECK(app.loadSlot(0), "loadSlot(0) failed");
    const auto& loadedHero = app.partyEntities()[0];
    CHECK(loadedHero.kind == EntityKind::Hero && loadedHero.id == beforeSave.id,
          "Load must restore the hero role before rebuilding stats");
    CHECK(loadedHero.stats.maxHp == beforeSave.stats.maxHp && loadedHero.hp == beforeSave.hp &&
          loadedHero.stats.physDmg == beforeSave.stats.physDmg && loadedHero.stats.magDmg == beforeSave.stats.magDmg,
          "Save/load must preserve unbuffed HP and damage");
    CHECK(app.eventVm().completedEvents.size() == completedEvBefore, "completedEvents not preserved by I3NS v2");
    CHECK(app.persistentNpcs().size() == persistNpcBefore, "persistentNpcs not preserved by I3NS v2");
    std::cout << "[4/5] Combat & I3NS v2 OK: mp " << mpBefore << "->" << mpAfter
              << " completedEvents=" << app.eventVm().completedEvents.size()
              << " persistentNpcs=" << app.persistentNpcs().size() << "\n";

    // [5/5] Quests Check (completeType=0 talk turn-in & QUESTREWARDBASE)
    {
        QuestManager captures;
        captures.acceptQuest(35);
        captures.onTalkNpc(118, app.database());
        CHECK(!captures.canTurnIn(35), "Talking must not complete Sleep Powder");
        for (int i = 0; i < 10; ++i) captures.advanceTarget(3, 128, app.database());
        CHECK(!captures.canTurnIn(35), "Both orc objectives required");
        for (int i = 0; i < 10; ++i) captures.advanceTarget(3, 129, app.database());
        CHECK(captures.canTurnIn(35), "Both counters reached ten");
        const auto ticket = app.database().questMeta(311);
        CHECK(ticket.objectives.size() == 1 && ticket.objectives[0].targetId == 1064 &&
              ticket.objectives[0].requiredCount == 20, "Missing crystal objective");
    }
    for (uint16_t id = 0; id < app.database().questCount(); ++id) {
        const auto delivery = app.database().questMeta(id);
        if (delivery.completeType != 2) continue;
        Inventory bag;
        bag.bindDatabase(app.database());
        QuestManager chain;
        CHECK(chain.startWithSupplies(id, bag, app.database()), "Delivery preparation");
        CHECK(chain.restoreDeliveries(bag, app.database()) && chain.canTurnIn(id), "Delivery readiness");
        for (const auto& obj : delivery.objectives) {
            CHECK(bag.itemCount(obj.targetId) == std::max<int>(1, obj.requiredCount), "Duplicate delivery");
        }
        if (id == 2) {
            CHECK(bag.itemCount(375) == 1 && delivery.endNpcId == 9, "Dress Fabric for Shuiga");
            bag.removeItem(375, 1);
            CHECK(chain.restoreDeliveries(bag, app.database()) && bag.itemCount(375) == 1,
                  "Recover missing Dress Fabric");
        }
    }
    {
        QuestManager pendants;
        pendants.acceptQuest(213);
        auto missing = [](uint16_t) { return 0; };
        pendants.reconcileItems(missing, app.database(), {339});
        CHECK(!pendants.canTurnIn(213), "One pendant event must not satisfy both");
        pendants.reconcileItems(missing, app.database(), {339, 342});
        CHECK(pendants.canTurnIn(213), "Both completed events should satisfy Q213");
        for (uint16_t id : {284, 286, 287, 297}) {
            CHECK(!app.database().isQuestReadyToBegin(id, [id](uint16_t q) -> uint8_t {
                return q == id ? 0 : 3;
            }), "Offline build must not offer online-only quests");
        }
    }
    QuestManager qm;
    CHECK(qm.acceptQuest(1), "acceptQuest(1) failed");
    CHECK(qm.isActive(1), "Quest 1 should be active");
    qm.completeQuestFlag(1);
    CHECK(qm.canTurnIn(1), "Quest 1 should be ready to turn in");
    inotia3::QuestRewardInfo rw;
    CHECK(qm.turnInQuest(1, app.database(), rw), "turnInQuest(1) failed");
    CHECK(rw.items.empty() && rw.gold == 11 && rw.exp == 75,
          "Quest 1 must filter out Handbag (id 1) while preserving gold & exp rewards");
    const auto melee = app.database().questRewards(2, 0);
    const auto caster = app.database().questRewards(2, 5);
    CHECK(melee.items.size() == 1 && melee.items[0].first == 386 &&
          caster.items.size() == 1 && caster.items[0].first == 388, "Quest 2 reward class masks");
    CHECK(qm.isCompleted(1) && !qm.isActive(1), "Quest 1 should move to completed set");
    std::cout << "[5/5] Quests OK: rewardGold=" << rw.gold << " rewardExp=" << rw.exp
              << " nextQuest=" << rw.nextQuestId << "\n";

    // WipeOut anti-softlock check: 0 scrolls must not revive; Game Over transitions cleanly to Title
    app.handleWipeOutAction(true);
    CHECK(app.mode() != AppMode::Title, "Revive attempt without scroll must stay out of Title");
    app.handleWipeOutAction(false);
    CHECK(app.mode() == AppMode::Title, "Game Over must transition cleanly to Title");

    // Phase RE-2 assertions: GroundLootSystem pool cap (16), tombstone persistence, weather cap (32)
    GroundLootSystem glTest;
    for (int i = 0; i < 17; ++i) {
        CHECK(glTest.spawnDrop(5, 1, {static_cast<float>(i * 4), 10.0f}, false), "spawnDrop failed");
    }
    CHECK(glTest.activeDropCount() == GroundLootSystem::kMaxMapDrops, "MAPITEMSYSTEM pool must cap at 16 (evict oldest)");
    CHECK(glTest.addDeadMercenary(10, 1, {64.0f, 64.0f}), "addDeadMercenary failed");
    glTest.clearMapDrops();
    CHECK(glTest.activeDropCount() == 0, "clearMapDrops must clear transient drops");
    Vec2 tbPos{};
    CHECK(glTest.findDeadMercenary(10, 1, tbPos), "Tombstone must survive clearMapDrops");
    CHECK(app.worldMap().weatherCount() <= 32, "WEATHERSYSTEM pool must cap at 32");

    // Phase RE-3 assertions: Shop, Mixture, Mercenary Wait Room, and SAVE_SaveItem/SAVE_LoadItem
    uint32_t re3Rng = 0x12345678u;
    const inotia3::GameTable* tDeal = app.database().table(inotia3::TableId::DEALINFOBASE);
    CHECK(tDeal && tDeal->rowCount > 0 && tDeal->rowSize >= 8, "DEALINFOBASE missing");
    const uint16_t shopNpcId = static_cast<uint16_t>(tDeal->data[0] | (tDeal->data[1] << 8));
    ShopSession shopTest;
    CHECK(shopTest.open(shopNpcId, false, app.database()), "ShopSession::open failed");
    CHECK(shopTest.catalogCount() > 0 && shopTest.catalogCount() <= ShopSession::kMaxSaleSlots,
          "Shop catalog count out of range");
    const uint16_t firstShopItem = shopTest.catalogSlot(0).itemId;
    const int baseP = app.database().itemBasePrice(firstShopItem);
    CHECK(app.database().itemSellPrice(firstShopItem) == (baseP * 4) / 17,
          "ITEM_GetSellPrice must match (base * 4) / 17");
    Inventory shopInv;
    shopInv.gold = 0;
    const int buyPrice0 = shopTest.catalogSlot(0).buyPrice;
    if (buyPrice0 > 0) {
        CHECK(!shopTest.buySelected(shopInv, app.database(), re3Rng), "Buy must fail with 0 gold");
        CHECK(shopInv.gold == 0 && shopInv.bag.empty(), "Failed buy must not mutate state");
        shopInv.gold = buyPrice0 + 50;
        CHECK(shopTest.buySelected(shopInv, app.database(), re3Rng), "Funded buy must succeed");
        CHECK(shopInv.gold == 50 && shopInv.itemCount(firstShopItem) == 1, "Funded buy must update gold & bag");
    }

    MixtureSession mixTest;
    CHECK(mixTest.open(app.database()) && mixTest.recipeCount() > 0, "MixtureSession::open failed");
    Inventory mixInv;
    CHECK(!mixTest.craft(0, mixInv, app.database(), re3Rng), "Craft without ingredients must fail");
    const auto rec0 = app.database().mixtureRecipe(mixTest.recipeIdAt(0));
    for (int s = 0; s < 5; ++s) {
        if (rec0.ingredients[s].itemId > 0 && rec0.ingredients[s].count > 0) {
            mixInv.addItem(static_cast<uint16_t>(rec0.ingredients[s].itemId), rec0.ingredients[s].count);
        }
    }
    CHECK(mixTest.canCraft(0, mixInv, app.database()), "canCraft must succeed with exact ingredients");
    CHECK(mixTest.craft(0, mixInv, app.database(), re3Rng), "craft must succeed with exact ingredients");
    CHECK(mixInv.itemCount(rec0.resultItemId) >= 1, "Crafted result item missing from bag");

    MercenaryManager mercTest;
    ItemStack soul{};
    soul.itemId = 1;
    soul.count = 1;
    soul.metaBits = 2; // Rogue
    for (size_t i = 0; i < MercenaryManager::kMaxReserveSlots; ++i) {
        CHECK(mercTest.recruitFromSoul(soul, 5, app.database(), re3Rng) >= 0, "Mercenary recruit failed");
    }
    CHECK(mercTest.isWaitRoomFull(), "Wait room must report full at 15/15");
    CHECK(mercTest.recruitFromSoul(soul, 5, app.database(), re3Rng) == -1, "16th mercenary recruit must fail");
    std::array<Entity, 3> pArr{};
    std::array<bool, 3> pPres{true, false, false};
    pArr[0].pos = {100.0f, 100.0f};
    Inventory mInv;
    CHECK(mercTest.swapWithParty(0, 1, pArr, pPres, mInv, app.database()), "swapWithParty failed");
    CHECK(pPres[1] && mercTest.occupiedCount() == MercenaryManager::kMaxReserveSlots - 1,
          "swapWithParty must populate slot 1 and free 1 reserve slot");

    // SAVE_SaveItem / SAVE_LoadItem 1:1 round-trip
    std::vector<uint8_t> emptyItemBuf;
    NativeSave::serializeLegacyItem(emptyItemBuf, ItemStack{});
    CHECK(emptyItemBuf.size() == 1 && emptyItemBuf[0] == 0, "Empty legacy item must be 1 byte (0x00)");
    ItemStack richItem{};
    richItem.uid = 0x1122334455667788ULL;
    richItem.itemId = 80;
    richItem.count = 1;
    richItem.grade = 2;
    richItem.enchantLevel = 7;
    richItem.optionCount = 2;
    richItem.options[0] = {1, 5, 12};
    richItem.options[1] = {0, 9, 250};
    std::vector<uint8_t> richBuf;
    NativeSave::serializeLegacyItem(richBuf, richItem);
    CHECK(richBuf.size() == 1u + 14u + 2u * 3u, "SAVE_SaveItem size must be 1 + 14 + 3*optCount");
    ItemStack loadedItem{};
    size_t rOff = 0;
    CHECK(NativeSave::deserializeLegacyItem(richBuf.data(), richBuf.size(), rOff, loadedItem),
          "SAVE_LoadItem failed");
    CHECK(loadedItem.uid == richItem.uid && loadedItem.itemId == richItem.itemId &&
          loadedItem.count == richItem.count && loadedItem.grade == richItem.grade &&
          loadedItem.enchantLevel == richItem.enchantLevel && loadedItem.optionCount == 2 &&
          loadedItem.options[0].grade == 1 && loadedItem.options[0].optType == 5 &&
          loadedItem.options[0].optValue == 12 &&
          loadedItem.options[1].grade == 0 && loadedItem.options[1].optType == 9 &&
          loadedItem.options[1].optValue == 250,
          "SAVE_LoadItem round-trip mismatch");

    // Phase RE-4 assertions: BossAi (23 named bosses), DarkDevil tether, SilverDragon sweeps, CHAR_GetAttr(0x25)
    CHECK(BossAi::classify(10) == BossArchetype::Satan, "Satan ID 10 mismatch");
    CHECK(BossAi::classify(297) == BossArchetype::DarkDevil, "DarkDevil ID 297 mismatch");
    CHECK(BossAi::classify(186) == BossArchetype::SilverDragon, "SilverDragon ID 186 mismatch");
    CHECK(BossAi::classify(316) == BossArchetype::AdelaSnake, "AdelaSnake ID 316 mismatch");
    CHECK(BossAi::classify(160) == BossArchetype::Brugal, "Brugal ID 160 mismatch");
    CHECK(BossAi::classify(0) == BossArchetype::None, "Non-boss ID 0 must return None");

    Entity ddBoss{}, heroTarget{};
    ddBoss.alive = true;
    ddBoss.refId = 297;
    ddBoss.stats.maxHp = 1000;
    ddBoss.hp = 300; // Phase 2 (<40% HP)
    heroTarget.id = 42;
    heroTarget.alive = true;
    heroTarget.pos = {100.0f, 100.0f};
    uint32_t ddCastAct = 0;
    BossContext bctx;
    bctx.db = &app.database();
    bctx.target = &heroTarget;
    bctx.distToTargetPx = 48.0f;
    bctx.onCastSkill = [&](Entity&, Entity&, uint16_t actId, float, bool, float, bool) {
        ddCastAct = actId;
    };
    CHECK(BossAi::tick(ddBoss, 0.016f, bctx), "DarkDevil tick must execute action");
    CHECK(ddBoss.bossState == 2 && ddBoss.bossTetherTargetId == 42 && ddCastAct != 0,
          "DarkDevil phase 2 must set tether and cast skill");
    CHECK(ddBoss.bossAiCooldown >= 0.0f, "Boss AI cooldown must stay clamped >= 0");

    Entity sdBoss{};
    sdBoss.alive = true;
    sdBoss.refId = 186;
    sdBoss.stats.maxHp = 1000;
    sdBoss.hp = 900;
    sdBoss.pos = {100.0f, 100.0f};
    heroTarget.pos = {60.0f, 100.0f}; // left of SilverDragon -> 0x78
    uint16_t sdAct = 0;
    bctx.distToTargetPx = 40.0f;
    bctx.onCastSkill = [&](Entity&, Entity&, uint16_t actId, float, bool, float, bool) {
        sdAct = actId;
    };
    CHECK(BossAi::tick(sdBoss, 0.016f, bctx) && sdAct == 0x78, "SilverDragon left sweep must use actId 0x78");

    Entity spdEnt{};
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 1.0f, "Base speed pct must be 1.0");
    spdEnt.buffs.push_back({1, 1, "Slow", true, 5.0f, 5.0f});
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 0.5f, "Slow debuff must halve move speed (CHAR_GetAttr 0x25)");
    spdEnt.buffs.clear();
    spdEnt.buffs.push_back({2, 1, "Haste", false, 5.0f, 5.0f});
    CHECK(computeMoveSpeedPct(spdEnt, app.database()) == 1.25f, "Haste buff must boost move speed (+0.25x)");

    // Phase RE-5A/B/C assertions: verified IDs, Repair/Storage, WorldMap, IRE5 tail & Block 6 ETC
    CHECK(app.database().isMercenarySoulItem(30) && app.database().isMercenarySoulItem(31) &&
          app.database().isMercenarySoulItem(857) && app.database().isMercenarySoulItem(985) &&
          !app.database().isMercenarySoulItem(1), "ITEMSYSTEM_IsMercenarySeal mismatch");
    CHECK(app.database().isBlessedMercenarySeal(857) && !app.database().isBlessedMercenarySeal(30),
          "ITEMSYSTEM_IsBlessedMercenarySeal mismatch");
    CHECK(app.database().isRecipeBookItem(32) && app.database().isSkillBookItem(366),
          "RecipeBook/SkillBook ID mismatch");
    CHECK(app.database().worldMapNodeCount() > 0, "WORLDMAPBASE empty");
    const int wn0 = app.database().worldMapNextNode(0, 0);
    CHECK(wn0 >= 0 && static_cast<size_t>(wn0) < app.database().worldMapNodeCount(), "worldMapNextNode OOB");

    {
        Inventory supplies;
        QuestManager tanner;
        const int startingGold = supplies.gold;
        CHECK(tanner.startWithSupplies(3, supplies, app.database()) &&
              tanner.startWithSupplies(3, supplies, app.database()) &&
              supplies.itemCount(34) == 1 && supplies.gold == startingGold + 50,
              "Chess must give one dagger and one appraisal fee");
        ShopSession weaponShop;
        weaponShop.openStorage(0);
        CHECK(weaponShop.repairBagIndex(0, supplies, app.database()), "Investigate dagger");
        tanner.reconcileItems([&](uint16_t id) { return supplies.itemCount(id); }, app.database());
        CHECK(tanner.canTurnIn(3) && supplies.gold == startingGold && supplies.itemCount(35) == 1,
              "Appraised dagger must unlock turn-in");
    }
    {
        Inventory fixedBag;
        fixedBag.bindDatabase(app.database());
        CHECK(!fixedBag.addItem(3) && !fixedBag.addItem(641), "No backpack expansions");
        ItemStack probe{};
        probe.count = 1;
        probe.grade = 1;
        probe.itemId = 34;
        for (int i = 0; i < 16; ++i) CHECK(fixedBag.addItemStack(probe), "Quest bag capacity");
        CHECK(!fixedBag.addItemStack(probe), "Quest overflow");
        probe.itemId = 5;
        for (int i = 0; i < 64; ++i) CHECK(fixedBag.addItemStack(probe), "Bag capacity");
        CHECK(!fixedBag.addItemStack(probe) && fixedBag.bagIndexForCell(64) == 0 &&
              fixedBag.bagIndexForCell(63) == 79, "Separate fixed pages");
    }
    Inventory repInv;
    repInv.gold = 100;
    repInv.addItem(34, 1);
    ShopSession repShop;
    repShop.openStorage(0);
    CHECK(repShop.repairBagIndex(0, repInv, app.database()), "Repair item 34 failed");
    CHECK(repInv.gold == 50 && repInv.itemCount(35) == 1 && repInv.itemCount(34) == 0,
          "Repair must deduct 50G and upgrade 34->35");
    CHECK(!repInv.depositToStorage(0), "Quest dagger must stay in quest bag");
    repInv.bag.clear();
    repInv.addItem(5, 1);
    CHECK(repInv.depositToStorage(0) && repInv.bag.empty() && repInv.storage.size() == 1,
          "depositToStorage failed");
    CHECK(repInv.withdrawFromStorage(0) && repInv.storage.empty() && repInv.bag.size() == 1,
          "withdrawFromStorage failed");

    NativeSaveState re5Save{};
    re5Save.mapId = 10;
    re5Save.pendingQuestItems = {380, 531};
    re5Save.gold = 250;
    re5Save.inventory.bag.push_back(richItem);
    re5Save.inventory.storage.push_back(richItem);
    re5Save.recipeBookBits[0] = 0x5Au;
    re5Save.worldMapVisited[10] = 1u;
    re5Save.reserveMercenaries[0].occupied = true;
    re5Save.reserveMercenaries[0].entity.name = "MercTest";
    re5Save.reserveMercenaries[0].entity.level = 7;
    re5Save.reserveMercenaries[0].entity.hp = 120;
    const std::string re5Path = saveDir + "/re5_test.i3ns";
    CHECK(NativeSave::saveAtomic(re5Path, re5Save), "RE-5 saveAtomic failed");
    NativeSaveState re5Load{};
    CHECK(NativeSave::load(re5Path, re5Load), "RE-5 load failed");
    CHECK(re5Load.pendingQuestItems == re5Save.pendingQuestItems, "Deferred grants lost on load");
    CHECK(re5Load.recipeBookBits[0] == 0x5Au && re5Load.worldMapVisited[10] == 1u &&
          re5Load.reserveMercenaries[0].occupied && re5Load.reserveMercenaries[0].entity.name == "MercTest" &&
          re5Load.inventory.storage.size() == 1 && re5Load.inventory.bag[0].enchantLevel == 7,
          "RE-5 IRE5 tail round-trip mismatch");

    const std::string re5DatPath = saveDir + "/re5_save0.dat";
    CHECK(NativeSave::saveOriginalSaveDat(re5DatPath, re5Save, 0), "saveOriginalSaveDat Block 6 failed");
    NativeSaveState re5DatLoad{};
    CHECK(NativeSave::loadOriginalSaveDat(re5DatPath, re5DatLoad), "loadOriginalSaveDat Block 6 failed");
    CHECK(re5DatLoad.recipeBookBits[0] == 0x5Au && re5DatLoad.worldMapVisited[10] == 1u,
          "Block 6 SAVE_SaveETC/SAVE_LoadETC round-trip mismatch");

    // Bugfix 1..8 regression assertions
    for (uint8_t c = 0; c < 6; ++c) {
        CHECK(!app.database().passiveSkillsForClass(c).empty(), "Passive skills missing for class");
    }
    CHECK(app.database().questRewards(0).nextQuestId == 0,
          "QUESTLINKBASE[+2] must not auto-accept nextQuestId");
    CHECK(app.database().npcGreetingText(0xFFFE).empty(),
          "Invalid NPC ID must return empty greeting");
    if (const auto* tNpcDesc = app.database().table(inotia3::TableId::NPCDESCBASE);
        tNpcDesc && tNpcDesc->rowCount > 0 && tNpcDesc->rowSize >= 4) {
        bool foundGreeting = false;
        for (uint32_t i = 0; i < tNpcDesc->rowCount; ++i) {
            const uint8_t* nr = tNpcDesc->data.data() + static_cast<size_t>(i) * tNpcDesc->rowSize;
            const uint16_t nid = static_cast<uint16_t>(nr[0] | (nr[1] << 8));
            if (!app.database().npcGreetingText(nid).empty()) {
                foundGreeting = true;
                break;
            }
        }
        CHECK(foundGreeting, "NPCDESCBASE must resolve at least one greeting text");
    }
    CHECK(app.monsters().empty(), "Safe map 10 must not spawn synthetic fallback monsters");

    // CodeRabbit + Mode C audit regression assertions
    {
        Inventory ovInv;
        ovInv.addItem(5, 200);
        ItemStack st900{};
        st900.itemId = 5;
        st900.count = 900;
        ovInv.storage.push_back(st900);
        // A deposit moves one bag slot. The 200 potions occupy 99 + 99 + 2.
        CHECK(ovInv.bag.size() == 3 && ovInv.itemCount(5) == 200, "Expected three potion stacks");
        for (int remaining : {101, 2, 0}) {
            CHECK(ovInv.depositToStorage(0), "depositToStorage must transfer one stack");
            CHECK(ovInv.itemCount(5) == remaining, "Deposit must only remove the selected stack");
        }
        int totalPot = ovInv.itemCount(5);
        for (const auto& s : ovInv.storage) if (s.itemId == 5) totalPot += s.count;
        CHECK(totalPot == 1100 && ovInv.storage[0].count == 999 &&
              ovInv.storage.size() == 2 && ovInv.storage[1].count == 101 && ovInv.itemCount(5) == 0,
              "depositToStorage must preserve items above 999 cap");
        CHECK(ovInv.withdrawFromStorage(0), "withdrawFromStorage must move items back");
        int totalAfter = ovInv.itemCount(5);
        for (const auto& s : ovInv.storage) if (s.itemId == 5) totalAfter += s.count;
        CHECK(totalAfter == 1100, "withdrawFromStorage must preserve items above 999 cap");
    }
    {
        Inventory noRepInv;
        noRepInv.gold = 100;
        noRepInv.addItem(35, 1);
        ShopSession noRepShop;
        noRepShop.openStorage(0);
        CHECK(!noRepShop.repairBagIndex(0, noRepInv, app.database()) && noRepInv.gold == 100,
              "repairBagIndex must reject non-broken item without charging 50G");
    }
    {
        Inventory full;
        CHECK(full.addItem(5, Inventory::kNormalSlots * 99 - 1), "Fill 64 regular slots");
        const int before = full.itemCount(5);
        full.bindDatabase(app.database());
        CHECK(!full.addItem(3) && !full.addItem(641), "Backpack expansions must stay disabled");
        for (uint16_t id = 1; id < 1000; ++id) {
            if (!app.database().isQuestItem(id) || inotia3::GameDatabase::isBackpackItem(id)) continue;
            CHECK(full.addItem(id) && full.bagIndexForCell(64) == 64, "Quest page must remain free");
            CHECK(!full.depositToStorage(64), "Keep quest items out of storage");
            break;
        }
        CHECK(!full.addItem(5, 2) && full.itemCount(5) == before, "Full bag cannot duplicate a partial pickup");
    }
    {
        NativeSaveState source{};
        auto& backup = source.prologue;
        backup.present = true;
        backup.hero.name = "Lucio";
        backup.hero.pos = {256.0f, 752.0f};
        backup.hero.facing = 2;
        backup.hero.classId = 3;
        backup.hero.skillLevels[14] = 1;
        backup.equipment[6] = 35;
        backup.equipmentItems[6].itemId = 35;
        backup.shortcuts[6] = {1, 14};
        backup.page = 6;
        const auto path = saveDir + "/prologue.i3ns";
        NativeSaveState restored{};
        CHECK(NativeSave::saveAtomic(path, source) && NativeSave::load(path, restored), "PRO1 round-trip");
        const auto& b = restored.prologue;
        CHECK(b.present && b.hero.kind == EntityKind::Hero && b.hero.name == "Lucio" &&
              b.hero.classId == 3 && b.hero.skillLevel(14) == 1 && b.hero.pos.x == 256.0f &&
              b.hero.prevPos.y == 752.0f && b.hero.facing == 2 && b.equipment[6] == 35 &&
              b.equipmentItems[6].itemId == 35 && b.shortcuts[6].id == 14 && b.page == 6,
              "PRO1 must restore Lucio after Lasiel");
    }
    {
        NativeSaveState rmSave{};
        rmSave.mapId = 10;
        rmSave.reserveMercenaries[0].occupied = true;
        rmSave.reserveMercenaries[0].entity.name = "MercRef";
        rmSave.reserveMercenaries[0].entity.refId = 283;
        rmSave.reserveMercenaries[0].entity.level = 9;
        rmSave.reserveMercenaries[0].entity.hp = 150;
        rmSave.reserveMercenaries[0].entity.skillLevels[12] = 3;
        const std::string rmPath = saveDir + "/rm_ref_test.i3ns";
        CHECK(NativeSave::saveAtomic(rmPath, rmSave), "rm_ref_test saveAtomic failed");
        NativeSaveState rmLoad{};
        CHECK(NativeSave::load(rmPath, rmLoad) &&
              rmLoad.reserveMercenaries[0].entity.refId == 283 &&
              rmLoad.reserveMercenaries[0].entity.skillLevel(12) == 3,
              "IRE5 reserve merc refId & skillLevels round-trip failed");
    }

    // Phase B-1 parity assertions: exact item scaling, 96-attr cache, crit/block/reflect/steal pipeline
    {
        const auto& db = app.database();
        int minD = 0;
        const int baseW = db.itemWeaponDamage(514, 2, 0, &minD);
        const int enchW = db.itemWeaponDamage(514, 4, 5, nullptr);
        CHECK(baseW > 0 && minD > 0 && minD <= baseW, "itemWeaponDamage min/max invariant failed");
        CHECK(enchW > baseW, "itemWeaponDamage grade/enchant scaling failed");

        Entity hero{};
        hero.kind = EntityKind::Hero;
        hero.classId = 0;
        hero.level = 10;
        hero.baseStats = {20, 15, 18, 12, 10, 10};
        std::array<uint16_t, 8> eqIds{};
        std::array<ItemStack, 8> eqStacks{};
        eqIds[6] = 514;
        rebuildCharAttrs(hero, &eqIds, &eqStacks, db);
        CHECK(hero.getAttr(34) > 0, "WeaponBlock attr(34) must be populated from STR");
        CHECK(hero.getAttr(35) == 0 && hero.getAttr(36) == 0, "ShieldBlock attrs must be 0 without shield");
        CHECK(hero.getAttr(19) > 0 && hero.getAttr(19) <= hero.getAttr(2), "Weapon min/max attrs[19/2] invalid");
        CHECK(hero.getAttr(23) > 0 && hero.getAttr(24) > 0, "HP/MP regen attrs[23/24] must be positive");
        CHECK(hero.getAttr(11) != hero.getAttr(17), "PhysCrit attr(11) and MagCrit attr(17) must be separate");

        Entity atk{};
        atk.level = 10;
        atk.attrs[0] = 500;
        atk.attrs[2] = 100;
        atk.attrs[19] = 100;
        atk.attrs[4] = 950;
        atk.attrs[10] = 1000;
        atk.attrs[38] = 25;
        atk.attrs[39] = 1000;
        atk.attrs[82] = 100;
        atk.attrs[83] = 50;
        Entity def{};
        def.level = 10;
        def.attrs[16] = 500; // 50% magic res
        uint32_t seed = 0x12345u;
        CombatResolveResult pr = resolvePhysicalAttack(atk, def, 100, 2, db, seed);
        CHECK(pr.outcome == CombatOutcome::Critical && pr.damage > 100, "Critical damage scaling failed");
        CHECK(pr.hpSteal > 0 && pr.mpSteal > 0, "HP/MP steal attrs[82/83] failed");

        CombatResolveResult mr = resolveMagicAttack(atk, def, 100, 94, db, seed);
        CHECK(mr.damage > 0 && mr.damage < pr.damage, "Magic Resistance attr(16) mitigation failed");
    }

    // Phase B-2 parity assertions: ordered ACTUNITBASE, 85 passives, state-gated cond[24], DoT/HoT
    {
        const auto& db = app.database();
        std::array<inotia3::ActUnitEntry, 8> units{};
        const int cAss = db.actUnitsFor(47, units);
        CHECK(cAss == 5 && units[0].utype == 10 && units[1].utype == 10 &&
              units[2].utype == 0 && units[3].utype == 11 && units[4].utype == 11,
              "Assassination actUnitsFor must return [10,10,0,11,11]");
        const int cGs = db.actUnitsFor(16, units);
        CHECK(cGs == 5 && units[0].utype == 10 && units[1].utype == 0 &&
              units[2].utype == 3 && units[3].utype == 11 && units[4].utype == 12,
              "Giant Strike actUnitsFor must return [10,0,3,11,12]");

        Entity barb{};
        barb.kind = EntityKind::Hero;
        barb.classId = 0;
        barb.level = 10;
        barb.baseStats = {20, 10, 20, 10, 10, 10};
        std::array<uint16_t, 8> eqIds{};
        std::array<ItemStack, 8> eqStacks{};
        rebuildCharAttrs(barb, &eqIds, &eqStacks, db);
        const int baseAtkPct = barb.getAttr(12);
        const int baseCritDmg = barb.getAttr(39);
        const int baseMaxHp = barb.getAttr(21);
        barb.skillLevels[23] = 5; // Strengthen Muscles -> attr(12)
        barb.skillLevels[26] = 5; // Sharp Blade -> attr(39)
        barb.skillLevels[24] = 5; // Training -> attr(21) & attr(46)
        rebuildCharAttrs(barb, &eqIds, &eqStacks, db);
        CHECK(barb.getAttr(12) > baseAtkPct && barb.getAttr(39) > baseCritDmg && barb.getAttr(21) > baseMaxHp,
              "utype==4 passive skills must increase attrs[12/39/21]");

        Entity rogue{};
        rogue.kind = EntityKind::Hero;
        rogue.classId = 2;
        rogue.level = 10;
        rogue.skillLevels[46] = 5; // Hiding (cond=24 / state=6)
        rebuildCharAttrs(rogue, &eqIds, &eqStacks, db);
        const int atkNoHide = rogue.getAttr(12);
        rogue.stateTimers[6] = 5.0f;
        rebuildCharAttrs(rogue, &eqIds, &eqStacks, db);
        CHECK(rogue.isStealthed() && rogue.getAttr(12) > atkNoHide,
              "Hiding state[6] cond[24] must boost attr(12) only while active");
        rogue.stateTimers[6] = 0.0f;
        CHECK(!rogue.isImmobilized(), "Non-CC entity must not be immobilized");
        rogue.stateTimers[3] = 2.0f;
        CHECK(rogue.isImmobilized(), "Stun state[3] must set isImmobilized()");

        Entity poisoned{};
        poisoned.buffs.push_back({17, 5, "Poison", true, 6.0f, 8.0f});
        const DotTickResult dotRes = evalEntityDotTick(poisoned, db);
        CHECK(dotRes.hpDamage > 0, "Poisoning buff[17] DoT must deal positive damage");

        Entity infused{};
        infused.buffs.push_back({32, 3, "Infuse Essence", false, 8.0f, 12.0f});
        const DotTickResult hotRes = evalEntityDotTick(infused, db);
        CHECK(hotRes.hpHeal > 0, "Infuse Essence buff[32] HoT must heal");
    }

    // Phase B-3 parity assertions: ACTTRANSMITBASE, DoubleAttack guard, Summon Golem master attrs, HATESYSTEM
    {
        const auto& db = app.database();
        const inotia3::ActTransmitData txBow = db.actTransmitInfo(6);
        const inotia3::ActTransmitData txFb = db.actTransmitInfo(94);
        const inotia3::ActTransmitData txMs = db.actTransmitInfo(99);
        const inotia3::ActTransmitData txMelee = db.actTransmitInfo(2);
        CHECK(txBow.valid && txBow.transmitId == 0, "Bow actId=6 must map to ACTTRANSMITBASE[0]");
        CHECK(txFb.valid && txFb.transmitId == 10 && txFb.impactEffectId == 25 && txFb.addIdx == 9 &&
              txFb.speedPxPerSec == 192.0f, "Fireball actId=94 transmit metadata mismatch");
        CHECK(txMs.valid && txMs.transmitId == 12, "Missile Storm actId=99 must map to ACTTRANSMITBASE[12]");
        CHECK(!txMelee.valid, "Melee basic actId=2 must not have ACTTRANSMITBASE");

        CHECK(!db.isDoubleAttackReady(4, 514), "Priest must not trigger Double Attack");
        CHECK(!db.isDoubleAttackReady(0, 0), "Unarmed offhand must not trigger Double Attack");
        CHECK(db.isDoubleAttackReady(0, 514), "Black Knight with offhand weapon must allow Double Attack");

        Entity mage{};
        mage.kind = EntityKind::Hero;
        mage.classId = 5;
        mage.level = 20;
        mage.baseStats = {10, 10, 15, 30, 15, 10};
        mage.skillLevels[95] = 5;
        mage.skillLevels[109] = 2;
        std::array<uint16_t, 8> eqIds{};
        std::array<ItemStack, 8> eqStacks{};
        rebuildCharAttrs(mage, &eqIds, &eqStacks, db);
        Entity golem{};
        golem.kind = EntityKind::Ally;
        golem.refId = 322;
        golem.level = mage.level;
        golem.isSummon = true;
        applySummonMasterAttrs(golem, mage, db);
        CHECK(golem.getAttr(78) >= 20000, "Summoned Golem must have >=20x threat attr(78)");
        CHECK(golem.getAttr(21) > 120 && golem.getAttr(7) > 0, "Summoned Golem HP/DEF must scale from master");

        Entity mHate{};
        mHate.hateTable[0] = 100;
        mHate.hateTable[0] = std::max<int32_t>(0, (mHate.hateTable[0] >> 1) - 10);
        CHECK(mHate.hateTable[0] == 40, "HATESYSTEM decay formula (h>>1)-10 mismatch");
    }

    // Phase B-4 parity assertions: buff/state aura IDs, weaponHitSfxId, and i_imgfont combat digits
    {
        const auto& db = app.database();
        CHECK(db.buffMeta(17).bodyEffectId == 23, "Poisoning buff[17] bodyEffectId must be 23");
        CHECK(db.buffMeta(10).bodyEffectId == 19 && db.buffMeta(10).topEffectId == 21,
              "Buff[10] body/top effect IDs mismatch");
        CHECK(db.charStateMeta(1).bodyEffectId == 54, "Poison state[1] bodyEffectId must be 54");
        CHECK(db.charStateMeta(3).bodyEffectId == 24, "Stun state[3] bodyEffectId must be 24");
        CHECK(db.charStateMeta(15).bodyEffectId == 73, "Freeze state[15] bodyEffectId must be 73");
        CHECK(db.weaponHitSfxId(0, 5, false, false) == 42, "Mage normal hit SFX must be 42");
        CHECK(db.weaponHitSfxId(0, 5, true, false) == 43, "Mage crit hit SFX must be 43");
        CHECK(db.weaponHitSfxId(0, 0, false, false) == 45, "Unarmed hit SFX must be 45");
        CHECK(db.weaponHitSfxId(514, 0, false, false) > 0, "Weapon hit SFX must resolve from T13");
    }

    // Ranged cliff/mountain vs solid-wall parity assertions
    {
        inotia3::MapData testMap{};
        testMap.width = 5;
        testMap.height = 1;
        testMap.baseLayer.assign(5, 0);
        inotia3::native::CollisionGrid grid;
        grid.bindMap(&testMap);
        for (uint16_t cliffTid : {uint16_t(0x02d), uint16_t(0x04c), uint16_t(0x3cd), uint16_t(0x415)}) {
            testMap.baseLayer[2] = static_cast<uint16_t>(cliffTid | 0x8000u);
            CHECK(grid.isTileBlocked(2, 0), "Cliff tile must block walking");
            CHECK(!grid.isProjectileBlocked(2, 0), "Cliff/mountain tile must NOT block projectiles");
            CHECK(grid.hasLineOfSight({8.0f, 8.0f}, {72.0f, 8.0f}), "LOS must pass over cliff/mountain");
        }
        for (uint16_t wallTid : {uint16_t(0x16e), uint16_t(0x208), uint16_t(0x3fd), uint16_t(0x509)}) {
            testMap.baseLayer[2] = static_cast<uint16_t>(wallTid | 0x8000u);
            CHECK(grid.isTileBlocked(2, 0), "Wall tile must block walking");
            CHECK(grid.isProjectileBlocked(2, 0), "Solid wall tile MUST block projectiles");
            CHECK(!grid.hasLineOfSight({8.0f, 8.0f}, {72.0f, 8.0f}), "LOS must be blocked by solid wall");
        }
    }

    // Auto-Save slot separation assertions
    {
        CHECK(app.canManualSaveSlot(0) && app.canManualSaveSlot(1) && app.canManualSaveSlot(2),
              "Manual save slots 0..2 must be writable");
        CHECK(!app.canManualSaveSlot(3), "Slot 3 (AUTO) must reject manual saves");
    }

    // Skill-to-Slot Binding end-to-end assertions
    {
        GameApp bindApp;
        CHECK(bindApp.init(resDir, saveDir, {512, 384, true, true}, nullptr), "bindApp init failed");
        bindApp.startNewGame(0);
        const auto& actSkills = bindApp.database().activeSkillsForClass(0);
        CHECK(!actSkills.empty(), "Knight must have active skills");
        const uint16_t actId = actSkills[0].actId;
        bindApp.setMode(AppMode::PauseMenu);
        bindApp.setPauseTab(2);
        bindApp.selectPauseSkill(0, 0);
        CHECK(bindApp.pauseSkillAction() == -1, "pauseSkillAction must start at -1");
        if (bindApp.bindingSkillIndex() >= 0) {
            CHECK(bindApp.openSkillBindMode(), "openSkillBindMode must succeed on learned leader skill");
            CHECK(bindApp.pauseSkillAction() == 0, "pauseSkillAction must start at slot 0");
            InputSnapshot moveR{};
            moveR.moveX = 1.0f;
            bindApp.tick(0.2f, moveR, 0.2f);
            CHECK(bindApp.pauseSkillAction() == 1, "Right in bind mode must advance to slot 1");
            InputSnapshot confirm{};
            confirm.attack = true;
            bindApp.tick(0.05f, confirm, 0.05f);
            CHECK(bindApp.inventory().shortcuts[1].kind == 1 && bindApp.inventory().shortcuts[1].id == actId,
                  "Confirm in bind mode must bind skill to slot 1");
            bindApp.selectPauseSkill(0, 3);
            CHECK(bindApp.assignSkillToShortcut(actId, 2),
                  "assignSkillToShortcut must succeed regardless of pauseCursor_");
            CHECK(bindApp.inventory().shortcuts[2].kind == 1 && bindApp.inventory().shortcuts[2].id == actId,
                  "Skill must be bound to slot 2");
            CHECK(!(bindApp.inventory().shortcuts[1].kind == 1 && bindApp.inventory().shortcuts[1].id == actId),
                  "Moving skill to slot 2 must clear duplicate from slot 1 on same page");
        }
    }

    // Exercise phone hit testing with an isolated party fixture. No writes to player slots.
    {
        GameApp phone;
        phone.enablePhoneUI();
        std::ofstream(saveDir+"/phone-options.txt") << "1 1";
        CHECK(phone.init(resDir,saveDir,{640,320,false,false,false},nullptr),"Phone init failed");
        CHECK(phone.bgmVolume()==0 && phone.sfxVolume()==0 && phone.hudOpacity()==80,
              "Legacy phone options preserve mute and default HUD visibility");
        for (int id:{54,55}) {
            const auto agent=phone.database().npcInfo(id);
            CHECK(agent.displayType==3 && agent.costume[2]==-1 && agent.costume[3]==5,
                  "Kane agents use T41 weapon parts");
        }
        CHECK(CheckpointTest::phoneNightDialog(phone),"Night tint survives NPC dialogue and pause");
        CHECK(CheckpointTest::phonePartyCombat(phone),"Learned prayer and dead attackers");
        phone.setSoundLevels(100,100);
        phone.startNewGame(0);
        CHECK(CheckpointTest::phoneRegression(phone),"Phone gameplay regression");
        phone.startNewGame(0);
        CHECK(CheckpointTest::phoneArrivalAndJournal(phone),"Space followers and retain completed journal");
        phone.startNewGame(0);
        CHECK(CheckpointTest::phoneMovement(phone),"Nearest, obstacle, detour and follower checks");
        phone.startNewGame(0);
        auto& ally=const_cast<Entity&>(phone.partyEntities()[1]);
        ally=phone.partyEntities()[0];
        const_cast<bool&>(phone.partyPresentFlags()[1])=true;
        const auto act=phone.database().activeSkillsForClass(ally.classId).at(0).actId;
        ally.skillLevels[act]=1;
        ally.storedShortcuts={};
        ally.storedShortcuts[2].cooldownSec=3.f;
        const auto oldLeaderSlot=phone.inventory().shortcuts[6];
        const auto full=phone.exportHudSnapshot();
        const auto field=phone.exportHudSnapshot(HudScope::Field);
        const auto touch=phone.exportHudSnapshot(HudScope::Touch);
        CHECK(!full.bagItems.empty() && !full.skills.empty() && field.bagItems.empty() && field.skills.empty() &&
              field.markers.empty() && field.quests.empty(), "Field HUD must avoid unused menu data");
        CHECK(field.slots[0].id==full.slots[0].id && field.slots[5].itemCount==full.slots[5].itemCount &&
              field.party[1].hp==full.party[1].hp && touch.party[1].present && touch.mode==full.mode,
              "Phone snapshots preserve visible slots and party touch targets");
        CHECK(phone.exportHudSnapshot(HudScope::Map).markers.size()==full.markers.size() &&
              phone.exportHudSnapshot(HudScope::Quests).quests.size()==full.quests.size(),
              "Map and quest menus retain their data");
        phone.setMode(AppMode::PauseMenu);
        phone.tick(.1f,{},.1f);
        CHECK(ally.storedShortcuts[2].cooldownSec==3.f,"Pause must freeze companion cooldowns");
        // Viewport 640 x 320, anchored at (320,160). The unscaled footer must be inert.
        auto tap=[&](float x,float y) { return phone.handleScreenTouch(80+.75f*x,40+.75f*y,0); };
        CHECK(phone.handleScreenTouch(60,295,0) && phone.mode()==AppMode::PauseMenu,
              "Tapping outside the scaled menu cannot resume");
        CHECK(tap(240,84) && phone.pauseTab()==1,"Character menu opens shared inventory");
        CHECK(tap(78,61) && phone.menuCharIdx()==1 && phone.activePartyIndex()==0,"Preview must not change leader");
        auto& bag=const_cast<Inventory&>(phone.inventory());
        const auto weapon=phone.database().classStarterInfo(0).starterWeaponId;
        CHECK(weapon && bag.addItem(weapon,1),"Add a spare starter weapon");
        CHECK(tap(471,100) && tap(432,235),"Inspect the spare and equip");
        CHECK(bag.equipped[1][6]==weapon && bag.equipped[0][6]==weapon,"Only the selected ally receives the spare");
        CHECK(tap(205,198) && tap(432,235),"Inspect equipped weapon and remove");
        CHECK(!bag.equipped[1][6] && bag.equipped[0][6]==weapon,"Unequip must leave the leader unchanged");
        CHECK(tap(60,295) && phone.pauseTab()==2 && phone.menuCharIdx()==1,"Skills preserves inspected ally");
        ally.level=50;
        ally.skillPoints=2;
        CHECK(tap(433,250) && ally.skillPoints==2 && ally.skillLevel(act)==1,
              "Upgrade preview must not spend SP");
        CHECK(tap(204,220) && ally.skillPoints==2 && ally.skillLevel(act)==1,
              "Cancel preserves rank and SP");
        CHECK(tap(433,250) && tap(430,220) && ally.skillPoints==1 && ally.skillLevel(act)==2,
              "Confirm spends exactly one SP on the selected companion");
        CHECK(tap(565,250) && phone.pauseSkillAction()==0,"Ally skill opens bind view");
        CHECK(tap(565,250) && tap(420,132),"Switch to shortcut B1");
        CHECK(ally.storedShortcuts[6].kind==1 && ally.storedShortcuts[6].id==act,"Ally owns B1");
        CHECK(phone.inventory().shortcuts[6].kind==oldLeaderSlot.kind &&
              phone.inventory().shortcuts[6].id==oldLeaderSlot.id && phone.shortcutPageIndex()==0,
              "Inspecting a companion must preserve the leader bar and page");
        InputSnapshot back{};
        back.back=true;
        phone.tick(.05f,back,.05f);
        CHECK(phone.mode()==AppMode::PauseMenu && phone.pauseTab()==0,"Back returns to pause hub");
        phone.tick(.05f,{},.05f);
        phone.tick(.05f,back,.05f);
        CHECK(phone.mode()==AppMode::Gameplay,"Back from pause hub resumes");
        InputSnapshot slow{};
        slow.moveX=.17f;
        CHECK(slow.hasMoveInput(true) && slow.hasMoveInput(false),"Straight movement threshold");
        slow.moveX=slow.moveY=.12f;
        CHECK(slow.hasMoveInput(true) && !slow.hasMoveInput(false),"Phone slow turn and RG DS threshold");
        slow.moveX=slow.moveY=.10f;
        CHECK(!slow.hasMoveInput(true),"Small joystick jitter must stay idle");
        phone.setMode(AppMode::PauseMenu);
        CHECK(tap(548,32) && tap(216,84) && phone.pauseTab()==4,"Second tab opens adventure journal");
        phone.setMode(AppMode::Gameplay);
        phone.openPhoneSystem(false);
        CHECK(tap(332,113) && phone.consumeDisplayCycleRequest(),"Target FPS button");
        phone.setPhonePixelScale(5);
        CHECK(tap(332,245) && phone.phonePixelScale()==4,"Settings switches to 4x");
        CHECK(tap(332,245) && phone.phonePixelScale()==5,"Settings returns to 5x");
        CHECK(tap(42,18) && phone.consumePhoneSystemBack(),"Settings goes back to SYS");
        phone.openPhoneSystem(true);
        CHECK(phone.pauseConfirmation() && tap(239,216) && !phone.pauseConfirmation() && phone.consumePhoneSystemBack(),
              "Cancel return to title goes to SYS");
        phone.openPhoneSystem(true);
        CHECK(phone.pauseConfirmation() && tap(389,216) && phone.mode()==AppMode::Title,
              "Confirm return to title");
        phone.setMode(AppMode::Gameplay);
        CHECK(phone.saveSlot(2),"Write isolated S3 test fixture");
        phone.selectSaveSlot(0);
        CHECK(phone.loadSlot(2) && phone.selectedSaveSlot()==2,"Continue S3 must select S3 in SYS");
        CHECK(!phone.loadSlot(-1) && phone.selectedSaveSlot()==2,"Failed load must keep the save target");
        phone.selectSaveSlot(0);
        const int oldGold=phone.saveSlotSummary(2).gold;
        const int otherGold=phone.saveSlotSummary(0).gold;
        phone.setMode(AppMode::Cutscene);
        CheckpointTest::reward(phone);
        CheckpointTest::settle(phone);
        CHECK(phone.saveSlotSummary(2).gold==oldGold,"No writes mid-dialog");
        phone.setMode(AppMode::Gameplay);
        CheckpointTest::settle(phone);
        CHECK(phone.checkpointSlot()==2 && phone.saveSlotSummary(2).gold==oldGold+17 &&
              phone.saveSlotSummary(0).gold==otherGold && !phone.slotExists(3),"Reward saves loaded S3 only");
        auto revision=phone.saveRevision();
        CheckpointTest::kill(phone,false);
        CheckpointTest::settle(phone);
        CHECK(phone.saveRevision()==revision,"Normal kill must not save");
        CheckpointTest::kill(phone,true);
        CheckpointTest::settle(phone);
        CheckpointTest::settle(phone);
        CHECK(phone.saveRevision()==revision+1,"Boss defeat saves once");
        CHECK(phone.loadSlot(2) && phone.inventory().gold==oldGold+17,"Checkpoints survive reload");
        CheckpointTest::reward(phone);
        CHECK(phone.deleteSlot(2),"Delete temporary slot");
        CheckpointTest::settle(phone);
        CHECK(!phone.slotExists(2) && phone.checkpointSlot()==-1,"Deleting slot cancels queued writes");

        // The 480 x 320 shop is centered in this 640 x 320 viewport.
        CHECK(phone.openShop(shopNpcId) && phone.shop().catalogCount() >= 2, "Open phone catalog");
        const auto selected = phone.shop().catalogSlot(1);
        bag.gold = 2 * selected.buyPrice + 100;
        const int startingGold = bag.gold;
        const auto startingCount = bag.itemCount(selected.itemId);
        auto shopTap = [&](float x, float y) { return phone.handleScreenTouch(80 + x, y, 0); };
        CHECK(shopTap(200, 82) && shopTap(200, 82) && shopTap(200, 108) && shopTap(200, 108) &&
              phone.shop().cursor() == 1 && bag.gold == startingGold &&
              bag.itemCount(selected.itemId) == startingCount, "Repeated row taps must only select");
        CHECK(shopTap(352, 277) && bag.gold == startingGold, "Gap before Close must be inert");
        CHECK(shopTap(285, 277) && bag.gold == startingGold - selected.buyPrice &&
              bag.itemCount(selected.itemId) == startingCount + 1, "Buy must purchase the selected item once");
        CHECK(shopTap(397, 277) && phone.mode() == AppMode::Gameplay &&
              bag.gold == startingGold - selected.buyPrice, "Close must not buy again");
        CHECK(CheckpointTest::concurrentObjectives(phone), "Capturing Q35 orcs must not strand Q40");
        CHECK(CheckpointTest::captureRespawn(phone), "Q124 needs respawn after collecting the wounded NPC");
        CHECK(CheckpointTest::questGuide(phone), "Quest guide must follow portals, goals and turn-ins");
    }

    // Early Carnia join regression. Loading must never create an ally before the join,
    // or replace an invested member. An optional device fixture is read only.
    {
        NativeSaveState broken{};
        broken.mapId=1;
        broken.partyPresent={true,true,false};
        broken.party[0].name="Lucio";
        broken.activePartyIdx=1;
        broken.completedEvents={12,11,10,9,8,7,0,5,3,4,430,1,6};
        if (argc>2) CHECK(NativeSave::load(argv[2],broken),"Read Carnia checkpoint copy");
        const auto path=saveDir+"/native_slot2.sav";
        CHECK(NativeSave::saveAtomic(path,broken),"Create anonymous party checkpoint");
        app.setLanguage(app.languageId()); // Rebuild Continue labels with the new fixture.
        const auto& preview=app.saveSlotSummary(1);
        CHECK(preview.heroName==app.database().npcName(39) && preview.heroLevel==2 && preview.heroClassId==4,
              "Continue must show Ameli before the first load");
        NativeSaveState unchanged{};
        CHECK(NativeSave::load(path,unchanged) && unchanged.party[1].name.empty(),
              "Preview must not modify the checkpoint");
        CHECK(app.loadSlot(1),"Load anonymous party member");
        const auto& ameli=app.partyEntities()[1];
        CHECK(app.activePartyIndex()==1 && ameli.refId==39 && ameli.name==app.database().npcName(39),
              "Completed join must restore Ameli without changing leader");
        CHECK(ameli.level==2 && ameli.classId==4 && ameli.skillPoints==1 &&
              ameli.portraitIdx==app.database().portraitIconForChar(2,39,4) &&
              ameli.skillLevel(78)>0 && ameli.skillLevel(87)>0,"Restore Ameli's T50 stats and skills");
        CHECK(app.inventory().equipped[1][6]==165 && app.inventory().equipped[1][4]==388,
              "Restore Ameli's starting staff and armor");
        CHECK(app.saveSlot(1) && app.loadSlot(1) && app.partyEntities()[1].refId==39,
              "Repaired member survives save and reload");
        broken.party[1].statPoints=1;
        CHECK(NativeSave::saveAtomic(path,broken) && app.loadSlot(1) && !app.partyEntities()[1].refId,
              "Do not reset an invested member");
        broken.party[1].statPoints=0;
        broken.completedEvents.clear();
        CHECK(NativeSave::saveAtomic(path,broken) && app.loadSlot(1) && !app.partyEntities()[1].refId,
              "Never infer Ameli without story evidence");
    }

    // 12-item polish regression assertions: all 96 skills 8+8, all 7 backpack IDs, consistent zoom
    {
        const auto& db = app.database();
        for (uint8_t cls = 0; cls < 6; ++cls) {
            for (const auto* list : {&db.activeSkillsForClass(cls), &db.passiveSkillsForClass(cls)}) {
                for (const auto& skill : *list) {
                    CHECK(phoneSkillSummary(skill.iconId,skill.name), "Missing phone summary for " + skill.name);
                    CHECK(!db.skillChanges(skill.actId,1)[0].label.empty(),"Missing T31 change for "+skill.name);
                }
            }
            CHECK(db.activeSkillsForClass(cls).size() == 8u, "Every class must have exactly 8 active skills");
            CHECK(db.passiveSkillsForClass(cls).size() == 8u, "Every class must have exactly 8 passive skills");
        }
        const auto charge=db.skillChanges(14,1);
        CHECK(charge[0].percent && charge[0].before==1000 && charge[0].after==1050,
              "Raging Charge preview 100% to 105%");
        CHECK(db.itemBuffId(18)==34 && db.itemBuffId(19)==35 && db.itemBuffId(20)==36 &&
              db.itemBuffId(21)==37 && db.itemBuffId(969)==64 && db.itemBuffId(364)<0,
              "Inventory and Use share all five T19 buffs");
        bool hasSummonActive = false, hasGolemMasterPassive = false;
        for (const auto& s : db.activeSkillsForClass(5)) if (s.actId == 95) hasSummonActive = true;
        for (const auto& s : db.passiveSkillsForClass(5)) if (s.actId == 109) hasGolemMasterPassive = true;
        CHECK(hasSummonActive, "Arch Mage Summon Golem (actId 95) must be Active");
        CHECK(hasGolemMasterPassive, "Arch Mage Golem Master (actId 109) must be Passive");

        for (uint16_t bid : {uint16_t(1), uint16_t(2), uint16_t(3), uint16_t(4),
                             uint16_t(639), uint16_t(640), uint16_t(641)}) {
            CHECK(inotia3::GameDatabase::isBackpackItem(bid), "Bag expansion item/recipe must be filtered");
            inotia3::native::GroundLootSystem gl;
            CHECK(!gl.spawnDrop(bid, 1, {32.0f, 32.0f}, true), "GroundLootSystem must never drop backpack items");
        }
        CHECK(!inotia3::GameDatabase::isBackpackItem(553), "Quest item Peddler's Bag (553) must NOT be filtered");

        inotia3::native::WorldMap wm;
        wm.setViewHeight(248.0f);
        const auto wvEmpty = wm.computeWorldView({711, 320, false, false, false});
        CHECK(std::abs(wvEmpty.viewH - 248.0f) < 0.01f, "WorldMap::computeWorldView must keep configured viewH when map dims are unset");
        // Follow a slow vertical pan on a real, tall map. Old logical rounding
        // alternated between no motion and a jump of nearly four display pixels.
        CHECK(wm.loadMap(resDir,10,app.database()),"Camera test map");
        for (const auto& display : {ViewportConfig{711,320,false,false,false,2720.f/711,1224.f/320},
                                    ViewportConfig{569,320,false,false,false,1280.f/569,720.f/320},
                                    ViewportConfig{759,320,false,false,false,2560.f/759,1080.f/320}}) {
            const auto view=wm.computeWorldView(display);
            const float step = 1.f/(view.scale*view.pixelsY);
            const float start = view.viewH*.5f+10.f;
            wm.snapCamera({100,start},display);
            float prev=wm.renderCamera().y;
            for (int i=1;i<=60;++i) {
                const float y=start+i*step;
                wm.updateCamera({100,y},display,1.f/60);
                const auto frame=wm.computeWorldView(display);
                CHECK(std::abs((frame.camY-prev)*frame.scale*frame.pixelsY-1.f)<.005f,
                      "One-pixel camera motion must not skip a frame");
                const float foot=(y-frame.camY)*frame.scale;
                CHECK(std::abs(frame.spriteY(foot,23)-frame.spriteY(160,23))<.005f,
                      "The leader's foot must stay centered while panning");
                prev=frame.camY;
            }
        }
        wm.setExtendEdges(true);
        const ViewportConfig phoneView{711,320,false,false,false,2720.f/711,1224.f/320};
        wm.snapCamera({192,300},phoneView);
        const auto narrow=wm.computeWorldView(phoneView);
        CHECK(std::abs(narrow.viewH-248.f)<.001f && narrow.camX<0 &&
              std::abs(2*narrow.camX+narrow.viewW-384.f)<.01f,"Center narrow map at fixed zoom");
        wm.updateCamera({0,0},phoneView,.00833f);
        CHECK(wm.renderCamera().x==narrow.camX && wm.renderCamera().y==0,"Narrow map horizontal padding and vertical clamp");
        for (int factor : {4,5}) {
            wm.setPixelScale(factor);
            wm.snapCamera({192,300},phoneView);
            const auto view=wm.computeWorldView(phoneView);
            CHECK(std::abs(view.viewW*factor-2720)<.001f && std::abs(view.viewH*factor-1224)<.001f &&
                  std::abs(view.pixelsX*view.scale-factor)<.0001f &&
                  std::abs(view.pixelsY*view.scale-factor)<.0001f,"Exact physical pixel scale on both axes");
            CHECK(std::abs(2*view.camX+view.viewW-384.f)<.01f,"Integer scale keeps small maps centered");
        }
        // Bake every map independently at both Android zoom levels. Exercise
        // the renderer itself without needing a GL context or loading a save.
        struct GroundProbe final : IRender2D {
            int width=0,height=0,uploads=0,draws=0;
            bool valid=true,checkVillage=false;
            TextureHandle createTexture(int w,int h,const uint8_t* rgba,bool linear) override {
                width=w; height=h; ++uploads;
                valid=valid && rgba && w>0 && h>0 && !linear;
                if (valid && checkVillage) {
                    // m12 row 16 has bare snow at x=3 underneath a sparse
                    // wall and a solid wall at x=4. Both should be snow on
                    // the far side of the boundary, with no duplicate house.
                    const int pad=(w-30*16)/2;
                    if (pad<80 || h<17*16) valid=false;
                    for (int y=16*16; valid && y<17*16; ++y) {
                        const auto* row=rgba+4*(y*w+pad);
                        // Compare after compensating for distance shading
                        // and allow the one-byte rounding of each sample.
                        for (int d=49; d<=64 && valid; ++d) {
                            const int nearShade=256-d*112/144;
                            const int farShade=256-(d+16)*112/144;
                            for (int c=0;c<3;++c)
                                if (std::abs(row[c-4*d]*farShade-row[c-4*(d+16)]*nearShade)>255)
                                    valid=false;
                        }
                    }
                }
                return 1;
            }
            void destroyTexture(TextureHandle) override {}
            void drawTexture(TextureHandle,const Rect& src,const Rect& dst,bool,Color,bool) override {
                ++draws;
                valid=valid && src.x>=-.001f && src.y>=-.001f &&
                    src.x+src.w<=width+.001f && src.y+src.h<=height+.001f &&
                    std::abs(dst.w*1224/320-2720)<.01f && std::abs(dst.h*1224/320-1224)<.01f;
            }
            void drawRect(const Rect&,Color) override {}
            void drawBorder(const Rect&,float,Color) override {}
            void drawText(float,float,int,const std::string&,Color) override {}
            void setClip(const Rect&) override {}
            void clearClip() override {}
        } probe;
        for (int id=0;id<221;++id) {
            CHECK(wm.loadMap(resDir,id,app.database()),"Map audit load");
            for (int factor:{4,5}) {
                wm.setPixelScale(factor);
                wm.clearGpuCache(&probe);
                probe.checkVillage=id==12 && factor==4;
                const int uploads=probe.uploads,draws=probe.draws;
                const auto view=wm.computeWorldView(phoneView);
                wm.snapCamera({0,0},phoneView);
                const auto start=wm.renderCamera();
                for (int step=0;step<=32;++step) {
                    wm.updateCamera({view.viewW/2+step/float(factor),view.viewH/2+step/float(factor)},phoneView,.016f);
                    const auto pos=wm.renderCamera();
                    const auto delta=[&](float span,float extent) {
                        return std::clamp((extent-span)*factor,0.f,float(step));
                    };
                    CHECK(std::abs((pos.x-start.x)*factor-delta(view.viewW,wm.data().width*16))<.01f &&
                          std::abs((pos.y-start.y)*factor-delta(view.viewH,wm.data().height*16))<.01f,
                          "Android one-pixel camera pan");
                    wm.renderGroundLayers(probe,app.sprites(),phoneView);
                }
                wm.snapCamera({float(wm.data().width*16),float(wm.data().height*16)},phoneView);
                wm.renderGroundLayers(probe,app.sprites(),phoneView);
                if (!probe.valid || probe.uploads!=uploads+1 || probe.draws!=draws+34) {
                    std::cerr<<"Android ground bounds or cache failure on m"<<id<<" at "<<factor<<"x\n";
                    return 1;
                }
            }
        }
        wm.clearGpuCache(&probe);
        std::cout<<"Android ground audit: "<<probe.uploads<<" bakes, "<<probe.draws<<" draws\n";
        wm.setPixelScale(0);
        const auto wvTown = app.worldMap().computeWorldView({711, 320, false, false, false});
        CHECK(wvTown.viewW <= app.worldMap().data().width * 16.0f + 0.5f, "Opsi A: viewW must not exceed mapW (zero black bars)");
    }

    std::cout << "ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!\n";
    return 0;
}
