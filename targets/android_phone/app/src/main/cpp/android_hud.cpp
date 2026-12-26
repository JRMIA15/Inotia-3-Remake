#include "android_hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace inotia3::android {

namespace {

// Carnia Forged-Iron palette (from DESIGN.md, WCAG AA verified)
constexpr Color4 kBg      {20,  17,  15,  240}; // #14110F
constexpr Color4 kSurface {33,  28,  24,  240}; // #211C18
constexpr Color4 kElevated{45,  38,  32,  244}; // #2D2620
constexpr Color4 kText    {245, 236, 216, 255}; // #F5ECD8
constexpr Color4 kMuted   {196, 181, 155, 255}; // #C4B59B
constexpr Color4 kAccent  {229, 169, 60,  255}; // #E5A93C
constexpr Color4 kOnAccent{20,  17,  15,  255}; // #14110F
constexpr Color4 kBorder  {148, 131, 107, 255}; // #94836B
constexpr Color4 kDanger  {255, 138, 122, 255}; // #FF8A7A
constexpr Color4 kHpRed   {198, 56,  48,  255};
constexpr Color4 kExpGold {229, 169, 60,  255};

constexpr Color4 brass{141,117,86,255}, gold{242,194,88,255}, focus{45,212,191,255};
Color4 fade(Color4 c,uint8_t a) { c.a=a; return c; }
void iron(Gpu2dRenderer& r,float x,float y,float w,float h,uint8_t a,Color4 rim=brass,bool rivets=false) {
    if (!r.drawGradientRectV(x,y,w,h,{41,34,28,a},{24,19,15,a})) {
        r.drawRect(x,y,w,h,{33,28,24,a});
    }
    const float t=std::clamp(std::min(w,h)*.012f,1.f,3.f);
    r.drawBorder(x,y,w,h,t,fade(rim,a));
    r.drawBorder(x+t,y+t,w-2*t,h-2*t,t,{20,16,13,a});
    r.drawRect(x+2*t,y+2*t,w-4*t,t,{248,226,176,uint8_t(a/3)});
    if(rivets) r.drawRivets(x,y,w,h,5.0f*t,a);
}

inline int uiScaleFor(int screenH) {
    if (screenH >= 1000) return 3;
    if (screenH >= 600) return 2;
    return 1;
}

} // namespace

uint8_t AndroidHud::hudAlpha(uint8_t base) const {
    float f = static_cast<float>(std::clamp(opacityPct_, 60, 100)) / 100.0f;
    if (gamepadActive_) f *= 0.35f;
    return static_cast<uint8_t>(std::clamp(base * f, 28.0f, 255.0f));
}

void AndroidHud::setOpacityPercent(int pct) {
    if (pct <= 65) opacityPct_ = 60;
    else if (pct <= 85) opacityPct_ = 80;
    else opacityPct_ = 100;
}

void AndroidHud::resetPointers() {
    joyPointerId_ = -1;
    atkPointerId_ = -1;
    joyBaseCx_=joyRestCx_; joyBaseCy_=joyRestCy_;
    joyX_ = 0.0f;
    joyY_ = 0.0f;
    gameTouchPointerId_ = -1;
}

void AndroidHud::setScreenMetrics(int w, int h, int safeL, int safeT, int safeR, int safeB, float density) {
    if(screenW_!=w || screenH_!=h || safeL_!=safeL || safeR_!=safeR ||
       safeT_!=safeT || safeB_!=safeB || density_!=density) {
        resetPointers();
        cancelDelete();
    }
    screenW_ = std::max(1, w);
    screenH_ = std::max(1, h);
    safeL_ = std::max(0, safeL);
    safeT_ = std::max(0, safeT);
    safeR_ = std::max(0, safeR);
    safeB_ = std::max(0, safeB);
    density_ = std::clamp(density, 1.0f, 5.0f);
    recomputeLayout();
}

void AndroidHud::recomputeLayout() {
    const float fw = static_cast<float>(screenW_);
    const float fh = static_cast<float>(screenH_);
    const float width=std::max(1.f,fw-safeL_-safeR_);
    const float height=std::max(1.f,fh-safeT_-safeB_);
    const float dp=unit_=std::max(density_,std::min(height/365.f,width/720.f));
    const float minTap=44*dp;
    const float gap=4*dp;
    const float sl=safeL_+gap,st=safeT_+gap,sr=fw-safeR_-gap,sb=fh-safeB_-gap;
    layoutSystem(width,height);

    // Always force Dynamic Widescreen Fill (zero Classic 3:2 Fit on Android)
    logicalH_ = 320;
    logicalW_ = std::max(480, static_cast<int>(std::lround(320.0 * fw / std::max(1.0f, fh))));
    vp_ = {0, 0, screenW_, screenH_};

    const bool compact=height<300*dp;
    const bool shallow=height<254*dp;
    joyRadius_=std::min(56*dp,height*.19f);
    joyRestCx_=sl+joyRadius_+9*dp;
    joyRestCy_=sb-joyRadius_-7*dp;
    if(joyPointerId_<0) { joyBaseCx_=joyRestCx_; joyBaseCy_=joyRestCy_; }

    // Top-LEFT: compact Minimap + ONLY 2 clean utility buttons (MENU & SYS; Auto/Speed/Quest live in SYS)
    const float mapW=std::max(minTap,std::min(width*.145f,108*dp));
    const float mapH=(compact?64:74)*dp;
    minimapRect_={sl,st,mapW,mapH};
    const float utilW=std::max(minTap,54*dp);
    const float utilH=(mapH-gap)*0.5f;
    btnMenu_={minimapRect_.x+minimapRect_.w+gap,st,utilW,utilH};
    btnSys_={btnMenu_.x,st+utilH+gap,utilW,utilH};
    btnAuto_={0,0,0,0};
    btnSpeed_={0,0,0,0};
    btnQuest_={0,0,0,0};
    btnMenuSys_={sl,st,utilW,minTap};

    // Top-RIGHT: sleek breathable Leader HP/MP/EXP card + 2 companion pills below
    const float card=std::max(2*minTap+gap,std::min({width*.28f,174*dp}));
    const float leaderH=(compact?48:54)*dp;
    const float compH=34*dp;
    partyRects_[0]={sr-card,st,card,leaderH};
    for(int i=0;i<2;++i) partyRects_[i+1]={sr-card+i*(card+gap)*0.5f,st+leaderH+gap,(card-gap)*0.5f,compH};

    const float diameter=(compact?60:72)*dp;
    btnAtk_={sr-diameter,sb-diameter,diameter,diameter};
    const float inner=(compact?64:74)*dp,outer=inner+51*dp;
    for(int i=0;i<6;++i) {
        float theta=(i<3 ? 180-45*i : (shallow?180-24*(i-3):174-27*(i-3)))*.01745329252f;
        float radius=i<3?inner:outer;
        slotRects_[i]={btnAtk_.cx()+std::cos(theta)*radius-minTap/2,
                       btnAtk_.cy()-std::sin(theta)*radius-minTap/2,minTap,minTap};
    }
    // Blended circular medallions for PAGE A/B and RUN, clear of joystick and skill orbs
    btnPage_={std::max(joyRestCx_+joyRadius_+gap,slotRects_[3].x-minTap-gap),sb-minTap,minTap,minTap};
    btnRun_={btnPage_.x,btnPage_.y-minTap-gap,minTap,minTap};
    btnSkip_={sr-96*dp,st,96*dp,minTap};
}

void AndroidHud::layoutSystem(float width,float height) {
    auto& s=sys_;
    const float tap=44*density_;
    const float w=std::max(1.f,std::min(width-4*density_,std::max(width*.79f,540*density_)));
    const float h=std::max(1.f,std::min(height,std::max(height*.89f,5*tap+30*density_)));
    s.frame={safeL_+(width-w)/2,safeT_+(height-h)/2,w,h};
    s.compact=h<5*tap+12*density_;
    const bool shortPanel=h<4*tap;
    const int rows=shortPanel?4:6;
    const float gap=std::max(0.f,std::min(7*unit_,(h-rows*tap)/(rows+1)));
    const float step=(h-gap)/rows, rowH=step-gap;
    const float pad=std::max(3*density_,gap);
    const float left=s.frame.x+2*pad, top=s.frame.y+gap;
    const float col=(w-7*pad)/2,right=left+col+3*pad;
    const float inset=std::clamp((rowH-tap)*.5f,0.f,step*.12f);
    auto cell=[&](float x,int row,int i,int n) {
        float cellW=(col+pad)/n;
        return RectF{x+i*cellW,top+row*step+inset,cellW-pad,rowH-2*inset};
    };
    s.close=cell(right,0,2,3);
    s.left={left-pad,top+step,col+2*pad,h-step-2*gap};
    s.right={right-pad,s.left.y,s.left.w,s.left.h};
    if (shortPanel) {
        for(int i=0;i<4;++i) s.slots[i]=cell(left,1+i/2,i%2,2);
        for(int i=0;i<3;++i) s.actions[i]=cell(left,3,i,3);
        for(int i=0;i<3;++i) s.opacity[i]=cell(right,1,i,3);
        s.autoBattle=cell(right,2,0,3);
        s.speed=cell(right,2,1,3);
        s.language=cell(right,2,2,3);
        s.pause=cell(right,3,0,2);
        s.quest=cell(right,3,1,2);
        s.help=cell(left,0,0,2);
        s.reimport=cell(left,0,1,2);
    } else {
        for(int i=0;i<4;++i) s.slots[i]=cell(left,i+1,0,1);
        for(int i=0;i<3;++i) {
            s.actions[i]=cell(left,5,i,3);
            s.opacity[i]=cell(right,1,i,3);
        }
        s.autoBattle=cell(right,2,0,3);
        s.speed=cell(right,2,1,3);
        s.language=cell(right,2,2,3);
        s.pause=cell(right,3,0,2);
        s.quest=cell(right,3,1,2);
        s.help=cell(right,4,0,2);
        s.reimport=cell(right,4,1,2);
    }
}

AndroidHud::RectF AndroidHud::questRow(int index) const {
    if(sys_.slots[0].y==sys_.slots[1].y) {
        const auto& f=sys_.frame;
        float step=(f.h-sys_.close.h)/3;
        return {sys_.left.x+index%3*sys_.left.w/3,f.y+sys_.close.h+index/3*step,sys_.left.w/3,step};
    }
    auto b=sys_.slots[index%4];
    float w=b.w*.5f;
    b.w=w-2*unit_;
    b.x+=index/4*w;
    return b;
}

AndroidHud::RectF AndroidHud::worldMapButton() const {
    return sys_.language.y>sys_.reimport.y?sys_.language:sys_.reimport;
}

void AndroidHud::handleSystem(float x,float y,bool field,const std::array<bool,4>& exists,AndroidHudAction& out) {
    const auto& s=sys_;
    const bool confirm=deleteConfirmSlot_==activeSlot_ && inputTimeMs_<deleteDeadlineMs_;
    cancelDelete();
    if(!s.frame.contains(x,y) || s.close.contains(x,y)) { closeModal(); return; }
    for(int i=0;i<4;++i) if(s.slots[i].contains(x,y)) {out.selectSlot=i;return;}
    if(s.actions[0].contains(x,y) && field && activeSlot_ < 3) out.saveSlot=activeSlot_;
    else if(s.actions[1].contains(x,y) && exists[activeSlot_]) out.loadSlot=activeSlot_;
    else if(s.actions[2].contains(x,y) && exists[activeSlot_]) {
        if(confirm) out.deleteSlot=activeSlot_;
        else { deleteConfirmSlot_=activeSlot_; deleteDeadlineMs_=inputTimeMs_+3000.; }
    } else if(s.autoBattle.contains(x,y)) out.toggleAutoBattle=true;
    else if(s.speed.contains(x,y)) out.cycleSpeed=true;
    else if(s.language.contains(x,y)) out.cycleLanguage=true;
    else if(s.pause.contains(x,y) && field) { closeModal(); out.menuPressed=true; }
    else if(s.quest.contains(x,y)) { modal_=AndroidModal::Quest; selectedQuestIdx_=0; resetPointers(); }
    else if(s.help.contains(x,y)) openHelp();
    else if(s.reimport.contains(x,y)) out.reimportAssets=true;
    else {
        for(int i=0;i<3;++i) if(s.opacity[i].contains(x,y)) {
            setOpacityPercent(60+i*20);
            out.setOpacityPct=opacityPct_;
            return;
        }
    }
}

void AndroidHud::screenToLogical(float px, float py, float& lx, float& ly) const {
    const float rx = (px - static_cast<float>(vp_.x)) / static_cast<float>(std::max(1, vp_.w));
    const float ry = (py - static_cast<float>(vp_.y)) / static_cast<float>(std::max(1, vp_.h));
    lx = std::clamp(rx * static_cast<float>(logicalW_), 0.0f, static_cast<float>(logicalW_ - 1));
    ly = std::clamp(ry * static_cast<float>(logicalH_), 0.0f, static_cast<float>(logicalH_ - 1));
}

AndroidHudAction AndroidHud::handleTouch(int pointerId, int action, float px, float py,
                                         const native::HudSnapshot& snap,
                                         int activeSlot, const std::array<bool, 4>& slotExists) {
    AndroidHudAction out;
    gamepadActive_ = false;
    activeSlot_ = std::clamp(activeSlot,0,3);

    const bool inField = (snap.mode == native::AppMode::Gameplay);
    const bool inCutscene = (snap.mode == native::AppMode::Cutscene);

    if(modal_==AndroidModal::System) {
        if(action==0) handleSystem(px,py,inField,slotExists,out);
        return out;
    }
    // 1. Active modal intercepts touches
    if (modal_ != AndroidModal::None) {
        if (action == 0) {
            if(sys_.close.contains(px,py) || !sys_.frame.contains(px,py)) {
                closeModal();
                return out;
            }
            if (modal_ == AndroidModal::Quest) {
                const int listCount = static_cast<int>(snap.quests.size());
                for (int i = 0; i < listCount && i < 8; ++i) {
                    if (questRow(i).contains(px,py)) {
                        selectedQuestIdx_ = i;
                        return out;
                    }
                }
            } else if (modal_ == AndroidModal::Map) {
                if (worldMapButton().contains(px,py)) {
                    out.openWorldMap = true;
                    closeModal();
                    return out;
                }
            }
        }
        return out;
    }

    // Resolve HUD buttons before claiming the floating stick pointer.
    if (action == 0) {
        if (inField) {
            if (btnSys_.contains(px, py)) { resetPointers(); modal_ = AndroidModal::System; deleteConfirmSlot_ = -1; return out; }
            if (btnAuto_.contains(px, py)) { out.toggleAutoBattle = true; return out; }
            if (minimapRect_.contains(px, py)) { resetPointers(); modal_ = AndroidModal::Map; return out; }
            if (btnQuest_.contains(px, py)) { resetPointers(); modal_ = AndroidModal::Quest; return out; }
            if (btnMenu_.contains(px, py)) { resetPointers(); out.menuPressed = true; return out; }
            if (btnSpeed_.contains(px, py)) { out.cycleSpeed = true; return out; }
            if (btnAtk_.roundHit(px, py)) { atkPointerId_ = pointerId; out.attackPressed = true; return out; }
            if (btnPage_.roundHit(px, py)) { out.togglePage = true; return out; }
            if (btnRun_.roundHit(px, py)) { runActive_ = !runActive_; return out; }
            for (int i = 0; i < 6; ++i) {
                if (slotRects_[static_cast<size_t>(i)].roundHit(px, py)) { out.castSlot = i; return out; }
            }
            for (int i = 0; i < 3; ++i) {
                int member=memberForRow(i,std::clamp(snap.activePartyIdx,0,2));
                if (partyRects_[i].contains(px,py)) {
                    if(snap.party[member].present) out.switchParty=member;
                    return out;
                }
            }
        } else {
            // Only show discreet SYS on Title and SKIP on skippable Cutscene; pass all other touches straight through.
            if (snap.mode == native::AppMode::Title && btnMenuSys_.contains(px, py)) {
                modal_ = AndroidModal::System;
                deleteConfirmSlot_ = -1;
                return out;
            }
            if (inCutscene && snap.choices.empty() && snap.cutsceneSkippable && btnSkip_.contains(px, py)) {
                out.skipCutscene = true;
                return out;
            }
        }
    }
    if (action >= 2 && pointerId == atkPointerId_) {
        atkPointerId_ = -1;
    }

    // Floating joystick with a 14% deadzone.
    if (inField) {
        if (action == 0 && joyPointerId_ < 0) {
            const float safeW=screenW_-safeL_-safeR_,safeH=screenH_-safeT_-safeB_;
            const float bottom=screenH_-safeB_,top=partyRects_[2].y+partyRects_[2].h;
            if(px>=safeL_ && px<=safeL_+safeW*.45f && py>=safeT_+safeH*.38f && py<=bottom) {
                joyPointerId_=pointerId;
                float minX=safeL_+joyRadius_,maxX=std::min(safeL_+safeW*.42f,btnPage_.x-joyRadius_);
                joyBaseCx_=std::clamp(px,minX,std::max(minX,maxX));
                float maxY=bottom-joyRadius_;
                joyBaseCy_=std::clamp(py,std::min(top+joyRadius_,maxY),maxY);
                joyX_ = joyY_ = 0.0f;
                return out;
            }
        } else if (pointerId == joyPointerId_) {
            if (action == 1) {
                const float dx = px - joyBaseCx_;
                const float dy = py - joyBaseCy_;
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float maxR = joyRadius_ * 0.85f;
                const float norm = std::min(dist / std::max(1.0f, maxR), 1.0f);
                constexpr float kDeadzone = 0.14f;
                if (norm > kDeadzone) {
                    const float s = (norm - kDeadzone) / (1.0f - kDeadzone);
                    joyX_ = (dx / dist) * s;
                    joyY_ = (dy / dist) * s;
                } else {
                    joyX_ = joyY_ = 0.0f;
                }
            } else {
                joyPointerId_ = -1;
                joyBaseCx_ = joyRestCx_;
                joyBaseCy_ = joyRestCy_;
                joyX_ = joyY_ = 0.0f;
            }
            return out;
        }
    } else if (joyPointerId_ >= 0 && pointerId == joyPointerId_) {
        joyPointerId_ = -1;
        joyBaseCx_ = joyRestCx_;
        joyBaseCy_ = joyRestCy_;
        joyX_ = joyY_ = 0.0f;
    }

    // Route touches outside discreet buttons directly to GameApp::handleScreenTouch()
    if (inField && gameTouchPointerId_ >= 0 && pointerId == gameTouchPointerId_ && action >= 2) {
        gameTouchPointerId_ = -1;
    }
    if (!inField && ((action == 0 && gameTouchPointerId_<0) || pointerId == gameTouchPointerId_)) {
        if (action == 0) gameTouchPointerId_ = pointerId;
        float lx = 0.0f, ly = 0.0f;
        screenToLogical(px, py, lx, ly);
        out.passTouchToGame = true;
        out.gameTouchAction = action;
        out.gameLogicalX = lx;
        out.gameLogicalY = ly;
        if (action >= 2) gameTouchPointerId_ = -1;
    }

    return out;
}

void AndroidHud::render(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                        const native::HudSnapshot& snap,
                        const std::array<native::SaveSlotSummary, 4>& saveSummaries,
                        int ffSpeed,
                        int activeSlot, const std::array<bool, 4>& slotExists,
                        const std::string& toast) {
    const int ts = uiScaleFor(screenH_);
    const int tsSm = std::max(1, ts - 1);
    const uint8_t alpha = hudAlpha(224);
    const bool inField = (snap.mode == native::AppMode::Gameplay);
    const bool inCutscene = (snap.mode == native::AppMode::Cutscene);

    auto ink=[&](Color4 c){return fade(c,hudAlpha(255));};
    auto fit=[&](float width,std::string_view label,int scale) {
        return std::max(1,std::min(scale,int(width/(6*std::max<size_t>(1,label.size())))));
    };
    auto drawBtn=[&](RectF b,std::string_view label,bool accent=false) {
        if(accent) r.drawBevelPanel(b.x,b.y,b.w,b.h,ink(kAccent),ink(gold),2);
        else iron(r,b.x,b.y,b.w,b.h,alpha);
        if(label=="SYS") {
            const float size=.42f*b.h;
            assets.drawGear(r,b.x+.06f*b.w,b.cy()-size/2,size,hudAlpha(255));
            b.x+=size; b.w-=size;
        }
        int scale=fit(b.w-4,label,ts);
        r.drawTextCentered(b.cx(),b.cy()-4*scale,scale,label,ink(accent?kOnAccent:kText));
    };

    if (inField && modal_==AndroidModal::None) {
        const int leader=std::clamp(snap.activePartyIdx,0,2);
        const RectF& card=partyRects_[0];
        const auto& hero=snap.party[leader];
        iron(r,card.x,card.y,card.w,card.h,alpha,gold);
        float face=card.h*.68f;
        float left=card.x+unit_*5;
        r.drawRect(left,card.cy()-face*.56f,face,face*1.12f,ink({239,225,196}));
        assets.drawMiniPortrait(r,hero.portraitIdx,true,left,card.cy()-face*.56f,face,face*1.12f,hudAlpha(255));
        left+=face+4*unit_;
        float width=card.x+card.w-left-4*unit_;
        char buf[80];
        std::snprintf(buf,sizeof(buf),"%.10s Lv.%d",hero.name.c_str(),hero.level);
        const float seal=width*.31f;
        int size=fit(width-seal-3,buf,ts);
        r.drawText(left,card.y+.19f*card.h-4*size,size,buf,ink(kText));
        r.drawBevelPanel(left+width-seal,card.y+.065f*card.h,seal,card.h*.24f,ink({142,27,22}),ink(kAccent),1);
        size=fit(seal-4,"Leader",ts);
        r.drawTextCentered(left+width-seal*.5f,card.y+card.h*.19f-4*size,size,"Leader",ink(kText));
        auto vial=[&](const char* pfx,float y,int cur,int cap,Color4 low,Color4 high) {
            float h=card.h*.21f;
            float f=std::clamp(float(cur)/std::max(1,cap),0.f,1.f);
            r.drawBevelPanel(left,y,width,h,ink(kBg),ink(brass),1);
            if(f>0) {
                r.drawRect(left+1,y+1,(width-2)*f,h-2,ink(low));
                r.drawRect(left+1,y+1,(width-2)*f,h*.4f,ink(high));
                r.drawRect(left+1,y+1,(width-2)*f,1,fade(kText,hudAlpha(135)));
            }
            std::snprintf(buf,sizeof(buf),"%s %d/%d",pfx,cur,cap);
            int scale=fit(width-4,buf,std::min(ts,int(h/9)));
            r.drawTextCenteredShadowed(left+width*.5f,y+h*.5f-4*scale,scale,buf,ink(kText));
        };
        vial("HP",card.y+card.h*.34f,hero.hp,hero.maxHp,{127,29,29},{185,28,28});
        vial("MP",card.y+card.h*.58f,hero.mp,hero.maxMp,{30,58,138},{37,99,235});
        float xp=hero.nextExp?std::clamp(float(hero.exp)/hero.nextExp,0.f,1.f):0.f;
        r.drawRect(left,card.y+card.h*.84f,width,card.h*.07f,ink(kBg));
        if(xp>0) r.drawRect(left,card.y+card.h*.84f,width*xp,card.h*.07f,ink(kExpGold));
        for(int row=1;row<=2;++row) {
            int i=memberForRow(row,leader);
            const auto& m=snap.party[i];
            auto b=partyRects_[row];
            iron(r,b.x,b.y,b.w,b.h,alpha,m.present && m.hp*4<m.maxHp?kDanger:brass);
            std::snprintf(buf,sizeof(buf),"Slot %d",i+1);
            int scale=fit(b.w-6,buf,ts);
            r.drawTextCentered(b.cx(),b.y+b.h*.29f-4*scale,scale,buf,ink(kMuted));
            std::string_view name=m.present?std::string_view(m.name):std::string_view("Empty");
            name=name.substr(0,size_t((b.w-6)/6));
            scale=fit(b.w-6,name,ts);
            r.drawTextCentered(b.cx(),b.y+b.h*.69f-4*scale,scale,name,ink(m.present?kText:kMuted));
        }
        if (!snap.activeBuffs.empty()) {
            const float startY=partyRects_[2].y+partyRects_[2].h+3*unit_;
            float cx = partyRects_[0].x;
            float cy = startY;
            const float buffSc = std::clamp(unit_ * 0.72f, 1.5f, 2.6f);
            const int maxChips = std::min(6, static_cast<int>(snap.activeBuffs.size()));
            for (int i = 0; i < maxChips; ++i) {
                const auto& ef = snap.activeBuffs[static_cast<size_t>(i)];
                const float chipW = partyRects_[0].w * 0.485f;
                const float chipH = std::clamp(14.0f * buffSc, 24.0f, 38.0f);
                Color4 bd = ef.isDebuff ? kDanger : kAccent; bd.a = alpha;
                Color4 bg = kSurface; bg.a = alpha;
                r.drawBevelPanel(cx, cy, chipW, chipH, bg, bd, 1.5f);
                char txt[32];
                std::snprintf(txt, sizeof(txt), "%.7s %ds", ef.name.c_str(), ef.remainingSec);
                const size_t maxC = static_cast<size_t>(std::max(1.0f, (chipW - 10.0f) / (6.0f * buffSc)));
                r.drawTextScaled(cx + 5.0f, cy + (chipH - 9.0f * buffSc) * 0.5f - 1.0f, buffSc, buffSc,
                                 std::string_view(txt).substr(0, maxC), ink(ef.isDebuff ? kDanger : kText));
                const float f = std::clamp(ef.ratio, 0.0f, 1.0f);
                r.drawRect(cx + 2.0f, cy + chipH - 4.0f, (chipW - 4.0f) * f, 2.5f, ink(ef.isDebuff ? kDanger : kAccent));
                if ((i & 1) == 0) cx += chipW + 6.0f;
                else { cx = partyRects_[0].x; cy += chipH + 5.0f; }
            }
        }

        // Live Minimap (aspect-fit terrain + aligned marker + dark scrim footer)
        const auto& mm=minimapRect_;
        iron(r,mm.x,mm.y,mm.w,mm.h,alpha,gold,true);
        float margin=3*unit_;
        float fitX, fitY, fitW, fitH;
        assets.computeMinimapFitRect(mm.x+margin,mm.y+margin,mm.w-2*margin,mm.h-2*margin,fitX,fitY,fitW,fitH);
        assets.drawMinimapTerrain(r,mm.x+margin,mm.y+margin,mm.w-2*margin,mm.h-2*margin,hudAlpha(255));
        if (map.width > 0 && map.height > 0) {
            const int actIdx = std::clamp(snap.activePartyIdx, 0, 2);
            const float heroTileX = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldX) / 16.0f;
            const float heroTileY = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldY) / 16.0f;
            const float hx=fitX+std::clamp(heroTileX/map.width,0.f,1.f)*fitW;
            const float hy=fitY+std::clamp(heroTileY/map.height,0.f,1.f)*fitH;
            r.drawDiamond(hx,hy,3*unit_,ink(gold));
        }
        const float scrimH = 12.0f * tsSm + margin;
        r.drawRect(mm.x+margin, mm.y+mm.h-scrimH-margin, mm.w-2*margin, scrimH, {14,11,9,hudAlpha(210)});
        const float mapTagW = static_cast<float>(r.measureText("MAP", tsSm)) + 2*unit_;
        r.drawTextShadowed(mm.x+mm.w-margin-mapTagW, mm.y+mm.h-9*tsSm-margin, tsSm, "MAP", ink(gold));
        r.drawTextShadowed(mm.x+margin+2, mm.y+mm.h-9*tsSm-margin, tsSm,
                           std::string_view(snap.mapName).substr(0,size_t(std::max(1.f,(mm.w-2*margin-mapTagW-4)/(6*tsSm)))),ink(kText));

        drawBtn(btnMenu_,"MENU");
        drawBtn(btnSys_,"SYS",snap.autoBattle || ffSpeed>1);

        const float j=joyRadius_,jx=joyBaseCx_,jy=joyBaseCy_;
        r.drawRadialCircle(jx,jy,j,fade({32,25,19},hudAlpha(142)),fade({18,14,11},hudAlpha(196)),48);
        r.drawRing(jx,jy,j*.96f,j,ink(brass),48);
        r.drawDashedRing(jx,jy,j*.78f,j*.81f,fade(gold,hudAlpha(145)),24);
        for(int dir:{-1,1}) {
            r.drawDiamond(jx+dir*j*.89f,jy,j*.062f,ink(gold));
            r.drawDiamond(jx,jy+dir*j*.89f,j*.062f,ink(gold));
        }
        const float kx=jx+joyX_*j*.52f,ky=jy+joyY_*j*.52f;
        r.drawRadialCircle(kx,ky,j*.41f,ink({75,57,41}),ink({22,16,12}),32);
        r.drawRing(kx,ky,j*.37f,j*.41f,ink({200,161,90}),32);
        r.drawRadialCircle(kx,ky,j*.11f,ink(gold),ink({154,107,28}),16);

        // Original circular star/rune Basic Attack button ONLY (no weapon icon overlay)
        const float ax=btnAtk_.cx(),ay=btnAtk_.cy(),ar=btnAtk_.w*.5f;
        r.drawRadialCircle(ax,ay,ar*.96f,fade({36,28,22},hudAlpha(180)),fade({14,11,9},hudAlpha(210)),40);
        if(!assets.drawAttackButton(r,btnAtk_.x,btnAtk_.y,btnAtk_.w,atkPointerId_>=0,hudAlpha(255))) {
            r.drawRing(ax,ay,ar*.88f,ar,ink(gold),40);
        }

        // Blended circular medallions for PAGE A/B and RUN (matching skill orb style)
        auto medallion=[&](RectF b,const char* txt,bool active) {
            const float sz=b.w;
            r.drawCircle(b.cx(),b.cy(),sz*.46f,fade(active?Color4{46,36,22}:kBg,hudAlpha(215)));
            if(!assets.drawSocket(r,active,b.x,b.y,sz,hudAlpha(255)))
                r.drawRing(b.cx(),b.cy(),sz*.42f,sz*.49f,ink(active?gold:brass));
            const int sc=fit(sz-8,txt,tsSm);
            r.drawTextCenteredShadowed(b.cx(),b.cy()-4*sc,sc,txt,ink(active?gold:kText));
        };
        medallion(btnPage_,snap.shortcutPage?"PG B":"PG A",snap.shortcutPage!=0);
        medallion(btnRun_,runActive_?"RUN!":"RUN",runActive_);
        for(int i=0;i<6;++i) {
            auto b=slotRects_[i];
            const auto& slot=snap.slots[i];
            float sz=b.w;
            r.drawCircle(b.cx(),b.cy(),sz*.47f,fade(kBg,alpha));
            if(!assets.drawSocket(r,i<3,b.x,b.y,sz,hudAlpha(255)))
                r.drawRing(b.cx(),b.cy(),sz*.43f,sz*.49f,ink(i<3?gold:brass));
            const bool dim=slot.lowMp || (slot.kind==2 && slot.itemCount==0);
            float side=.63f*sz, x=b.cx()-side/2,y=b.cy()-side/2;
            if(!slot.occupied) {
                r.drawTextCentered(b.cx(),b.cy()-4*ts,ts,"+",fade(kMuted,hudAlpha(140)));
            }
            if(slot.occupied && slot.kind==1) assets.drawSkillIcon(r,slot.iconAtlasIdx,x,y,side,side,dim,hudAlpha(255));
            if(slot.occupied && slot.kind==2) assets.drawItemIcon(r,slot.iconAtlasIdx,x,y,side,side,dim,hudAlpha(255));
            if(slot.occupied && slot.cooldownRatio>.01f) {
                r.drawCooldownSweep(b.cx(),b.cy(),side*.52f,std::clamp(slot.cooldownRatio,0.f,1.f),fade(kBg,hudAlpha(190)),24);
                std::snprintf(buf,sizeof(buf),"%.0f",std::ceil(slot.cooldownSec));
                r.drawTextCenteredShadowed(b.cx(),b.cy()-4*ts,ts,buf,ink(kText));
            }
            if(slot.occupied && slot.kind==2) std::snprintf(buf,sizeof(buf),"x%d",std::clamp(int(slot.itemCount),0,999));
            else std::snprintf(buf,sizeof(buf),"S%d",i+1);
            float bw=sz*.54f,bh=sz*.29f;
            r.drawBevelPanel(b.x+sz-bw,b.y+sz-bh,bw,bh,ink(kBg),ink(brass),1);
            int sc=fit(bw-2,buf,tsSm);
            r.drawTextCentered(b.x+sz-bw/2,b.y+sz-bh/2-4*sc,sc,buf,ink(dim?kDanger:kText));
        }
    } else {
        // Non-gameplay screens: discreet non-overlapping corner triggers (tap anywhere to advance dialog)
        if (modal_==AndroidModal::None && snap.mode == native::AppMode::Title) drawBtn(btnMenuSys_, "SYS");
        if (modal_==AndroidModal::None && inCutscene && snap.choices.empty() && snap.cutsceneSkippable) {
            drawBtn(btnSkip_, "SKIP");
        }
    }

    if (modal_ == AndroidModal::Help) {
        const auto& frame=sys_.frame;
        const auto& close=sys_.close;
        const float hdrSc = std::clamp(unit_ * 1.32f, 2.4f, 4.8f);
        const float bodySc = std::clamp(unit_ * 1.05f, 2.0f, 4.0f);
        r.drawRect(0,0,screenW_,screenH_,{0,0,0,175});
        iron(r,frame.x,frame.y,frame.w,frame.h,255,brass,true);
        r.drawTextScaled(frame.x+18*unit_,close.cy()-4.0f*hdrSc,hdrSc,hdrSc,"Controls & Help",gold);
        iron(r,close.x,close.y,close.w,close.h,255);
        const char* closeTxt = gamepadActive_ ? "Close (B)" : "Close";
        r.drawTextScaled(close.cx()-3.0f*bodySc*std::string_view(closeTxt).size(),close.cy()-4.0f*bodySc,bodySc,bodySc,closeTxt,kText);
        const char* lines[] = {
            "Tap a portrait to inspect a hero.",
            "Status: tap + to spend one point.",
            "Equip: select an item, then USE / EQ.",
            "Drop: choose a quantity, then confirm.",
            "Skills: select a skill to learn or upgrade.",
            "Tap a learned leader skill to set a slot.",
            "Party: tap a living member to lead.",
            "System: tap S1-S3 or AUTO for save tomes."
        };
        const float start=close.y+close.h+unit_*5;
        const float step=(frame.y+frame.h-start-unit_*4)/8;
        float lineSc = bodySc;
        for (const auto* line : lines) {
            const float fitW = (frame.w - 36.0f * unit_) / (6.0f * std::max<size_t>(1, std::string_view(line).size()));
            const float fitH = (step - 4.0f) / 9.0f;
            lineSc = std::min({lineSc, fitW, fitH});
        }
        lineSc = std::max(1.5f, lineSc);
        for (int i = 0; i < 8; ++i)
            r.drawTextScaled(frame.x+18*unit_,start+i*step+(step-8.0f*lineSc)*0.5f,lineSc,lineSc,lines[i],kText);
    } else if (modal_ == AndroidModal::System) {
        renderSystemModal(r,assets,inField,snap.autoBattle,ffSpeed, snap.languageId, activeSlot, slotExists, saveSummaries);
    } else if (modal_ == AndroidModal::Quest) {
        renderQuestModal(r, snap);
    } else if (modal_ == AndroidModal::Map) {
        renderMapModal(r, assets, map, snap);
    }

    if (!toast.empty()) {
        float available=std::max(1.f,float(screenW_-safeL_-safeR_)-12*unit_);
        float center=safeL_+(screenW_-safeL_-safeR_)*.5f;
        if(modal_==AndroidModal::System && !sys_.compact) {
            available=sys_.close.x-sys_.frame.x-12*unit_;
            center=(sys_.close.x+sys_.frame.x)/2;
        }
        int scale=fit(available-12,toast,ts);
        auto msg=std::string_view(toast).substr(0,size_t(std::max(1.f,(available-12)/(6*scale))));
        float tw=r.measureText(msg,scale)+12,th=12*scale;
        float y=(modal_==AndroidModal::System && sys_.compact)?(screenH_-safeB_-th-4*unit_):(modal_==AndroidModal::System?sys_.close.cy()-th/2:safeT_+6*unit_);
        r.drawBevelPanel(center-tw/2,y,tw,th,kSurface,gold,1);
        r.drawTextCentered(center,y+2*scale,scale,msg,kText);
    }
}

void AndroidHud::renderSystemModal(Gpu2dRenderer& r,GpuUiAssets& assets,bool field,bool autoBattle,int speed,
                                  int language,int active,const std::array<bool,4>& exists,
                                  const std::array<native::SaveSlotSummary,4>& saves) {
    const auto& s=sys_;
    const auto& f=s.frame;
    active=std::clamp(active,0,3);
    const float u=unit_;
    const float bodySc=std::clamp(u*1.05f,2.0f,4.0f);
    const float hdrSc=std::clamp(u*1.28f,2.4f,4.6f);
    auto label=[&](RectF b,std::string_view text,Color4 color,float maxScale,bool center=true) {
        if(text.empty() || b.w<6 || b.h<8) return;
        const float fitW=(b.w-8.0f)/(6.0f*static_cast<float>(text.size()));
        const float fitH=(b.h-4.0f)/9.0f;
        const float sc=std::max(1.25f,std::min({maxScale,fitW,fitH}));
        const size_t maxChars=static_cast<size_t>(std::max(1.0f,(b.w-6.0f)/(6.0f*sc)));
        if(text.size()>maxChars) text=text.substr(0,maxChars);
        const float tw=6.0f*sc*static_cast<float>(text.size());
        const float tx=center?(b.cx()-tw*0.5f):b.x;
        r.drawTextScaled(tx,b.cy()-4.0f*sc,sc,sc,text,color);
    };
    auto button=[&](RectF b,std::string_view name,bool selected=false,bool enabled=true,bool danger=false) {
        if(selected && enabled) {
            r.drawBevelPanel(b.x,b.y,b.w,b.h,kAccent,gold,2);
            r.drawGradientRectV(b.x+2,b.y+2,b.w-4,b.h-4,gold,kAccent);
        } else iron(r,b.x,b.y,b.w,b.h,255,enabled?brass:Color4{72,62,54});
        label(b,name,!enabled?Color4{140,126,109}:selected?kOnAccent:danger?kDanger:kText,bodySc);
    };
    r.drawRect(0,0,screenW_,screenH_,{8,6,4,195});
    iron(r,f.x,f.y,f.w,f.h,255,brass,true);
    for(const auto& pane:{s.left,s.right}) iron(r,pane.x,pane.y,pane.w,pane.h,255);
    if(!s.compact) {
        r.drawBrassDivider(f.x+8*u,s.left.y-2*u,f.w-16*u,255);
        float gear=s.close.h*.58f;
        float x=s.slots[0].x;
        assets.drawGear(r,x,s.close.cy()-gear/2,gear,255);
        label({x+gear+6*u,s.close.y,s.slots[0].w-gear-8*u,s.close.h*.54f},"System Menu",gold,hdrSc,false);
        char title[48];
        if(active==3) std::snprintf(title,sizeof(title),"Save Tomes  /  AUTO Active");
        else std::snprintf(title,sizeof(title),"Save Tomes  /  S%d Active",active+1);
        label({x+gear+6*u,s.close.y+s.close.h*.52f,s.slots[0].w-gear-8*u,s.close.h*.44f},title,kMuted,bodySc*.92f,false);
        float headerW=s.close.x-s.opacity[0].x-3*u;
        label({s.opacity[0].x,s.close.y,headerW,s.close.h*.54f},"HUD & Gameplay",gold,hdrSc*.94f,false);
        label({s.opacity[0].x,s.close.y+s.close.h*.52f,headerW,s.close.h*.44f},
              "Touch HUD & Widescreen Controls",kMuted,bodySc*.86f,false);
    }
    if(s.compact) {
        auto b=s.close;
        iron(r,b.x,b.y,b.w,b.h,255);
        float size=std::min(b.w*.27f,b.h*.45f);
        assets.drawGear(r,b.x+2,b.cy()-size/2,size,255);
        label({b.x+size+2,b.y,b.w-size-2,b.h},gamepadActive_?"Close (B)":"Close",kText,bodySc);
    } else button(s.close,gamepadActive_?"Close (B)":"Close");
    for(int i=0;i<4;++i) {
        auto b=s.slots[i];
        const auto& sm=saves[i];
        iron(r,b.x,b.y,b.w,b.h,255,i==active?focus:brass);
        r.drawRect(b.x+2,b.y+3,2*u,b.h-6,gold);
        float x=b.x+6*u;
        const float right=b.x+b.w-5*u;
        char text[160];
        if(!exists[i]) {
            if(i == 3) std::snprintf(text,sizeof(text),"AUTO   Auto-Save (Empty)");
            else std::snprintf(text,sizeof(text),"S%d    Unwritten Tome",i+1);
            label({x,b.y,right-x,b.h},text,i==active?gold:kMuted,bodySc,false);
            continue;
        }
        float side=.59f*b.h;
        r.drawRect(x,b.cy()-side*.56f,side,side*1.12f,{239,225,196});
        const int portraitIdx = (sm.exists && sm.heroName == "Lasiel") ? 6 : 0;
        assets.drawMiniPortrait(r,portraitIdx,true,x,b.cy()-side*.56f,side,side*1.12f);
        x+=side+4*u;
        RectF seal{right-b.w*.20f,b.y+.09f*b.h,b.w*.20f,b.h*.31f};
        if(i==3) {
            r.drawBevelPanel(seal.x,seal.y,seal.w,seal.h,{53,39,25},gold,1);
            label(seal,"AUTO",gold,bodySc*.9f);
            std::snprintf(text,sizeof(text),"AUTO  %.36s",sm.exists?sm.heroName.c_str():"Auto-Save");
        } else {
            r.drawBevelPanel(seal.x,seal.y,seal.w,seal.h,{20,44,36},{46,111,88},1);
            label(seal,"Saved",{110,231,183},bodySc*.9f);
            std::snprintf(text,sizeof(text),"S%d  %.36s",i+1,sm.exists?sm.heroName.c_str():"Saved game");
        }
        label({x,b.y+.05f*b.h,seal.x-x-2,b.h*.36f},text,gold,bodySc,false);
        if(sm.exists) {
            std::snprintf(text,sizeof(text),"Lv.%d %s   %d G",sm.heroLevel,tomeClass_[i].c_str(),sm.gold);
            label({x,b.y+.40f*b.h,right-x,b.h*.28f},text,kText,bodySc*.9f,false);
            label({x,b.y+.68f*b.h,right-x,b.h*.28f},tomeMap_[i],kMuted,bodySc*.86f,false);
        }
    }
    button(s.actions[0],"Save",field && active<3,field && active<3);
    button(s.actions[1],"Load",false,exists[active]);
    const bool armed=deleteConfirmSlot_==active && inputTimeMs_<deleteDeadlineMs_;
    button(s.actions[2],armed?"Confirm":"Delete",armed,exists[active],true);
    for(int i=0;i<3;++i)
        button(s.opacity[i],i==0?"HUD 60%":i==1?"HUD 80%":"HUD 100%",opacityPct_==60+i*20);
    button(s.autoBattle,autoBattle?"Auto: ON":"Auto: OFF",autoBattle);
    char value[32];
    std::snprintf(value,sizeof(value),"Speed %dx",speed);
    button(s.speed,value,speed>1);
    button(s.language,language?"French":"English",true);
    button(s.pause,"Pause Menu",true,field);
    button(s.quest,"Quest Log",false);
    button(s.help,"Controls & Help");
    button(s.reimport,"Reimport Assets");
}

void AndroidHud::renderQuestModal(Gpu2dRenderer& r, const native::HudSnapshot& snap) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const auto& frame=sys_.frame;
    const auto& close=sys_.close;
    const float hdrSc=std::clamp(unit_*1.32f,2.4f,4.8f);
    const float bodySc=std::clamp(unit_*1.08f,2.0f,4.2f);
    r.drawRect(0,0,fw,fh,{0,0,0,175});
    iron(r,frame.x,frame.y,frame.w,frame.h,255,brass,true);
    r.drawTextScaled(frame.x+18*unit_,close.cy()-4.0f*hdrSc,hdrSc,hdrSc,"QUEST JOURNAL",gold);
    iron(r,close.x,close.y,close.w,close.h,255);
    const char* closeTxt = gamepadActive_ ? "Close (B)" : "Close";
    r.drawTextScaled(close.cx()-3.0f*bodySc*std::string_view(closeTxt).size(),close.cy()-4.0f*bodySc,bodySc,bodySc,closeTxt,kText);

    if (snap.quests.empty()) {
        const std::string_view empty1="No active quests.";
        const std::string_view empty2="Speak with villagers to begin.";
        r.drawTextScaled(frame.cx()-3.0f*hdrSc*empty1.size(),frame.cy()-12.0f*unit_,hdrSc,hdrSc,empty1,kText);
        r.drawTextScaled(frame.cx()-3.0f*bodySc*empty2.size(),frame.cy()+10.0f*unit_,bodySc,bodySc,empty2,kMuted);
        return;
    }
    const int idx = std::clamp(selectedQuestIdx_, 0, static_cast<int>(snap.quests.size()) - 1);
    const size_t rowMaxChars = static_cast<size_t>(std::max(8.0f, (questRow(0).w - 18.0f) / (6.0f * bodySc)));
    for(int i=0;i<std::min(8,int(snap.quests.size()));++i) {
        auto b=questRow(i);
        r.drawBevelPanel(b.x,b.y,b.w,b.h,i==idx?kAccent:kElevated,i==idx?gold:brass,1.5f);
        std::string title=snap.quests[i].title;
        if(title.size()>rowMaxChars) {
            title=(rowMaxChars>3)?(title.substr(0,rowMaxChars-3)+"..."):title.substr(0,rowMaxChars);
        }
        r.drawTextScaled(b.x+9,b.cy()-4.0f*bodySc,bodySc,bodySc,title,i==idx?kOnAccent:kText);
    }
    iron(r,sys_.right.x,sys_.right.y,sys_.right.w,sys_.right.h,255);
    const auto& q=snap.quests[idx];
    float dy=sys_.right.y+14.0f*unit_;
    const size_t detailCols = static_cast<size_t>(std::max(12.0f, (sys_.right.w - 28.0f) / (6.0f * bodySc)));
    const float lineAdvance = 13.0f * bodySc;
    auto line=[&](std::string_view text,Color4 color) {
        if(text.empty()) return;
        while(!text.empty() && dy + 8.0f * bodySc < sys_.right.y + sys_.right.h - 10.0f) {
            size_t take = std::min(detailCols, text.size());
            if (take < text.size()) {
                size_t sp = text.rfind(' ', take);
                if (sp != std::string_view::npos && sp > 0) take = sp;
            }
            r.drawTextScaled(sys_.right.x+14.0f,dy,bodySc,bodySc,text.substr(0,take),color);
            dy += lineAdvance;
            text.remove_prefix(take);
            while(!text.empty() && text.front() == ' ') text.remove_prefix(1);
        }
    };
    char buf[192];
    line(q.title,gold);
    if(!q.area.empty()) {std::snprintf(buf,sizeof(buf),"Area: %s",q.area.c_str());line(buf,kMuted);}
    if(!q.npc.empty()) {std::snprintf(buf,sizeof(buf),"NPC: %s",q.npc.c_str());line(buf,kMuted);}
    std::snprintf(buf,sizeof(buf),"%s (%d/%d)%s",q.objective.c_str(),q.current,q.required,q.complete?" [DONE]":"");
    line(buf,q.complete?Color4{110,231,183,255}:kText);
    if(!q.dropSource.empty()) {std::snprintf(buf,sizeof(buf),"Drop: %s",q.dropSource.c_str());line(buf,kMuted);}
    line(q.summary, kText);
}

void AndroidHud::renderMapModal(Gpu2dRenderer& r, GpuUiAssets& assets, const MapData& map,
                                const native::HudSnapshot& snap) {
    const float fw = static_cast<float>(screenW_), fh = static_cast<float>(screenH_);
    const auto& frame=sys_.frame;
    const auto& close=sys_.close;
    const auto world=worldMapButton();
    const float hdrSc=std::clamp(unit_*1.32f,2.4f,4.8f);
    const float bodySc=std::clamp(unit_*1.05f,2.0f,4.0f);
    r.drawRect(0,0,fw,fh,{0,0,0,175});
    iron(r,frame.x,frame.y,frame.w,frame.h,255,brass,true);
    r.drawTextScaled(frame.x+18*unit_,close.cy()-4.0f*hdrSc,hdrSc,hdrSc,"MAP OVERVIEW",gold);
    iron(r,close.x,close.y,close.w,close.h,255);
    const char* closeTxt = gamepadActive_ ? "Close (B)" : "Close";
    r.drawTextScaled(close.cx()-3.0f*bodySc*std::string_view(closeTxt).size(),close.cy()-4.0f*bodySc,bodySc,bodySc,closeTxt,kText);
    const float mapX=frame.x+12,mapY=close.y+close.h+6;
    const float mapW=frame.w-24,mapH=world.y-mapY-6;
    r.drawBevelPanel(mapX - 2, mapY - 2, mapW + 4, mapH + 4, kBg, kBorder, 2.0f);
    assets.drawMinimapTerrain(r,mapX,mapY,mapW,mapH);
    float fitX = mapX, fitY = mapY, fitW = mapW, fitH = mapH;
    assets.computeMinimapFitRect(mapX, mapY, mapW, mapH, fitX, fitY, fitW, fitH);
    if (map.width > 0 && map.height > 0) {
        for (const auto& mk : snap.markers) {
            const float px = fitX + std::clamp(static_cast<float>(mk.tileX) / map.width, 0.0f, 1.0f) * fitW;
            const float py = fitY + std::clamp(static_cast<float>(mk.tileY) / map.height, 0.0f, 1.0f) * fitH;
            const Color4 mc = (mk.kind == 0) ? Color4{80, 210, 235, 255}
                            : (mk.kind == 3 ? Color4{95, 225, 115, 255} : kAccent);
            r.drawCircle(px, py, 6.0f, mc, 14);
        }
        const int actIdx = std::clamp(snap.activePartyIdx, 0, 2);
        const float heroTileX = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldX) / 16.0f;
        const float heroTileY = static_cast<float>(snap.party[static_cast<size_t>(actIdx)].worldY) / 16.0f;
        const float hx = fitX + std::clamp(heroTileX / map.width, 0.0f, 1.0f) * fitW;
        const float hy = fitY + std::clamp(heroTileY / map.height, 0.0f, 1.0f) * fitH;
        r.drawCircle(hx, hy, 7.0f, {255, 255, 255, 255}, 14);
        r.drawCircle(hx, hy, 4.5f, kHpRed, 14);
    }

    r.drawBevelPanel(world.x,world.y,world.w,world.h,kAccent,kBorder,2);
    const std::string_view wmTxt="WORLD MAP";
    r.drawTextScaled(world.cx()-3.0f*bodySc*wmTxt.size(),world.cy()-4.0f*bodySc,bodySc,bodySc,wmTxt,kOnAccent);
}

} // namespace inotia3::android
