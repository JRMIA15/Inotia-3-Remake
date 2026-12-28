namespace {
bool isFortifyBook(uint16_t id) {
    return id==23 || id==24 || id==971 || id==972;
}
}

// A revealed dice roll spends the die. Other previews commit only on Apply.
bool GameApp::previewItemUse(int raw,int member) {
    const auto id=inventory_.bag[raw].itemId;
    const bool weapon=id==23 || id==971;
    const bool armor=id==24 || id==972;
    const bool awaken=id==665 || id==666 || id==719;
    const bool sealedBook=id==839 || (id>=974 && id<=979);
    if (!weapon && !armor && !awaken && !sealedBook && id!=838 &&
        id!=811 && id!=812 && id!=813 && id!=366 && id!=1075) return false;
    if (mode_!=AppMode::PauseMenu || pauseTab_!=1) {
        eventTipToast_="Use this item from Gear";
        eventTipTimer_=2;
        return true;
    }
    const auto& actor=party_[member];
    const auto num=[](int v){return std::to_string(v);};
    phoneItem_=true;
    use_={};
    use_.raw=raw;
    use_.member=member;
    use_.id=id;
    use_.seed=rngSeed_;
    eventTipToast_.clear();
    if (weapon || armor) {
        use_.description=weapon?"Fortify weapon by one level":"Fortify armor by one level";
        const int bagSize=static_cast<int>(inventory_.bag.size());
        int cell=-1;
        for (int i=0;i<bagSize+Inventory::kEquipSlots;++i) {
            const bool worn=i>=bagSize;
            auto item=worn?inventory_.equippedItems[member][i-bagSize]:inventory_.bag[i];
            if (worn) item.itemId=inventory_.equipped[member][i-bagSize];
            else if (inventory_.questSlot(item.itemId)) continue;
            else ++cell;
            if (!item.itemId || (!worn && item.count!=1) || db_.itemEquipSlot(item.itemId)<0 ||
                !(db_.itemClassFlags(item.itemId)&(weapon?2:4)) ||
                item.enchantLevel>=std::max<int>(1,db_.constBaseValue(7,15))) continue;
            use_.targets.push_back(i);
            const auto location=worn ? std::string(GameDatabase::equipSlotLabel(i-bagSize))+"  ":
                "Bag "+num(cell/Inventory::kBagPageSize+1)+" slot "+num(cell%Inventory::kBagPageSize+1)+"  ";
            use_.labels.push_back(location+formatItemDisplayName(item,db_));
        }
        if (use_.targets.empty()) use_.warning="No matching gear below the level cap.";
    } else if (awaken) {
        use_.description="Unlock a skill at rank 1";
        if (member==0) { use_.warning="Select a companion in Gear first."; return true; }
        for (const auto* skills:{&db_.activeSkillsForClass(actor.classId),&db_.passiveSkillsForClass(actor.classId)}) {
            for (const auto& s:*skills) {
                if (!s.actId || actor.skillLevel(s.actId) || actor.level<s.unlockLevel) continue;
                use_.targets.push_back(s.actId);
                use_.labels.push_back(s.name);
            }
        }
        if (use_.targets.empty()) use_.warning="No new skills available at this level.";
    } else if (id==811 || id==812) {
        // Port rule: redistribute the existing total. Chaos keeps the more
        // class-aligned of two rolls. Never reroll on reopening the dialog.
        const auto& b=actor.baseStats;
        const auto c=db_.classStarterInfo(actor.classId);
        const int weight[]={c.str,c.dex,c.vit,c.intel,c.men};
        const int total=b.str+b.dex+b.vit+b.intel+b.men;
        if (total<=5) { use_.warning="No points to redistribute."; return true; }
        int best=-1;
        for (int roll=0;roll<(id==812?2:1);++roll) {
            std::array<int,5> v{1,1,1,1,1};
            for (int n=5;n<total;++n) {
                use_.seed=use_.seed*1664525u+1013904223u;
                ++v[(use_.seed>>8)%5];
            }
            int score=0;
            for (int j=0;j<5;++j) score+=v[j]*weight[j];
            if (score>best) { best=score; use_.stats=v; }
        }
        if (!inventory_.removeBagIndex(raw,1)) {
            use_={};
            phoneItem_=false;
            return true;
        }
        rngSeed_=use_.seed;
        quests_.onItemChanged(id,inventory_.itemCount(id),db_,events_.completedEvents);
        queueCheckpoint();
        use_.targets.push_back(0);
    } else if (id==813) {
        use_.description="Sealed Dice";
        use_.warning="Unknown seal. Item kept.";
    } else if (sealedBook || id==838) {
        if (id>=974 && actor.classId!=id-974) {
            use_.warning="Select "+db_.className(id-974)+" in Gear first.";
            return true;
        }
        use_.result=id==838?665:366;
        use_.description="Open seal and receive";
        use_.targets.push_back(0);
        use_.labels.push_back(db_.itemName(use_.result));
    } else {
        use_.description="Grant 1 skill point to "+actor.name+"?";
        use_.targets.push_back(0);
    }
    return true;
}

void GameApp::applyItemUse() {
    const auto p=std::move(use_);
    use_={};
    phoneItem_=false;
    if (mode_!=AppMode::PauseMenu || pauseTab_!=1 || p.choice>=p.targets.size() ||
        p.member<0 || p.member>=3 || !partyPresent_[p.member] || p.raw<0) return;
    auto& actor=party_[p.member];
    if (p.id==811 || p.id==812) {
        auto& b=actor.baseStats;
        b.str=p.stats[0]; b.dex=p.stats[1]; b.vit=p.stats[2]; b.intel=p.stats[3]; b.men=p.stats[4];
        recomputePartyStats();
        eventTipToast_=actor.name+"  Base stats updated";
        eventTipTimer_=2;
        playSfxById(16);
        return;
    }
    if (p.raw>=int(inventory_.bag.size()) || inventory_.bag[p.raw].itemId!=p.id) return;
    Inventory next=inventory_;
    const int i=p.targets[p.choice];
    uint32_t seed=p.seed;
    std::string message=db_.itemName(p.id)+" used";
    const bool gear=isFortifyBook(p.id);
    if (gear) {
        const int slot=i-int(next.bag.size());
        if (i<0 || slot>=Inventory::kEquipSlots) return;
        auto& item=slot<0?next.bag[i]:next.equippedItems[p.member][slot];
        if (slot>=0) { item.itemId=next.equipped[p.member][slot]; item.count=1; }
        if (item.count!=1 || !(db_.itemClassFlags(item.itemId)&((p.id==23 || p.id==971)?2:4)) ||
            item.enchantLevel>=std::max<int>(1,db_.constBaseValue(7,15))) return;
        if (!item.hasCustomRoll()) item.grade=2;
        message=Inventory::enchantItem(item,db_,seed,p.id>=971)?"Fortified +"+std::to_string(item.enchantLevel):
            "Fortification failed. Reset to +0";
    }
    if (!next.removeBagIndex(p.raw,1)) return;
    if (p.result) {
        if (!next.addItem(p.result,1,&db_)) {
            eventTipToast_="Make room in the bag first"; eventTipTimer_=2;
            return;
        }
        message="Received "+db_.itemName(p.result);
    } else if (p.id==366 || p.id==1075) {
        ++actor.skillPoints;
        message=actor.name+" gained 1 skill point";
    } else if (!gear) {
        if (i<=0 || actor.skillLevel(i)) return;
        actor.skillLevels[i]=1;
        message="Unlocked "+p.labels[p.choice];
    }
    inventory_=std::move(next);
    rngSeed_=seed;
    quests_.onItemChanged(p.id,inventory_.itemCount(p.id),db_,events_.completedEvents);
    if (p.result) quests_.onItemChanged(p.result,inventory_.itemCount(p.result),db_,events_.completedEvents);
    recomputePartyStats();
    eventTipToast_=message;
    eventTipTimer_=2;
    playSfxById(16);
}
