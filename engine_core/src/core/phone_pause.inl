// Android touch menus. Included after the shared pause widgets in game_app.cpp.
namespace {
struct PhoneLayout {
    float w, left, top, rail, mid, right, end;
    explicit PhoneLayout(const ViewportConfig& vp)
        : w(std::clamp(vp.logicalW-32,480,660)), left(std::floor((vp.logicalW-w)*.5f)),
          top(std::floor((vp.logicalH-320)*.5f)), rail(std::floor(w*.18f)),
          mid(std::floor(w*.41f)), right(rail+mid+10), end(w-right-6) {}
    Rect at(float x,float y,float w,float h) const { return {left+x,top+y,w,h}; }
    // The 0.75 menu transform leaves room for the rim outside the content.
    // Compact pages use the original 480x320 input space, centered like nav().
    Rect frame(bool compact=false) const {
        const float width=compact?480.f:w;
        constexpr float rim=10;
        return at(std::floor((w-width)*.5f)-rim,-rim,width+2*rim,320+2*rim);
    }
    Rect climate() const { return at(w-249,269,226,36); }
    Rect option(int i) const { return at(23,49+i*44,w-46,40); }
    Rect fileAction(int i) const { return at(24+i*(w-40)/2,163,(w-56)/2,48); }
    Rect slotArrow(int dir) const { return at(dir<0?33:w-83,76,50,48); }
    Rect confirmPanel() const { return at(w/2-224,60,448,200); }
    Rect confirmAction(bool yes) const { return at(w/2+(yes?6:-204),199,198,44); }
    Rect back() const { return at(9,7,66,25); }
    Rect nav(int i) const { return at((w-480)/2+7+69*i,3,65,22); }
    Rect section(int i) const { return at(148+(w-156)*i/2,17,(w-156)/2-3,38); }
    Rect row(int i) const { return at(148,63+47*i,w-159,42); }
    Rect resume() const { return at(10,255,128,38); }
    Rect member(int i) const { return at(11+i*(rail-2)/3,46,(rail-2)/3-4,35); }
    Rect cell(int i) const { return at(rail+12+mid/2*(i%2),78+49*(i/2),mid/2-5,45); }
    Rect bagTab(int i) const {
        const float step=end/Inventory::kBagPages;
        return at(right+i*step,40,step-2,34);
    }
    Rect bag(int i) const { return at(right+end/4*(i%4),78+49*(i/4),end/4-4,45); }
    Rect item() const { return at(w/2-177,52,354,216); }
    Rect gearDetails() const { return at(w/2-167,105,334,106); }
    Rect action(int i) const { return at(w/2-166+112*i,216,107,40); }
    Rect pane(int i) const { return at(rail+12+mid*i/2,40,mid/2-5,33); }
    Rect more() const { return at(right,84,end,112); }
    Rect command(int i) const { return at(right+end*i/2,231,end/2-3,39); }
    Rect bind(int i) const { return at(right+end/3*(i%3),112+55*(i/3),end/3-3,52); }
    Rect footer(bool resume) const { return at(resume?w-91:7,279,84,35); }
};

void drawPhoneHeader(IRender2D& r,const PhoneLayout& l,const std::string& title) {
    phoneButton(r,l.nav(0),"< Menu");
    phoneButton(r,l.nav(1),"Gear");
    phoneButton(r,l.nav(2),"Skills");
    centerLabel(r,l.at((l.w-480)/2+215,1,139,26),title,brightGold);
}
constexpr int gearSlots[]={0,4,1,5,6,7,2,3};
constexpr int phoneRows[]={3,3};
constexpr int skillLinesPerPage=6;

std::string displayValue(int value,bool percent) {
    if (!percent) return std::to_string(value);
    const int n=std::abs(value);
    return (value<0?"-":"")+std::to_string(n/10)+(n%10 ? "."+std::to_string(n%10) : "")+"%";
}

bool phoneItemUsable(const GameDatabase& db,uint16_t id) {
    if (!pauseShowUse(id) || db.isQuestItem(id) || db.itemClassId(id)==30) return false;
    if (db.itemEquipSlot(id)>=0 || db.itemBuffId(id)>=0 || db.itemRecoverInfo(id).type ||
        db.isMercenarySoulItem(id) || db.isSkillBookItem(id) || db.isRecipeBookItem(id) ||
        isFortifyBook(id)) return true;
    switch (id) {
        case 347: case 647: case GameApp::kResurrectionScrollItemId:
        case 665: case 666: case 719: case 811: case 812: case 830: case 831:
        case 838: case 839: case 878: case 879: case 949: case 1075: case 1076: return true;
        default: return (id>=943 && id<=947) || (id>=974 && id<=979);
    }
}

std::string skillTargetHint(const ActSkillData& sk) {
    if (requiresEnemy(sk)) {
        const char* scope=sk.isAoe ? "Area" : "Enemy";
        return std::string(scope)+" / auto aim / "+std::to_string(int(skillReach(sk)))+" px"+
            (sk.condition==19 ? " / Bow or crossbow" : "");
    }
    if (sk.targetType==10) return "Requires an active golem";
    if (sk.targetType==4) return "Lowest HP ally";
    if (sk.targetType==5) return "Living party members";
    if (sk.condition==19) return "Self / bow or crossbow required";
    return "Self / no enemy needed";
}
} // namespace

void GameApp::drawSkillUpgrade(IRender2D& r) const {
    const PhoneLayout l(vp_);
    const auto& member=party_[upgrade_.member];
    const int lv=upgrade_.rank;
    const auto act=upgrade_.act;
    const auto& list=pauseSkillPane_ ? db_.passiveSkillsForClass(member.classId) :
                                      db_.activeSkillsForClass(member.classId);
    const auto it=std::find_if(list.begin(),list.end(),[&](const SkillInfo& s){return s.actId==act;});
    const auto box=l.confirmPanel();
    auto cell=[&](float x,float y,float w){return Rect{box.x+x,box.y+y,w,17};};
    phonePanel(r,box,true);
    if (it!=list.end()) drawSkillIconScaled(r,it->iconId,{box.x+14,box.y+10,30,30});
    centerLabel(r,cell(48,8,385),member.name+" / "+db_.actName(act),brightGold);
    centerLabel(r,cell(48,26,385),"Lv."+std::to_string(lv)+" -> "+std::to_string(lv+1)+
        "      SP "+std::to_string(member.skillPoints)+" -> "+std::to_string(member.skillPoints-1),warmText);
    divider(r,box.x+224,box.y+46,208);
    centerLabel(r,cell(14,49,248),"Skill effect",mutedText);
    centerLabel(r,cell(264,49,78),"Now",mutedText);
    centerLabel(r,cell(348,49,84),"Next",positiveInk);
    int row=0;
    auto compare=[&](const std::string& label,int before,int after,bool percent,bool cost=false) {
        const float y=66+row++*17;
        centerLabel(r,cell(14,y,248),label,warmText);
        centerLabel(r,cell(264,y,78),lv ? displayValue(before,percent) : "-",mutedText);
        centerLabel(r,cell(348,y,84),displayValue(after,percent),
                    lv && before==after ? warmText : cost ? brightGold : positiveInk);
    };
    for (const auto& change:upgrade_.rows) if (!change.label.empty())
        compare(change.label,change.before,change.after,change.percent,change.penalty);
    if (it!=list.end() && !it->isPassive)
        compare("MP cost",db_.evalActManaCost(act,std::max(1,lv)),db_.evalActManaCost(act,lv+1),false,true);
    phoneButton(r,l.confirmAction(false),phoneTouch()?"Cancel":"B Cancel");
    phoneButton(r,l.confirmAction(true),phoneTouch()?"Spend 1 SP":"A Spend 1 SP",true);
}

void GameApp::openPhoneSystem(bool returnToTitle) {
    if (!phoneUi_ || mode_!=AppMode::Gameplay) return;
    setMode(AppMode::PauseMenu);
    openPhonePage(5);
    pauseCursor_=returnToTitle ? 3 : 2;
    activateSystemRow();
}

void GameApp::openPhonePage(int tab) {
    upgrade_={};
    stagedStats_={};
    bookDrag_={};
    phoneHome_ = tab < 0;
    use_={};
    phoneItem_ = pauseDetailOpen_ = pauseMercPickerOpen_ = false;
    phoneTextPage_ = pauseSkillPane_ = pauseBagPage_ = pauseQuestScroll_ = 0;
    pauseSkillAction_ = -1;
    systemPage_ = SystemPage::Root;
    setPauseTab(std::max(0,tab));
    pauseCursor_ = tab == 3 ? menuCharIdx_ : 0;
    if (tab >= 0) phoneSection_ = tab == 3 || tab == 4 ? 1 : 0;
    playSfxById(0);
}

// The same preview supplies the highlights, the hit candidates and Apply.
bool GameApp::moveBook(float x,float y,int action) {
    const PhoneLayout l(vp_);
    const int raw=bookDrag_.raw;
    bookDrag_.pointer={x,y};
    if (action==1) return true;
    bookDrag_={};
    if (action==2 && use_.raw==raw && use_.member==menuCharIdx_ &&
        raw>=0 && raw<int(inventory_.bag.size()) && inventory_.bag[raw].itemId==use_.id) {
        int target=-1;
        for (int i=0;i<Inventory::kBagPageSize;++i)
            if (l.bag(i).contains(x,y))
                target=inventory_.bagIndexForCell(pauseBagPage()*Inventory::kBagPageSize+i);
        for (int i=0;i<Inventory::kEquipSlots;++i)
            if (l.cell(i).contains(x,y)) target=int(inventory_.bag.size())+gearSlots[i];
        if (target==raw) {
            use_={}; // A tap opens the ordinary details and target picker.
            return true;
        }
        const auto match=std::find(use_.targets.begin(),use_.targets.end(),target);
        if (match!=use_.targets.end()) {
            use_.choice=size_t(match-use_.targets.begin());
            return true;
        }
        if (target>=0) {
            eventTipToast_="Choose matching gear below the level cap";
            eventTipTimer_=2;
        }
    }
    use_={};
    phoneItem_=false;
    return true;
}

bool GameApp::touchPhonePause(float x, float y) {
    const PhoneLayout l(vp_);
    auto hit = [&](Rect b) { return b.contains(x,y); };
    if (!phoneHome_ && pauseTab_==5 && !dropCount_) {
        const bool slots=systemPage_==SystemPage::Slots;
        if (pauseDetailOpen_) {
            if (hit(l.confirmAction(false))) {
                pauseDetailOpen_=false;
                if (systemPage_==SystemPage::Root) { phoneSystemBack_=true; setMode(AppMode::Gameplay); }
            } else if (hit(l.confirmAction(true))) activateSystemRow();
            return true;
        }
        if (systemPage_==SystemPage::Settings && hit(l.climate())) {
            climate_=!climate_; savePhoneOptions(); return true;
        }
        if(hit(l.back())) { phoneSystemBack_=true; setMode(AppMode::Gameplay); }
        else if(systemPage_!=SystemPage::Settings && hit(l.footer(true))) setMode(AppMode::Gameplay);
        else if(slots) {
            for (int dir : {-1,1}) if(hit(l.slotArrow(dir))) {
                selectSaveSlot((pauseSaveSlot_+dir+visibleSaveSlots())%visibleSaveSlots());
                playSfxById(0);
                return true;
            }
            for(int i=0;i<2;++i) if(hit(l.fileAction(i))) {
                if(i==0?!canManualSaveSlot(pauseSaveSlot_):!slotExists(pauseSaveSlot_)) return true;
                pauseCursor_=i;
                activateSystemRow();
                return true;
            }
        } else {
            for(int i=0;i<systemRowCount();++i) if(hit(l.option(i))) {
                pauseCursor_=i;
                activateSystemRow();
                break;
            }
        }
        return true;
    }
    if (pauseConfirmation() || pauseMercPickerOpen_) return false;
    if (phoneHome_) {
        if (hit(l.resume())) setMode(AppMode::Gameplay);
        for (int i=0;i<2;++i) if (hit(l.section(i))) {
            phoneSection_=i;
            playSfxById(0);
            return true;
        }
        for (int i=0;i<phoneRows[phoneSection_];++i) if (hit(l.row(i))) {
            if (phoneSection_==0) {
                constexpr int tabs[]={1,2,0};
                openPhonePage(tabs[i]);
            } else if (phoneSection_==1) {
                if (i==2) openWorldMap();
                else openPhonePage(i==0 ? 4 : 3);
            }
            return true;
        }
        return true;
    }
    const int ci=menuCharIdx_;
    if (ci<0 || ci>=3 || !partyPresent_[ci]) {
        setMenuCharIdx(activePartyIdx_);
        openPhonePage(-1);
        return true;
    }
    const auto& m=party_[ci];
    if (phoneItem_ && use_.raw>=0) {
        if (hit(l.action(0)) || !hit(l.item())) { use_={}; phoneItem_=false; }
        else if (hit(l.action(1)) && use_.targets.size()>1)
            use_.choice=(use_.choice+1)%use_.targets.size();
        else if (hit(l.action(2)) && !use_.targets.empty()) applyItemUse();
        return true;
    }
    if (phoneItem_) {
        const int raw=pauseDetailOpen_ ? inventory_.bagIndexForCell(pauseCursor_) : -1;
        const auto id=raw>=0 ? inventory_.bag[raw].itemId :
            (!pauseDetailOpen_ && pauseCursor_>=0 && pauseCursor_<8 ? inventory_.equipped[ci][pauseCursor_] : 0);
        if (!id || hit(l.action(0)) || !hit(l.item())) phoneItem_=false;
        else if (hit(l.gearDetails()) && db_.itemEquipSlot(id)>=0) {
            ++phoneTextPage_;
        } else if (hit(l.action(1)) && raw>=0 && !db_.isQuestItem(id)) {
            phoneItem_=false;
            adjustDropCount(1);
        } else if (hit(l.action(2)) && phoneItemUsable(db_,id)) {
            if (raw>=0 && db_.itemEquipSlot(id)>=0 &&
                !db_.canEquipItem(id,m.level,m.classId,nullptr,preferredEquipSlot(ci,id))) return true;
            phoneItem_=false;
            if (raw>=0) useOrEquipBagIndexForChar(raw,ci);
            else unequipFromPause(ci,pauseCursor_);
        }
        return true;
    }
    if (pauseTab_==4 && pauseDetailOpen_) return false;
    if (pauseTab_!=1 && pauseTab_!=2) {
        for (int i=0;i<3;++i) if (hit(l.nav(i))) {
            openPhonePage(i==0 ? -1 : i);
            return true;
        }
        return false;
    }
    if (hit(l.back())) {
        if (pauseSkillAction_>=0) pauseSkillAction_=-1;
        else openPhonePage(-1);
        return true;
    }
    if (hit(l.footer(false))) { openPhonePage(3-pauseTab_); return true; }
    if (hit(l.footer(true))) { setMode(AppMode::Gameplay); return true; }
    for (int i=0;i<3;++i) if (partyPresent_[i] && hit(l.member(i))) {
        setMenuCharIdx(i);
        if (pauseTab_==2) selectPauseSkill(pauseSkillPane_,0);
        phoneTextPage_=0;
        playSfxById(0);
        return true;
    }
    if (pauseTab_==1) {
        for (int i=0;i<8;++i) if (hit(l.cell(i))) {
            phoneTextPage_=0;
            selectEquipSlot(gearSlots[i]);
            phoneItem_=inventory_.equipped[ci][gearSlots[i]]!=0;
        }
        for (int i=0;i<Inventory::kBagPages;++i) if (hit(l.bagTab(i))) selectPauseBag(i);
        for (int i=0;i<Inventory::kBagPageSize;++i) if (hit(l.bag(i))) {
            pauseBagPage_=pauseBagPage();
            pauseCursor_=pauseBagPage_*Inventory::kBagPageSize+i;
            pauseDetailOpen_=true;
            const int raw=inventory_.bagIndexForCell(pauseCursor_);
            phoneTextPage_=0;
            phoneItem_=raw>=0;
            if (raw>=0 && isFortifyBook(inventory_.bag[raw].itemId)) {
                previewItemUse(raw,ci);
                bookDrag_={raw,{x,y}};
            }
        }
        return true;
    }
    const auto& skills=pauseSkillPane_ ? db_.passiveSkillsForClass(m.classId) : db_.activeSkillsForClass(m.classId);
    if (pauseSkillAction_>=0) {
        if (hit(l.command(0))) pauseSkillAction_=-1;
        else if (hit(l.command(1))) phoneBindPage_=6-phoneBindPage_;
        else if (bindingSkillIndex()>=0)
            for (int i=0;i<6;++i) if (hit(l.bind(i))) assignSkillToShortcut(skills[pauseCursor_].actId,i);
        return true;
    }
    for (int i=0;i<2;++i) if (hit(l.pane(i))) {
        selectPauseSkill(i,0);
        phoneTextPage_=0;
        return true;
    }
    for (int i=0;i<std::min(8,int(skills.size()));++i) if (hit(l.cell(i))) {
        selectPauseSkill(pauseSkillPane_,i);
        phoneTextPage_=0;
        return true;
    }
    if (pauseCursor_>=0 && pauseCursor_<int(skills.size())) {
        const auto& sk=skills[pauseCursor_];
        if (hit(l.command(0))) requestSkillUpgrade(ci,sk.actId);
        else if (hit(l.command(1)) && !sk.isPassive) openSkillBindMode();
        else if (hit(l.more())) {
            const int pages=std::max(1,(int(tomeLines_.size())+skillLinesPerPage-1)/skillLinesPerPage);
            phoneTextPage_=(phoneTextPage_+1)%pages;
        }
    }
    return true;
}

bool GameApp::renderPhonePause(IRender2D& r) const {
    if (dropCount_>0 || (!phoneHome_ && pauseTab_!=1 && pauseTab_!=2 && pauseTab_!=5)) return false;
    const PhoneLayout l(vp_);
    const int ci=menuCharIdx_>=0 && menuCharIdx_<3 && partyPresent_[menuCharIdx_] ? menuCharIdx_ : activePartyIdx_;
    const auto& m=party_[ci];
    const auto number=[](int v) { return std::to_string(v); };
    if (!phoneHome_ && pauseTab_==5) {
        const bool slots=systemPage_==SystemPage::Slots;
        const bool root=systemPage_==SystemPage::Root;
        const auto& save=saveSlotSummary(pauseSaveSlot_);
        const std::string slot=pauseSaveSlot_==kAutoSaveSlot?"Auto":"S"+number(pauseSaveSlot_+1);
        const std::string info=save.exists?save.heroName+" Lv."+number(save.heroLevel)+"   /   "+
            db_.mapName(static_cast<uint16_t>(save.mapId)):"Empty slot";
        if (pauseDetailOpen_) {
            const Rect box=l.confirmPanel();
            phonePanel(r,box,true);
            phoneGlyph(r,root?phone_art::Gate:phone_art::Tome,box.x+box.w/2-13,box.y+16);
            centerLabel(r,{box.x,box.y+47,box.w,26},root?"Return to title?":
                (pauseCursor_==0?"Overwrite ":"Load ")+slot+"?",brightGold,2);
            divider(r,box.x+box.w/2,box.y+79,box.w*.42f);
            centerLabel(r,{box.x+8,box.y+88,box.w-16,18},root?"Unsaved progress will be lost.":info,
                        root?dangerInk:warmText);
            centerLabel(r,{box.x+10,box.y+107,box.w-20,18},root?"Your saved slots will stay intact.":
                (pauseCursor_==0?"This replaces the previous save.":"Unsaved progress will be lost."),mutedText);
            phoneButton(r,l.confirmAction(false),"Cancel");
            phoneButton(r,l.confirmAction(true),root?"Return to title":pauseCursor_==0?"Overwrite":"Load",false,true,true);
            return true;
        }
        phonePanel(r,l.frame());
        phoneButton(r,l.back(),"< Back");
        centerLabel(r,l.at(82,9,l.w-164,24),slots?"Save / Load":root?"System":"Settings",brightGold,2);
        divider(r,l.left+l.w/2,l.top+44,l.w*.45f);
        if (slots) {
            phoneInset(r,l.at(23,59,l.w-46,82));
            centerLabel(r,l.at(30,70,l.w-60,22),"Slot "+slot,brightGold,2);
            centerLabel(r,l.at(30,101,l.w-60,19),info,warmText);
            phoneButton(r,l.slotArrow(-1),"<");
            phoneButton(r,l.slotArrow(1),">");
            phoneButton(r,l.fileAction(0),"Save",pauseCursor_==0,canManualSaveSlot(pauseSaveSlot_));
            phoneButton(r,l.fileAction(1),"Load",pauseCursor_==1,save.exists);
            centerLabel(r,l.at(12,222,l.w-24,28),canManualSaveSlot(pauseSaveSlot_)?
                "Choose a slot with the arrows.":"Auto-save is read only.",mutedText);
        } else {
            const std::string labels[]={"Game speed","Frame rate","Language","Sound","Pixel scale"};
            const std::string values[]={number(gameSpeed_)+"x",number(targetFps_)+" FPS",
                languageId_?"Francais":"English","BGM / SFX",number(phonePixelScale())+"x"};
            const char* roots[]={"Save / Load","Help","Settings","Return to title"};
            constexpr phone_art::Glyph icons[]={phone_art::Spark,phone_art::Gear,phone_art::Globe,phone_art::Audio,phone_art::Scale};
            for(int i=0;i<systemRowCount();++i) {
                const auto b=l.option(i);
                phoneButton(r,b,"",i==pauseCursor_);
                phoneGlyph(r,icons[i],b.x+11,b.y+6);
                const std::string label=root?roots[i]:labels[i];
                r.drawText(b.x+54,b.y+12,2,label,{34,16,9,255});
                r.drawText(b.x+54,b.y+11,2,label,warmText);
                if(!root) {
                    const Rect value{b.x+b.w-163,b.y+6,128,26};
                    phoneInset(r,value);
                    centerLabel(r,value,values[i],brightGold,2);
                }
                r.drawText(b.x+b.w-24,b.y+11,2,">",brightGold);
            }
        }
        if(!root && !slots) {
            const std::string rate=renderFps_ ? number(renderFps_)+" FPS" : "Measuring...";
            centerLabel(r,l.at(20,269,l.w-280,36),"Rendering   "+rate,brightGold);
            phoneButton(r,l.climate(),climate_?"Day / weather ON":"Day / weather OFF",climate_);
        } else phoneButton(r,l.footer(true),"Resume >");
        return true;
    }
    const Rect screen{0,0,float(vp_.logicalW),float(vp_.logicalH)};
    phonePanel(r,l.frame());
    const Rect portrait=phoneHome_ ? l.at(10,56,128,187) : l.at(7,40,l.rail,230);
    phoneInset(r,portrait);
    const float cx=portrait.x+portrait.w*.5f, base=portrait.y+portrait.h-66;
    const auto cs=getPartySprite(r,ci,0,0,0);
    const float horizon=portrait.y+(phoneHome_ ? 4.f : 44.f);
    phoneScenery(r,{portrait.x+3,horizon,portrait.w-6,base-horizon+3});
    divider(r,cx,base+4,portrait.w*.44f);
    phoneTrim(r,portrait);
    if (cs.tex && cs.w>0 && cs.h>0) {
        const float reach=std::max({1.f,float(cs.ax),float(cs.w-cs.ax)});
        const float scale=std::min({3.f,(portrait.w-8)/(2*reach),106.f/cs.h});
        const auto shadow=getSheetTex(r,sprites_.shadowSprite());
        if (shadow) r.drawTexture(shadow,{0,0,16,12},{cx-20,base-8,40,16},false,{255,255,255,160});
        r.drawTexture(cs.tex,{0,0,float(cs.w),float(cs.h)},
                      {std::round(cx-cs.ax*scale),std::round(base-cs.ay*scale),std::round(cs.w*scale),std::round(cs.h*scale)},
                      false,{255,255,255,255});
    }
    centerLabel(r,{portrait.x,base+6,portrait.w,20},m.name,brightGold,m.name.size()*12+14<=portrait.w?2:1);
    centerLabel(r,{portrait.x,base+27,portrait.w,17},db_.className(m.classId),warmText);
    centerLabel(r,{portrait.x,base+44,portrait.w,16},"Lv."+number(m.level),mutedText);
    if (phoneHome_) {
        centerLabel(r,l.at(10,15,128,35),"PAUSED",brightGold,2);
        divider(r,l.left+74,l.top+48,50);
        phoneButton(r,l.resume(),"Resume >",true);
        const char* sections[]={"Character","Adventure"};
        for (int i=0;i<2;++i) {
            const auto b=l.section(i);
            phoneButton(r,b,sections[i],i==phoneSection_);
            if(i==phoneSection_) divider(r,b.x+b.w/2,b.y+b.h-6,b.w*.33f);
        }
        const char* labels[][3]={{"Inventory & Equipment","Skills","Status"},
                                 {"Quest journal","Party & reserves","World map"}};
        for (int i=0;i<phoneRows[phoneSection_];++i) {
            Rect b=l.row(i);
            phoneButton(r,b,"");
            phoneInset(r,{b.x+6,b.y+5,33,32});
            phoneGlyph(r,static_cast<phone_art::Glyph>(phoneSection_*3+i),b.x+10,b.y+8);
            const char* label=labels[phoneSection_][i];
            const int sc=(b.w-75>=12.f*std::strlen(label))?2:1;
            r.drawText(b.x+49,b.y+22-4*sc,sc,label,{32,15,10,255});
            r.drawText(b.x+49,b.y+20-4*sc,sc,label,warmText);
            r.drawText(b.x+b.w-23,b.y+13,2,">",brightGold);
        }
        {
            divider(r,l.left+148+(l.w-159)/2,l.top+215,(l.w-180)/2);
            const auto info=l.at(148,230,l.w-159,64);
            phoneInset(r,info);
            const float half=info.w*.5f;
            centerLabel(r,{info.x,info.y+6,half,17},"Location",mutedText);
            centerLabel(r,{info.x,info.y+24,half,32},map_.mapName(),brightGold,
                        12*map_.mapName().size()+22<=half?2:1);
            r.drawRect({info.x+half,info.y+10,1,info.h-20},brass);
            centerLabel(r,{info.x+half,info.y+6,half,17},"Gold",mutedText);
            centerLabel(r,{info.x+half,info.y+24,half,32},number(inventory_.gold)+" G",brightGold,2);
        }
        return true;
    }
    const bool gear=pauseTab_==1;
    phoneButton(r,l.back(),"< Back");
    centerLabel(r,l.at(78,4,l.w-156,28),gear?"Inventory & Equipment":"Skills",brightGold,2);
    centerLabel(r,l.at(l.w-80,5,75,26),gear ? number(inventory_.gold)+" G" : number(m.skillPoints)+" SP",brightGold);
    divider(r,l.left+l.w/2,l.top+34,l.w*.49f);
    for (int i=0;i<3;++i) if (partyPresent_[i]) {
        const auto& member=party_[i];
        const Rect b=l.member(i);
        phoneButton(r,b,"",i==ci);
        const RgbaImage* sheet=nullptr;
        PngiRecord piece{};
        if (sprites_.getMiniPortraitSlice(member.portraitIdx,sheet,piece) && sheet && piece.w && piece.h) {
            const auto tex=getSheetTex(r,*sheet);
            const float fit=std::min((b.w-10)/piece.w,(b.h-10)/piece.h);
            const float w=piece.w*fit, h=piece.h*fit;
            if (tex) r.drawTexture(tex,{float(piece.x),float(piece.y),float(piece.w),float(piece.h)},
                {b.x+(b.w-w)/2,b.y+b.h-6-h,w,h},false,{255,255,255,255});
        } else centerLabel(r,b,member.name,warmText);
    }
    phoneButton(r,l.footer(false),gear?"Skills":"Gear");
    phoneButton(r,l.footer(true),"Resume >");
    auto footer=l.at(94,280,l.w-188,32);
    auto cellLabel=[&](Rect b,const std::string& title,const std::string& sub,Color color) {
        const size_t chars=static_cast<size_t>((b.w-41)/6);
        const auto name=pauseLabel(title,chars);
        r.drawText(b.x+34,b.y+12,1,name,{26,13,8,255});
        r.drawText(b.x+34,b.y+11,1,name,color);
        r.drawText(b.x+34,b.y+27,1,pauseLabel(sub,chars),{227,207,172,255});
    };
    if (gear) {
        const int page=pauseBagPage(), first=page*Inventory::kBagPageSize;
        const bool quest=page==Inventory::kBagPages-1;
        centerLabel(r,l.at(l.rail+10,40,l.mid-4,34),"Gear    ATK "+number(m.stats.physDmg)+"   DEF "+number(m.stats.physDef),brightGold);
        const auto ui=getSheetTex(r,sprites_.ui1Sheet());
        auto candidate=[&](int target) {
            return bookDrag_.raw>=0 && std::find(use_.targets.begin(),use_.targets.end(),target)!=use_.targets.end();
        };
        for (int i=0;i<8;++i) {
            const auto b=l.cell(i);
            const int slot=gearSlots[i];
            const auto id=inventory_.equipped[ci][slot];
            const bool valid=candidate(int(inventory_.bag.size())+slot);
            phoneButton(r,b,"",valid || (!pauseDetailOpen_ && slot==pauseCursor_),id && (bookDrag_.raw<0 || valid));
            const Rect icon{b.x+7,b.y+10,23,23};
            if (id) drawItemIconScaled(r,id,icon);
            else if (ui) r.drawTexture(ui,{394.f+35*(slot%2),2.f+35*(slot/2),32,32},icon,false,{240,206,153,180});
            cellLabel(b,GameDatabase::equipSlotLabel(slot),id?db_.itemName(id):"Empty",id?brightGold:warmText);
        }
        for (int i=0;i<Inventory::kBagPages;++i)
            phoneButton(r,l.bagTab(i),i==Inventory::kBagPages-1?"Quest":"Bag "+number(i+1),page==i);
        for (int i=0;i<Inventory::kBagPageSize;++i) {
            const Rect b=l.bag(i);
            const int raw=inventory_.bagIndexForCell(first+i);
            const bool valid=candidate(raw);
            phoneButton(r,b,"",valid || (pauseDetailOpen_ && first+i==pauseCursor_),
                        raw>=0 && (bookDrag_.raw<0 || valid || raw==bookDrag_.raw));
            if (raw<0) {
                r.drawRect(insetRect(b,3),{17,22,30,255});
                r.drawBorder(insetRect(b,5),1,{44,53,62,255});
                continue;
            }
            r.drawRect(insetRect(b,4),{8,14,24,88});
            const auto& item=inventory_.bag[raw];
            drawItemIconScaled(r,item.itemId,{b.x+(b.w-32)/2,b.y+6,32,32});
            if (item.count>1) {
                Rect qty{b.x+b.w-31,b.y+b.h-18,26,12};
                r.drawRect(qty,{20,13,8,235});
                centerLabel(r,qty,"x"+number(item.count),warmText);
            }
        }
        const auto capacity=quest?Inventory::kQuestSlots:Inventory::kNormalSlots;
        if (bookDrag_.raw>=0) {
            const auto pos=bookDrag_.pointer;
            centerLabel(r,footer,use_.targets.empty()?use_.warning:"Drop on gold gear to preview",brightGold);
            drawItemIconScaled(r,use_.id,{pos.x-16,pos.y-36,32,32});
            return true;
        }
        centerLabel(r,footer,unequipErrorTime_>0?"Inventory full":number(inventory_.usedSlots(quest))+
            " / "+number(capacity)+" slots used    Tap an item for details",unequipErrorTime_>0?dangerInk:mutedText);
        if (phoneItem_) {
            r.drawRect(screen,{8,5,3,183});
            drawPhoneItem(r,ci,l.item());
        }
        return true;
    }

    phoneButton(r,l.pane(0),"Active",!pauseSkillPane_);
    phoneButton(r,l.pane(1),"Passive",pauseSkillPane_);
    const auto& skills=pauseSkillPane_ ? db_.passiveSkillsForClass(m.classId) : db_.activeSkillsForClass(m.classId);
    for (int i=0;i<std::min(8,int(skills.size()));++i) {
        const Rect b=l.cell(i);
        const auto& sk=skills[i];
        const int lv=m.skillLevel(sk.actId);
        phoneButton(r,b,"",pauseCursor_==i);
        drawSkillIconScaled(r,sk.iconId,{b.x+7,b.y+10,23,23},lv?Color{255,255,255,255}:Color{186,177,161,255});
        cellLabel(b,sk.name,lv?"Lv."+number(lv)+"/"+number(sk.maxLevel):"Req Lv."+number(sk.unlockLevel),
                  pauseCursor_==i?brightGold:warmText);
    }
    phoneInset(r,l.at(l.right,40,l.end,186));
    phoneTrim(r,l.at(l.right,40,l.end,186));
    if (pauseCursor_<0 || pauseCursor_>=int(skills.size())) {
        centerLabel(r,footer,"No skills available",mutedText);
        return true;
    }
    const auto& sk=skills[pauseCursor_];
    const auto& bar=ci==activePartyIdx_ ? inventory_.shortcuts : m.storedShortcuts;
    const int lv=m.skillLevel(sk.actId);
    drawSkillIconScaled(r,sk.iconId,l.at(l.right+6,46,30,30));
    centerLabel(r,l.at(l.right+36,44,l.end-39,18),sk.name,brightGold);
    centerLabel(r,l.at(l.right+36,62,l.end-39,15),std::string(sk.isPassive?"Passive":"Active")+"   Lv."+number(lv)+"/"+number(sk.maxLevel),mutedText);
    divider(r,l.left+l.right+l.end/2,l.top+81,l.end*.46f);
    if (pauseSkillAction_>=0) {
        const std::string page=phoneBindPage_?"B":"A";
        centerLabel(r,l.at(l.right,83,l.end,26),"Choose a slot for "+m.name,brightGold);
        for (int i=0;i<6;++i) {
            const auto& entry=bar[phoneBindPage_+i];
            Rect b=l.bind(i);
            phoneButton(r,b,"",entry.kind==1 && entry.id==sk.actId);
            Rect icon{b.x+(b.w-28)/2,b.y+5,28,28};
            if (entry.kind==1) {
                const int atlas=db_.skillAtlasIndexForAct(entry.id);
                if (atlas>=0) drawSkillIconScaled(r,atlas,icon);
            } else if (entry.kind==2) drawItemIconScaled(r,entry.id,icon);
            centerLabel(r,{b.x,b.y+32,b.w,14},page+number(i+1),warmText);
        }
        phoneButton(r,l.command(0),"Cancel");
        phoneButton(r,l.command(1),"Page "+page+" >");
        centerLabel(r,footer,"Tap a slot to replace its shortcut",mutedText);
        return true;
    }
    const int cols=int((l.end-18)/6);
    const char* summary=languageId_==0 ? phoneSkillSummary(sk.iconId,sk.name) : nullptr;
    const auto* description=summary ? summary : sk.description.c_str();
    if (tomeColumns_!=cols || tomeDescription_!=description) {
        tomeColumns_=cols;
        tomeDescription_=description;
        tomeLines_=wrapDialogLines(tomeDescription_,cols,32);
    }
    const int pages=std::max(1,(int(tomeLines_.size())+skillLinesPerPage-1)/skillLinesPerPage);
    const int page=phoneTextPage_%pages;
    const Rect body=l.more();
    r.drawText(body.x+8,body.y+6,1,pages==1?"Effect":"Effect   "+number(page+1)+"/"+number(pages)+"   Tap for more",positiveInk);
    for (int i=0;i<skillLinesPerPage;++i) {
        const int line=page*skillLinesPerPage+i;
        if (line>=int(tomeLines_.size())) break;
        r.drawText(body.x+8,body.y+23+13*i,1,tomeLines_[line],warmText);
    }
    std::string info="Always active when learned";
    if (!sk.isPassive) {
        const int tenth=int(std::round(sk.cooldownSec*10));
        info=number(db_.evalActManaCost(sk.actId,std::max(1,lv)))+" MP   "+number(tenth/10)+
            (tenth%10?"."+number(tenth%10):"")+"s cooldown";
    }
    centerLabel(r,l.at(l.right,199,l.end,20),info,mutedText);
    const auto reason=skillUpgradeBlock(ci,sk.actId,sk.maxLevel);
    phoneButton(r,l.command(0),reason.empty() ? (lv?"Upgrade 1 SP":"Learn 1 SP") : reason,reason.empty(),reason.empty());
    std::string binding="Bind slot";
    if (!sk.isPassive) {
        for (int i=0;i<Inventory::kShortcutSlots;++i) if (bar[i].kind==1 && bar[i].id==sk.actId) {
            binding=std::string("Bound ")+(i<6?"A":"B")+number(i%6+1);
            break;
        }
        phoneButton(r,l.command(1),binding,false,true,false,1);
    }
    centerLabel(r,footer,sk.isPassive ? "Passive / no target needed" :
                skillTargetHint(db_.actSkillMeta(sk.actId,std::max(1,lv))),mutedText);
    return true;
}

void GameApp::drawPhoneItem(IRender2D& r, int ci, Rect box) const {
    const PhoneLayout l(vp_);
    const auto& m=party_[ci];
    ItemStack item{};
    if (use_.raw>=0) {
        // A spent die may have been the last item in its bag cell.
        item.itemId=use_.id;
        item.count=1;
    } else if (pauseDetailOpen_) {
        const int raw=inventory_.bagIndexForCell(pauseCursor_);
        if (raw<0) return;
        item=inventory_.bag[raw];
    } else {
        if (pauseCursor_<0 || pauseCursor_>=Inventory::kEquipSlots) return;
        item=inventory_.equippedItems[ci][pauseCursor_];
        item.itemId=inventory_.equipped[ci][pauseCursor_];
    }
    const auto id=item.itemId;
    const bool quest=db_.isQuestItem(id);
    const auto num=[](int n){return std::to_string(n);};
    auto line=[&](float y,const std::string& text,Color ink) {
        centerLabel(r,{box.x+7,box.y+y,box.w-14,18},text,ink);
    };
    phonePanel(r,box,true);
    drawItemIconScaled(r,id,{box.x+14,box.y+10,36,36});
    centerLabel(r,{box.x+52,box.y+9,box.w-64,19},formatItemDisplayName(item,db_),brightGold);
    centerLabel(r,{box.x+52,box.y+28,box.w-64,18},m.name+"  /  "+db_.className(m.classId)+" Lv."+num(m.level),warmText);
    divider(r,box.x+box.w/2,box.y+51,box.w*.46f);
    if (use_.raw>=0 && (id==811 || id==812) && !use_.targets.empty()) {
        const auto& b=m.baseStats;
        const int before[]={b.str,b.dex,b.vit,b.intel,b.men};
        const char* names[]={"STR","DEX","VIT","INT","MEN"};
        centerLabel(r,{box.x+7,box.y+76,58,18},"Before",mutedText);
        centerLabel(r,{box.x+7,box.y+96,58,18},"After",warmText);
        r.drawRect({box.x+66,box.y+95,280,20},{102,78,47,105});
        for(int i=0;i<5;++i) {
            const float x=box.x+66+i*56;
            const int diff=use_.stats[i]-before[i];
            const Color ink=diff>0?positiveInk:diff<0?dangerInk:mutedText;
            centerLabel(r,{x,box.y+57,56,18},names[i],brightGold);
            centerLabel(r,{x,box.y+76,56,18},num(before[i]),mutedText);
            centerLabel(r,{x,box.y+96,56,18},num(use_.stats[i]),warmText);
            centerLabel(r,{x,box.y+115,56,16},diff>0?"+"+num(diff):num(diff),ink);
        }
        line(138,"1 die spent. Cancel keeps your old stats.",brightGold);
        phoneButton(r,l.action(0),"Cancel");
        phoneButton(r,l.action(2),"Apply",true);
        return;
    }
    if (use_.raw>=0) {
        line(61,use_.description,brightGold);
        if (!use_.labels.empty()) line(86,use_.labels[use_.choice],warmText);
        if (use_.targets.size()>1) line(107,num(use_.choice+1)+" / "+num(use_.targets.size()),mutedText);
        if (!use_.targets.empty() && isFortifyBook(id)) {
            const int i=use_.targets[use_.choice],slot=i-int(inventory_.bag.size());
            const auto& gear=slot<0?inventory_.bag[i]:inventory_.equippedItems[ci][slot];
            const bool risky=gear.enchantLevel>=std::max<int>(0,db_.constBaseValue(5,3));
            line(132,risky?"Failure resets this item to +0!":"Guaranteed upgrade",risky?dangerInk:brightGold);
        } else line(132,use_.warning,dangerInk);
        phoneButton(r,l.action(0),"Cancel");
        if (use_.targets.size()>1) phoneButton(r,l.action(1),"Next");
        if (!use_.targets.empty()) phoneButton(r,l.action(2),"Apply",true);
        return;
    }
    int slot=pauseDetailOpen_ ? db_.itemEquipSlot(id) : pauseCursor_;
    const bool gear=slot>=0 && slot<Inventory::kEquipSlots;
    bool usable=phoneItemUsable(db_,id);
    if (gear) {
        const int preferred=pauseDetailOpen_ ? preferredEquipSlot(ci,id) : -1;
        if (preferred>=0) slot=preferred;
        std::string reason;
        if (pauseDetailOpen_ && !db_.canEquipItem(id,m.level,m.classId,&reason,preferred)) usable=false;
        auto stats=[&](const ItemStack& st) {
            int lo=0,hi=0,def=0,mdf=0;
            if (st.itemId) db_.itemComputedStats(st.itemId,st.hasCustomRoll()?st.grade:2u,
                st.hasCustomRoll()?st.enchantLevel:0u,lo,hi,def,mdf);
            return "DMG "+num(lo)+"-"+num(hi)+"   DEF "+num(def)+"   MDF "+num(mdf);
        };
        std::array<GameDatabase::ItemStaticOpt,8> fixed{};
        const int fixedCount=db_.itemStaticOptions(id,fixed);
        const int count=fixedCount+std::min<int>(item.optionCount,ItemStack::kMaxItemOptions);
        const int pages=1+(count+3)/4,page=phoneTextPage_%pages;
        if (!page) {
            line(54,std::string(GameDatabase::equipSlotLabel(slot))+"   Requires Lv."+num(db_.itemReqLevel(id)),mutedText);
            line(73,stats(item),brightGold);
            if (pauseDetailOpen_) {
                ItemStack old=inventory_.equippedItems[ci][slot];
                old.itemId=inventory_.equipped[ci][slot];
                line(91,old.itemId?"Worn: "+formatItemDisplayName(old,db_):"Nothing equipped in this slot",warmText);
                if (old.itemId) line(108,stats(old),mutedText);
            } else line(99,"Equipped by "+m.name,mutedText);
            if (!reason.empty()) line(123,reason,dangerInk);
            line(141,count?num(count)+" bonuses   /   Tap to inspect >":"No bonus options",count?positiveInk:mutedText);
        } else {
            for (int i=0;i<4;++i) {
                const int k=4*(page-1)+i;
                if (k>=count) break;
                const auto type=k<fixedCount?fixed[k].optType:item.options[k-fixedCount].optType;
                const auto val=k<fixedCount?fixed[k].optValue:item.options[k-fixedCount].optValue;
                const auto& label=db_.itemOptionName(type);
                line(57+20*i,(label.empty()?"Bonus":label)+"  +"+displayValue(val,db_.itemOptionPercent(type)),positiveInk);
            }
            line(141,"Bonuses   "+num(page+1)+"/"+num(pages)+"   /   Tap for next >",brightGold);
        }
    } else {
        const auto rec=db_.itemRecoverInfo(id);
        std::string effect="No direct use or combat buff.";
        const int buff=db_.itemBuffId(id);
        if (quest) effect="Keep this item for a quest.";
        else if (db_.itemClassId(id)==30) {
            usable=false;
            effect="Crafting material for the Fusion Machine.";
            if (id==364) line(123,"Fortifying books need 10 parchment + other materials.",brightGold);
        }
        else if (buff>=0) {
            std::array<BuffUnitEntry,6> units{};
            float duration=0;
            const int count=db_.buffUnitsFor(buff,units,nullptr,&duration,1);
            line(56,"Living party   /   "+num(int(duration))+" seconds",brightGold);
            for (int i=0;i<count && i<4;++i) {
                const auto& unit=units[i];
                std::string text;
                if (unit.type==4 && unit.attrOrState==6) text="Invisible to enemies";
                else if (unit.type==0) {
                    const int v=evalInotiaFormula(db_.engineTextString(unit.exprTid),1);
                    switch (unit.attrOrState) {
                        case 12: text="Physical damage +"+displayValue(v,true); break;
                        case 18: text="Magic damage +"+displayValue(v,true); break;
                        case 30: text="Basic attack delay -"+displayValue(v,true)+" (min 0.32s)"; break;
                        case 32: text="Incoming damage -"+displayValue(v,true); break;
                        case 86: text="Monster EXP +"+num(v)+"%"; break;
                    }
                }
                line(81+19*i,text.empty()?db_.buffMeta(buff).name:text,positiveInk);
            }
            line(139,"Using again refreshes the timer",mutedText);
        }
        else if (db_.isMercenarySoulItem(id)) effect="Recruit a mercenary.";
        else if (db_.isRecipeBookItem(id)) effect="Learn a crafting recipe.";
        else if (db_.isSkillBookItem(id) || id==1075) effect="Grant 1 skill point to "+m.name+".";
        else if (id==23 || id==971) effect="Drag onto a weapon or tap Use to choose.";
        else if (id==24 || id==972) effect="Drag onto armor or tap Use to choose.";
        else if (id==811 || id==812) effect="Rolling costs 1 die, even if you cancel.";
        else if (id==665 || id==666 || id==719) effect="Unlock a skill for a companion.";
        else if (id==838 || id==839 || (id>=974 && id<=979)) effect="Open to receive the item inside.";
        else if (id==813) effect="Sealed Dice cannot yet be opened.";
        else if (id==830) effect="Reset skills and refund spent skill points.";
        else if (id==831) effect="Reset allocated attributes.";
        else if (id==878) effect="Cleanse party debuffs.";
        else if (id==879) effect="Deal 10000 damage to up to 16 nearby enemies.";
        else if (id>=943 && id<=947) {
            const char* names[]={"STR","DEX","VIT","INT","MEN"};
            effect="Permanently gain +1 "+std::string(names[id-943])+" for "+m.name+".";
        }
        else if (id==949) effect="Reveal current LUK. Does not raise it.";
        else if (id==348) effect="Chest key. No combat buff.";
        else if (db_.itemClassId(id)==31) effect="Crafting recipe. No direct combat effect.";
        else if (db_.itemClassId(id)==39) effect="Portal ticket. No direct combat effect.";
        else if (id==1076) effect="Leave this area and return to town.";
        else if (id==347 || id==647 || id==kResurrectionScrollItemId)
            effect="Revive "+m.name+" with "+(id==347?"10%":"100%")+" HP and MP.";
        else if (rec.type) {
            const auto amount=rec.maxVal==0 && rec.minVal==0 ? std::string("all") :
                num(rec.minVal)+(rec.maxVal>rec.minVal?"-"+num(rec.maxVal):"");
            effect="Restore "+amount+(rec.type==2?" MP":rec.type==3?" HP and MP":" HP")+" to living allies.";
        }
        if (buff<0) {
            line(66,quest?"Quest item":"Inventory   x"+num(item.count),brightGold);
            line(98,effect,warmText);
        }
    }
    phoneButton(r,l.action(0),"Cancel");
    if (pauseDetailOpen_ && !quest) phoneButton(r,l.action(1),"Drop",false,true,true);
    if (usable) phoneButton(r,l.action(2),!pauseDetailOpen_?"Unequip":gear?"Equip":(id==811 || id==812)?"Roll":"Use",true);
}
