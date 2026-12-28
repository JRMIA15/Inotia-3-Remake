#include "android_hud.hpp"
#include "carnia_glyphs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace inotia3::android {

namespace {

// Android menu palette, shared visually with the native phone widgets.
constexpr Color4 kBg      {13,  22,  31,  248};
constexpr Color4 kSurface {17,  23,  34,  240};
constexpr Color4 kText    {245, 236, 216, 255}; // #F5ECD8
constexpr Color4 kMuted   {196, 181, 155, 255}; // #C4B59B
constexpr Color4 kAccent  {229, 169, 60,  255}; // #E5A93C
constexpr Color4 kDanger  {255, 138, 122, 255}; // #FF8A7A
constexpr Color4 kHpRed   {198, 56,  48,  255};
constexpr Color4 kExpGold {229, 169, 60,  255};

constexpr Color4 brass{182,121,64,255}, gold{242,194,88,255};
Color4 fade(Color4 c,uint8_t a) { c.a=a; return c; }
void iron(Gpu2dRenderer& r,float x,float y,float w,float h,uint8_t a,Color4 rim=brass,bool rivets=false) {
    const float t=std::clamp(std::round(std::min(w,h)*.022f),1.f,4.f);
    r.drawRect(x,y,w,h,{17,23,34,a});
    r.drawRect(x,y,w,t*3,{42,52,63,a});
    r.drawBorder(x,y,w,h,t,{25,13,10,a});
    r.drawBorder(x+t,y+t,w-2*t,h-2*t,t,fade(rim,a));
    r.drawRect(x+2*t,y+2*t,w-4*t,t,{253,196,111,uint8_t(a/2)});
    r.drawRect(x+2*t,y+h-3*t,w-4*t,t,{80,43,24,a});
    if (rivets) for (int dx : {-1,1}) for (int dy : {-1,1}) {
        const float cx=dx>0?x+3*t:x+w-3*t, cy=dy>0?y+3*t:y+h-3*t;
        r.drawRect(cx+(dx>0?-2:-8)*t,cy-t,10*t,2*t,fade(brass,a));
        r.drawRect(cx-t,cy+(dy>0?-2:-8)*t,2*t,10*t,fade(brass,a));
        r.drawDiamond(cx,cy,3*t,fade(gold,a));
        r.drawDiamond(cx,cy,1.7f*t,{40,123,107,a});
    }
}

void buttonFace(Gpu2dRenderer& r,float x,float y,float w,float h,uint8_t a,
                bool active=false,bool enabled=true,bool danger=false) {
    const float p=std::clamp(std::round(h/35.f),1.f,4.f);
    r.drawRect(x,y,w,h,{9,15,23,a});
    if(!enabled) {
        r.drawBorder(x+p,y+p,w-2*p,h-2*p,p,{66,93,104,a});
        return;
    }
    const Color4 rim=danger?Color4{255,147,95}:active?gold:Color4{100,211,193};
    const Color4 top=danger?Color4{151,55,33}:active?Color4{139,72,24}:Color4{38,88,91};
    const Color4 lower=danger?Color4{100,28,23}:active?Color4{124,64,26}:Color4{24,57,65};
    r.drawBorder(x+p,y+p,w-2*p,h-4*p,p,fade(rim,a));
    r.drawRect(x+2*p,y+2*p,w-4*p,h-6*p,fade(lower,a));
    r.drawRect(x+2*p,y+2*p,w-4*p,.40f*h,fade(top,a));
    r.drawRect(x+3*p,y+2*p,w-6*p,p,fade(active?kText:danger?gold:Color4{155,239,215},a));
    r.drawRect(x+2*p,y+h-6*p,w-4*p,2*p,{10,22,31,a});
    if(active) for(float edge:{x+p,x+w-3*p}) r.drawRect(edge,y+2*p,2*p,h-6*p,fade(gold,a));
}

namespace art = native::phone_art;
void glyphAt(Gpu2dRenderer& r, art::Glyph id,float cx,float cy,float size,uint8_t alpha=255) {
    const float step=std::max(1.f,std::floor(size/13.f));
    const float x=std::round(cx-6.5f*step),y=std::round(cy-6.5f*step);
    art::glyph(id,[&](int col,int row,int length,unsigned rgb){
        r.drawRect(x+col*step,y+row*step,length*step,step,
                   {uint8_t(rgb>>16),uint8_t(rgb>>8),uint8_t(rgb),alpha});
    });
}

void fittedText(Gpu2dRenderer& r, float x,float cy,float width,std::string_view text,
                float limit,Color4 color,bool centered=true) {
    if(text.empty() || width<=0) return;
    const float scale=std::min(limit,width/(6.f*text.size()));
    if(scale<=0) return;
    const float left=centered ? x+(width-6*scale*text.size())*.5f : x;
    r.drawTextScaled(std::round(left),std::round(cy-4*scale),scale,scale,text,color);
}

void iconButton(Gpu2dRenderer& r,float x,float y,float w,float h,art::Glyph icon,
                std::string_view name,float size,bool selected=false,bool enabled=true,bool danger=false) {
    buttonFace(r,x,y,w,h,255,selected,enabled,danger);
    const float pad=std::min(w*.09f,h*.19f), gap=std::min(w*.05f,h*.14f);
    const float dim=13.f*std::max(1.f,std::floor(std::min(w*.21f,h*.53f)/13.f));
    const float available=w-2*pad-dim-gap;
    const float tw=std::min(available,6.f*name.size()*size);
    const float left=x+(w-dim-gap-tw)/2, cy=y+h*.465f;
    glyphAt(r,icon,left+dim*.5f,cy,dim,enabled?255:115);
    fittedText(r,left+dim+gap,cy,tw,name,size,
               !enabled?Color4{172,149,126}:selected?Color4{255,232,158}:kText);
}

inline int uiScaleFor(int screenH) {
    if (screenH >= 1000) return 3;
    if (screenH >= 600) return 2;
    return 1;
}

} // namespace

uint8_t AndroidHud::hudAlpha(uint8_t base) const {
    const int percent=fieldDimmed_ ? (opacityPct_+2)/4 : opacityPct_;
    return static_cast<uint8_t>((base*percent+50)/100);
}

void AndroidHud::setOpacityPercent(int pct) {
    opacityPct_=std::clamp(pct,0,100);
}

void AndroidHud::resetPointers() {
    joyPointerId_ = -1;
    atkPointerId_ = -1;
    joyBaseCx_=joyRestCx_; joyBaseCy_=joyRestCy_;
    joyX_ = 0.0f;
    joyY_ = 0.0f;
    gameTouchPointerId_ = -1;
    opacityPointer_ = -1;
    soundPointer_ = -1;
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
    const float soundW = std::min(width*.92f, 460*dp);
    const float soundH = std::min(height*.94f, 238*dp);
    const float sx = safeL_ + (width-soundW)/2, sy = safeT_ + (height-soundH)/2;
    sound_.frame = {sx,sy,soundW,soundH};
    sound_.back = {sx+.74f*soundW,sy+.05f*soundH,.21f*soundW,.19f*soundH};
    for (int i=0; i<2; ++i)
        sound_.sliders[i] = {sx+.08f*soundW,sy+(.405f+i*.33f)*soundH,.84f*soundW,.20f*soundH};

    // Always force Dynamic Widescreen Fill (zero Classic 3:2 Fit on Android)
    logicalH_ = 320;
    logicalW_ = std::max(480, static_cast<int>(std::lround(320.0 * fw / std::max(1.0f, fh))));
    vp_ = {0, 0, screenW_, screenH_};

    const bool compact=height<300*dp;
    const bool shallow=height<254*dp;
    joyRadius_=std::min(56*dp,height*.19f);
    const float insetX=std::min(32*dp,width*.045f);
    const float insetY=std::min(22*dp,height*(compact?.035f:.06f));
    joyRestCx_=sl+joyRadius_+insetX;
    joyRestCy_=sb-joyRadius_-insetY;
    if(joyPointerId_<0) { joyBaseCx_=joyRestCx_; joyBaseCy_=joyRestCy_; }

    // Top-LEFT: compact Minimap + ONLY 2 clean utility buttons (MENU & SYS; quests live under Adventure)
    const float mapW=std::max(minTap,std::min(width*.145f,108*dp));
    const float mapH=(compact?64:74)*dp;
    minimapRect_={sl,st,mapW,mapH};
    const float utilW=std::max(minTap,60*dp);
    const float utilH=(mapH-gap)*0.5f;
    btnMenu_={minimapRect_.x+minimapRect_.w+gap,st,utilW,utilH};
    btnSys_={btnMenu_.x,st+utilH+gap,utilW,utilH};
    btnMenuSys_={sl,st,utilW,minTap};

    // Top-RIGHT: HP, MP and XP for the leader, two small HP/MP portraits below
    const float card=std::max(2*minTap+gap,std::min({width*.235f,142*dp}));
    const float leaderH=(compact?39:44)*dp;
    const float compH=29*dp;
    partyRects_[0]={sr-card,st,card,leaderH};
    for(int i=0;i<2;++i) partyRects_[i+1]={sr-card+i*(card+gap)*0.5f,st+leaderH+gap,(card-gap)*0.5f,compH};

    const float diameter=(compact?60:72)*dp;
    btnAtk_={sr-insetX-diameter,sb-insetY-diameter,diameter,diameter};
    const float inner=(compact?64:74)*dp,outer=inner+51*dp;
    for(int i=0;i<6;++i) {
        float theta=(i<3 ? 180-45*i : (shallow?180-24*(i-3):174-27*(i-3)))*.01745329252f;
        float radius=i<3?inner:outer;
        slotRects_[i]={btnAtk_.cx()+std::cos(theta)*radius-minTap/2,
                       btnAtk_.cy()-std::sin(theta)*radius-minTap/2,minTap,minTap};
    }
    // Page selector, clear of joystick and skill orbs
    const float maxPageX = slotRects_[3].x - minTap - gap;
    btnPage_ = {maxPageX, sb - insetY - minTap, minTap, minTap};
    btnInteract_={maxPageX,btnPage_.y-minTap-gap,minTap,minTap};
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
    s.audio=cell(right,0,1,3);
    s.opacity=cell(right,1,0,1);
    s.left={left-pad,top+step,col+2*pad,h-step-2*gap};
    s.right={right-pad,s.left.y,s.left.w,s.left.h};
    if (shortPanel) {
        for(int i=0;i<4;++i) s.slots[i]=cell(left,1+i/2,i%2,2);
        for(int i=0;i<3;++i) s.actions[i]=cell(left,3,i,3);
        s.autoBattle=cell(right,2,0,2);
        s.attack=cell(right,2,1,2);
        s.settings=cell(right,3,0,2);
        s.title=cell(right,3,1,2);
        s.help=cell(left,0,0,2);
        s.reimport=cell(left,0,1,2);
    } else {
        for(int i=0;i<4;++i) {
            s.slots[i]=cell(left,i+1,0,1);
            s.slots[i].y-=inset;
            s.slots[i].h+=2*inset;
        }
        for(int i=0;i<3;++i) s.actions[i]=cell(left,5,i,3);
        s.autoBattle=cell(right,2,0,2);
        s.attack=cell(right,2,1,2);
        s.settings=cell(right,3,0,2);
        s.help=cell(right,3,1,2);
        s.reimport=cell(right,4,0,2);
        s.title=cell(right,4,1,2);
    }
}

AndroidHud::RectF AndroidHud::worldMapButton() const {
    const auto& b=sys_.right;
    return {b.x+6*unit_,b.y+b.h*.79f,b.w-12*unit_,b.h*.18f};
}

void AndroidHud::handleSystem(float x,float y,bool field,const std::array<bool,4>& exists,AndroidHudAction& out) {
    const auto& s=sys_;
    const bool confirm=deleteConfirmSlot_==activeSlot_ && inputTimeMs_<deleteDeadlineMs_;
    cancelDelete();
    if(!s.frame.contains(x,y) || s.close.contains(x,y)) { closeModal(); return; }
    for(int i=0;i<(exists[3]?4:3);++i) if(s.slots[i].contains(x,y)) {out.selectSlot=i;return;}
    if(s.audio.contains(x,y)) openSound();
    else if(s.actions[0].contains(x,y) && field && activeSlot_ < 3) out.saveSlot=activeSlot_;
    else if(s.actions[1].contains(x,y) && exists[activeSlot_]) out.loadSlot=activeSlot_;
    else if(s.actions[2].contains(x,y) && exists[activeSlot_]) {
        if(confirm) out.deleteSlot=activeSlot_;
        else { deleteConfirmSlot_=activeSlot_; deleteDeadlineMs_=inputTimeMs_+3000.; }
    } else if(s.autoBattle.contains(x,y) && field) out.toggleAutoBattle=true;
    else if(s.attack.contains(x,y)) {
        if(field) out.cycleAttack=true;
        else out.cycleLanguage=true;
    }
    else if(s.settings.contains(x,y) && field) { closeModal(); out.openSettings=true; }
    else if(s.title.contains(x,y) && field) { closeModal(); out.returnTitle=true; }
    else if(s.help.contains(x,y)) { openHelp(); returnToSystem_=true; }
    else if(s.reimport.contains(x,y)) out.reimportAssets=true;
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

    if (modal_ == AndroidModal::Sound) {
        if (action == 0 && soundPointer_ < 0) {
            if (sound_.back.contains(px,py) || !sound_.frame.contains(px,py)) {
                closeModal();
                return out;
            }
            for (int i=0; i<2; ++i) {
                const auto& b = sound_.sliders[i];
                if (py >= b.y && py < b.y+b.h) {
                    soundPointer_ = pointerId;
                    soundChannel_ = i;
                    break;
                }
            }
        }
        if (pointerId == soundPointer_ && soundPointer_ >= 0) {
            const auto& b = sound_.sliders[soundChannel_];
            out.soundChannel = soundChannel_;
            out.soundLevel = int(std::round(100.f*std::clamp((px-b.x)/b.w,0.f,1.f)));
            if (action >= 2) soundPointer_ = -1;
        }
        return out;
    }
    if(modal_==AndroidModal::System) {
        if(action==0 && opacityPointer_<0 && sys_.opacity.contains(px,py)) {
            cancelDelete();
            opacityPointer_=pointerId;
        }
        if (opacityPointer_>=0) {
            if (pointerId!=opacityPointer_) return out;
            const auto track=sys_.track();
            setOpacityPercent(int(std::round(100.f*(px-track.x)/track.w)));
            if (action>=2) {
                opacityPointer_=-1;
                out.setOpacityPct=opacityPct_;
            }
        } else if(action==0) handleSystem(px,py,inField,slotExists,out);
        return out;
    }
    // 1. Active modal intercepts touches
    if (modal_ != AndroidModal::None) {
        if (action == 0) {
            if(sys_.close.contains(px,py) || !sys_.frame.contains(px,py)) {
                closeModal();
                return out;
            }
            if (modal_ == AndroidModal::Map) {
                touchMap(px,py,out);
            }
        }
        return out;
    }

    // Resolve HUD buttons before claiming the floating stick pointer.
    if (action == 0) {
        if (inField) {
            if (btnSys_.contains(px, py)) { resetPointers(); modal_ = AndroidModal::System; deleteConfirmSlot_ = -1; return out; }
            if (minimapRect_.contains(px, py)) { resetPointers(); modal_ = AndroidModal::Map; return out; }
            if (btnMenu_.contains(px, py)) { resetPointers(); out.menuPressed = true; return out; }
            if (btnAtk_.roundHit(px, py)) { atkPointerId_ = pointerId; out.attackPressed = true; return out; }
            if (btnInteract_.roundHit(px,py)) { out.interactPressed=true; return out; }
            if (btnPage_.roundHit(px, py)) { out.togglePage = true; return out; }
            for (int i = 0; i < 6; ++i) {
                if (slotRects_[static_cast<size_t>(i)].roundHit(px, py)) { out.castSlot = i; return out; }
            }
            for (int i = 0; i < 3; ++i) {
                int member=memberForRow(i,std::clamp(snap.activePartyIdx,0,2));
                auto target=partyRects_[i];
                if (i>0) target.h=std::max(target.h,44*unit_);
                if (snap.party[member].present && target.contains(px,py)) {
                    out.switchParty=member;
                    return out;
                }
            }
        } else {
            // Only show discreet SYS on Title and SKIP on skippable Cutscene; pass all other touches straight through.
            if (snap.mode == native::AppMode::Title && btnMenuSys_.contains(px, py)) {
                resetPointers();
                modal_ = AndroidModal::System;
                deleteConfirmSlot_ = -1;
                return out;
            }
            if (inCutscene && snap.choices.empty() && snap.cutsceneSkippable && btnSkip_.contains(px, py)) {
                resetPointers();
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
    uint8_t alpha = hudAlpha(224);
    auto dimOverActor=[&](RectF b) {
        fieldDimmed_=false;
        for (int i=0;i<snap.fieldActorCount;++i) {
            const auto& actor=snap.fieldActors[i];
            if (actor.x*screenW_<b.x+b.w && (actor.x+actor.w)*screenW_>b.x &&
                actor.y*screenH_<b.y+b.h && (actor.y+actor.h)*screenH_>b.y) {
                fieldDimmed_=true;
                break;
            }
        }
        alpha=hudAlpha(224);
    };
    const bool inField = (snap.mode == native::AppMode::Gameplay);
    const bool inCutscene = (snap.mode == native::AppMode::Cutscene);

    auto ink=[&](Color4 c){return fade(c,hudAlpha(255));};
    auto fit=[&](float width,std::string_view label,int scale) {
        return std::max(1,std::min(scale,int(width/(6*std::max<size_t>(1,label.size())))));
    };
    auto drawBtn=[&](RectF b,std::string_view label,bool accent=false) {
        const uint8_t a=inField?hudAlpha(255):255;
        buttonFace(r,b.x,b.y,b.w,b.h,a,accent);
        if(label=="SYS" || label=="MENU") {
            const float size=13*std::max(1.f,std::floor(std::min(.49f*b.h,.26f*b.w)/13.f));
            const float labelW=b.w*.75f-size;
            glyphAt(r,label=="SYS"?art::Gear:art::Tome,b.x+.11f*b.w+size/2,b.cy()-unit_,size,a);
            fittedText(r,b.x+.17f*b.w+size,b.cy()-unit_,labelW,label,ts+1,fade(accent?gold:kText,a));
            return;
        }
        int scale=fit(b.w-8,label,ts+1);
        r.drawTextCentered(b.cx(),b.cy()-4*scale,scale,label,fade(accent?gold:kText,a));
    };

    if (inField && modal_==AndroidModal::None && opacityPct_>0) {
        const int leader=std::clamp(snap.activePartyIdx,0,2);
        const RectF& card=partyRects_[0];
        const auto& hero=snap.party[leader];
        const int chipRows=(std::min(6,int(snap.activeBuffs.size()))+1)/2;
        dimOverActor({card.x,card.y,card.w,card.h+33*unit_+chipRows*43.f});
        iron(r,card.x,card.y,card.w,card.h,alpha,gold,true);
        float face=card.h*.68f;
        float left=card.x+unit_*5;
        r.drawRect(left-unit_,card.cy()-face*.56f-unit_,face+2*unit_,face*1.12f+2*unit_,ink(gold));
        r.drawGradientRectV(left,card.cy()-face*.56f,face,face*1.12f,ink({126,76,49}),ink({46,26,20}));
        assets.drawMiniPortrait(r,hero.portraitIdx,true,left,card.cy()-face*.56f,face,face*1.12f,hudAlpha(255));
        left+=face+4*unit_;
        float width=card.x+card.w-left-4*unit_;
        char buf[80];
        std::snprintf(buf,sizeof(buf),"%.10s Lv.%d",hero.name.c_str(),hero.level);
        const int size=fit(width,buf,ts+1);
        r.drawTextShadowed(left,card.y+.18f*card.h-4*size,size,buf,ink(gold));
        auto vial=[&](const char* pfx,float y,int cur,int cap,Color4 low,Color4 high) {
            float h=card.h*.21f;
            float f=std::clamp(float(cur)/std::max(1,cap),0.f,1.f);
            r.drawBevelPanel(left,y,width,h,ink(kBg),ink(brass),1);
            if(f>0) {
                r.drawRect(left+1,y+1,(width-2)*f,h-2,ink(low));
                r.drawRect(left+1,y+1,(width-2)*f,h*.4f,ink(high));
                r.drawRect(left+1,y+1,(width-2)*f,std::max(1.f,h*.09f),fade(kText,hudAlpha(150)));
                for(int i=1;i<5;++i) r.drawRect(left+width*i/5,y+1,unit_*.6f,h-2,fade(kBg,hudAlpha(105)));
            }
            std::snprintf(buf,sizeof(buf),"%s %d/%d",pfx,cur,cap);
            int scale=fit(width-4,buf,std::min(ts,int(h/9)));
            r.drawTextCenteredShadowed(left+width*.5f,y+h*.5f-4*scale,scale,buf,ink(kText));
        };
        vial("HP",card.y+card.h*.34f,hero.hp,hero.maxHp,{151,33,40},{226,63,44});
        vial("MP",card.y+card.h*.58f,hero.mp,hero.maxMp,{30,63,136},{49,141,216});
        float xp=hero.nextExp?std::clamp(float(hero.exp)/hero.nextExp,0.f,1.f):0.f;
        r.drawRect(left,card.y+card.h*.84f,width,card.h*.07f,ink(kBg));
        if(xp>0) r.drawRect(left,card.y+card.h*.84f,width*xp,card.h*.07f,ink(kExpGold));
        float bottom=card.y+card.h;
        for(int row=1;row<=2;++row) {
            const auto& m=snap.party[memberForRow(row,leader)];
            if (!m.present) continue;
            const auto b=partyRects_[row];
            bottom=b.y+b.h;
            iron(r,b.x,b.y,b.w,b.h,alpha,m.hp*4<m.maxHp?kDanger:brass);
            const float d=std::min(b.h-5*unit_,b.w*.36f);
            assets.drawMiniPortrait(r,m.portraitIdx,true,b.x+2*unit_,b.cy()-d/2,d,d,hudAlpha(255));
            const float x=b.x+d+4*unit_, w=b.w-d-7*unit_, h=b.h*.24f;
            if (m.hp<=0) {
                fittedText(r,x,b.cy(),w,"KO",unit_*1.4f,ink(kDanger));
                continue;
            }
            auto meter=[&](float y,int value,int cap,Color4 color) {
                const float fraction=std::clamp(float(value)/std::max(1,cap),0.f,1.f);
                r.drawRect(x,y,w,h,ink(kBg));
                if (fraction>0) {
                    r.drawRect(x,y,w*fraction,h,ink(color));
                    r.drawRect(x,y,w*fraction,std::max(1.f,h*.22f),fade(kText,hudAlpha(100)));
                }
            };
            meter(b.y+b.h*.21f,m.hp,m.maxHp,kHpRed);
            meter(b.y+b.h*.55f,m.mp,m.maxMp,{55,133,221});
        }
        if (!snap.activeBuffs.empty()) {
            const float startY=bottom+3*unit_;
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

        const auto& mm=minimapRect_;
        dimOverActor(mm);
        iron(r,mm.x,mm.y,mm.w,mm.h,alpha,gold,true);
        const float margin=4*unit_, footer=15*unit_;
        RectF area{mm.x+margin,mm.y+margin,mm.w-2*margin,mm.h-footer-2*margin};
        RectF fitBox;
        assets.computeMinimapFitRect(area.x,area.y,area.w,area.h,fitBox.x,fitBox.y,fitBox.w,fitBox.h);
        assets.drawMinimapTerrain(r,area.x,area.y,area.w,area.h,hudAlpha(255));
        mapCols_=map.width; mapRows_=map.height;
        drawMarkers(r,snap,fitBox,true);
        r.drawRect(area.x,area.y+area.h,area.w,unit_,ink(brass));
        const float textY=area.y+area.h+footer*.56f;
        const int maxChars=std::max(6,int((area.w-16*unit_)/(6*std::max(1.f,unit_*.54f))));
        auto title=std::string_view(snap.mapName).substr(0,maxChars);
        fittedText(r,area.x+2*unit_,textY,area.w-17*unit_,title,unit_*.77f,ink(kText),false);
        glyphAt(r,art::Globe,area.x+area.w-6*unit_,textY,11*unit_,hudAlpha(255));

        dimOverActor(btnMenu_);
        drawBtn(btnMenu_,"MENU");
        dimOverActor(btnSys_);
        drawBtn(btnSys_,"SYS",snap.autoBattle || ffSpeed>1);

        dimOverActor({joyBaseCx_-joyRadius_,joyBaseCy_-joyRadius_,2*joyRadius_,2*joyRadius_});
        assets.drawStick(r,joyBaseCx_,joyBaseCy_,joyRadius_,joyX_,joyY_,joyPointerId_>=0,hudAlpha(255));

        dimOverActor(btnAtk_);
        // A pixel blade drawn at whole pixels, with mirrored hilt for the crossed variant.
        const float ax=btnAtk_.cx(),ay=btnAtk_.cy(),ar=btnAtk_.w*.5f;
        const bool pressed=atkPointerId_>=0;
        if (!assets.drawAttackButton(r,btnAtk_.x,btnAtk_.y,btnAtk_.w,pressed,hudAlpha(255))) {
            r.drawCircle(ax,ay,ar,ink(kBg));
            r.drawRing(ax,ay,ar*.93f,ar*.98f,ink(pressed?kText:gold),40);
        }
        const float px=std::max(1.f,std::floor(ar/11));
        const float by=std::round(ay)+(pressed?px:0);
        if (attackStyle_==2) {
            const int sc=fit(ar*1.45f,"ATK",ts*2);
            r.drawTextCenteredShadowed(ax,by-4*sc,sc,"ATK",ink(kText));
        } else {
            auto blade=[&](int direction) {
                auto pixel=[&](int x,int y,int n,Color4 c) {
                    r.drawRect(std::round(ax+(direction*x-n*.5f)*px),std::round(by+(y-n*.5f)*px),n*px,n*px,ink(c));
                };
                for(int i=-6;i<=5;++i) pixel(i,-i,3,kBg);
                for(int i=-3;i<=5;++i) {
                    pixel(i,-i,2,{149,167,177});
                    pixel(i,-i-1,1,kText);
                }
                pixel(6,-6,1,kText);
                for(int i=-6;i<-3;++i) pixel(i,-i,1,{177,97,45});
                for(int i=-2;i<=2;++i) pixel(-3+i,3+i,1,gold);
                pixel(-3,3,2,gold);
                pixel(-6,6,2,gold);
            };
            if (attackStyle_==0) blade(-1);
            blade(1);
        }

        // Page selector (matching skill orb style)
        auto medallion=[&](RectF b,const char* txt,bool active) {
            dimOverActor(b);
            const float sz=b.w;
            r.drawCircle(b.cx(),b.cy(),sz*.46f,fade(active?Color4{46,36,22}:kBg,hudAlpha(215)));
            if(!assets.drawSocket(r,active,b.x,b.y,sz,hudAlpha(255)))
                r.drawRing(b.cx(),b.cy(),sz*.42f,sz*.49f,ink(active?gold:brass));
            const int sc=fit(sz-8,txt,tsSm);
            r.drawTextCenteredShadowed(b.cx(),b.cy()-4*sc,sc,txt,ink(active?gold:kText));
        };
        medallion(btnInteract_,"ACT",true);
        medallion(btnPage_,snap.shortcutPage?"PG B":"PG A",snap.shortcutPage!=0);
        for(int i=0;i<6;++i) {
            auto b=slotRects_[i];
            dimOverActor(b);
            const auto& slot=snap.slots[i];
            float sz=b.w;
            r.drawCircle(b.cx(),b.cy(),sz*.47f,fade(kBg,alpha));
            if(!assets.drawSocket(r,slot.occupied,b.x,b.y,sz,hudAlpha(255)))
                r.drawRing(b.cx(),b.cy(),sz*.43f,sz*.49f,ink(i<3?gold:brass));
            const bool dim=slot.lowMp || (slot.kind==2 && slot.itemCount==0);
            float side=.59f*sz, x=b.cx()-side/2,y=b.cy()-side/2;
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
        fieldDimmed_=false;
    } else {
        // Non-gameplay screens: discreet non-overlapping corner triggers (tap anywhere to advance dialog)
        if (modal_==AndroidModal::None && snap.mode == native::AppMode::Title) drawBtn(btnMenuSys_, "SYS");
        if (modal_==AndroidModal::None && inCutscene && snap.choices.empty() && snap.cutsceneSkippable) {
            drawBtn(btnSkip_, "SKIP");
        }
    }

    if (modal_ == AndroidModal::Sound) {
        renderSound(r);
        return;
    }
    if (modal_ == AndroidModal::Help) {
        const auto& frame=sys_.frame;
        const auto& close=sys_.close;
        const float hdrSc = std::clamp(unit_ * 1.32f, 2.4f, 4.8f);
        const float bodySc = std::clamp(unit_ * 1.05f, 2.0f, 4.0f);
        r.drawRect(0,0,screenW_,screenH_,{0,0,0,175});
        iron(r,frame.x,frame.y,frame.w,frame.h,255,brass,true);
        r.drawTextScaled(frame.x+18*unit_,close.cy()-4.0f*hdrSc,hdrSc,hdrSc,"Controls & Help",gold);
        buttonFace(r,close.x,close.y,close.w,close.h,255);
        const char* closeTxt = gamepadActive_ ? "Close (B)" : "Close";
        r.drawTextScaled(close.cx()-3.0f*bodySc*std::string_view(closeTxt).size(),close.cy()-4.0f*bodySc,bodySc,bodySc,closeTxt,kText);
        const char* lines[] = {
            "Sword attacks. ACT or B talks or uses objects.",
            "Status: tap + to spend one point.",
            "Gear: drag a fortifying book onto gear.",
            "Drop: choose a quantity, then confirm.",
            "Skills: review changes before spending SP.",
            "Tap a learned leader skill to set a slot.",
            "Quests: tap Track to show directions.",
            "SYS: saves, settings and return to title."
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
        renderSystemModal(r,assets,inField,snap.autoBattle,snap.languageId, activeSlot, slotExists, saveSummaries);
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
        float y = (modal_ == AndroidModal::System) ? (screenH_ - safeB_ - th - 4 * unit_) : (safeT_ + 6 * unit_);
        r.drawBevelPanel(center-tw/2,y,tw,th,kSurface,gold,1);
        r.drawTextCentered(center,y+2*scale,scale,msg,kText);
    }
}

void AndroidHud::openSound() {
    returnToSystem_ = modal_ == AndroidModal::System;
    modal_ = AndroidModal::Sound;
    soundChannel_ = 0;
    cancelDelete();
    resetPointers();
}

void AndroidHud::renderSound(Gpu2dRenderer& r) const {
    const auto& f = sound_.frame;
    const auto& back = sound_.back;
    const float u = std::min(f.w/460.f, f.h/238.f);
    r.drawRect(0,0,screenW_,screenH_,{5,10,17,125});
    iron(r,f.x,f.y,f.w,f.h,205,brass,true);
    glyphAt(r,art::Audio,f.x+.085f*f.w,back.cy(),26*u);
    fittedText(r,f.x+.14f*f.w,back.cy(),f.w*.48f,"Sound",1.9f*u,gold,false);
    buttonFace(r,back.x,back.y,back.w,back.h,255);
    fittedText(r,back.x,back.cy()-u,back.w,gamepadActive_?"B Back":"Back",1.3f*u,kText);
    r.drawBrassDivider(f.x+.05f*f.w,f.y+.27f*f.h,.90f*f.w,255);
    for (int i=0; i<2; ++i) {
        const auto& b = sound_.sliders[i];
        const bool focused = soundChannel_ == i && (gamepadActive_ || soundPointer_ >= 0);
        const float labelY = b.y-.045f*f.h;
        fittedText(r,b.x,labelY,b.w*.75f,i?"Sound effects (SFX)":"Music (BGM)",1.45f*u,focused?gold:kText,false);
        char value[8];
        std::snprintf(value,sizeof(value),"%d%%",soundLevels_[i]);
        fittedText(r,b.x+b.w-43*u,labelY,43*u,value,1.45f*u,gold);
        const float progress = b.w*soundLevels_[i]/100.f;
        const float x = b.x+progress, y = b.cy();
        r.drawBevelPanel(b.x-2*u,y-6*u,b.w+4*u,12*u,kBg,focused?gold:brass,2*u);
        if (progress>0) r.drawGradientRectV(b.x,y-4*u,progress,8*u,gold,brass);
        r.drawDiamond(x,y,13*u,kBg);
        r.drawDiamond(x,y,11*u,focused?kText:gold);
        r.drawDiamond(x,y,7*u,{40,123,107,255});
    }
}

void AndroidHud::renderSystemModal(Gpu2dRenderer& r,GpuUiAssets& assets,bool field,bool autoBattle,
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
    auto button=[&](RectF b,art::Glyph icon,std::string_view name,bool selected=false,bool enabled=true,bool danger=false) {
        iconButton(r,b.x,b.y,b.w,b.h,icon,name,bodySc,selected,enabled,danger);
    };
    r.drawRect(0,0,screenW_,screenH_,{5,10,17,125});
    iron(r,f.x,f.y,f.w,f.h,205,brass,true);
    for(const auto& pane:{s.left,s.right}) iron(r,pane.x,pane.y,pane.w,pane.h,128);
    if(!s.compact) {
        r.drawBrassDivider(f.x+8*u,s.left.y-2*u,f.w-16*u,255);
        float gear=s.close.h*.58f;
        float x=s.slots[0].x;
        assets.drawGear(r,x,s.close.cy()-gear/2,gear,255);
        label({x+gear+6*u,s.close.y,s.slots[0].w-gear-8*u,s.close.h*.54f},"Save files",gold,hdrSc,false);
        char title[48];
        if(checkpointSlot_>=0) std::snprintf(title,sizeof(title),"Playing from S%d",checkpointSlot_+1);
        else std::snprintf(title,sizeof(title),field?"Save to enable checkpoints":"Load a saved game");
        label({x+gear+6*u,s.close.y+s.close.h*.52f,s.slots[0].w-gear-8*u,s.close.h*.44f},title,kMuted,bodySc*.92f,false);
        float headerW=s.audio.x-s.opacity.x-3*u;
        label({s.opacity.x,s.close.y,headerW,s.close.h*.54f},"Game controls",gold,hdrSc*.94f,false);
        label({s.opacity.x,s.close.y+s.close.h*.52f,headerW,s.close.h*.44f},
              "HUD opacity",kMuted,bodySc*.86f,false);
    }
    button(s.audio,art::Audio,"Sound");
    button(s.close,art::Close,gamepadActive_?"Close (B)":"Close");
    for(int i=0;i<4;++i) {
        auto b=s.slots[i];
        if (i==3 && !exists[i]) {
            if (field && checkpointSlot_>=0) {
                char info[64];
                std::snprintf(info,sizeof(info),"Auto-save  >  S%d",checkpointSlot_+1);
                label({b.x,b.y,b.w,b.h*.52f},info,gold,bodySc);
                label({b.x,b.cy(),b.w,b.h*.48f},"After quests and boss battles",kMuted,bodySc*.92f);
            } else label(b,field?"Save first to enable auto-save":"Select a slot to load",kMuted,bodySc);
            continue;
        }
        const auto& sm=saves[i];
        buttonFace(r,b.x,b.y,b.w,b.h,255,i==active);
        r.drawRect(b.x+2,b.y+3,2*u,b.h-6,gold);
        float x=b.x+6*u;
        const float right=b.x+b.w-5*u;
        char text[160];
        if(!exists[i]) {
            std::snprintf(text,sizeof(text),"S%d    Unwritten Tome",i+1);
            label({x,b.y,right-x,b.h},text,i==active?gold:kMuted,bodySc,false);
            continue;
        }
        float side=.59f*b.h;
        r.drawRect(x,b.cy()-side*.56f,side,side*1.12f,{239,225,196});
        const int portraitIdx = sm.heroPortrait;
        assets.drawMiniPortrait(r,portraitIdx,true,x,b.cy()-side*.56f,side,side*1.12f);
        x+=side+4*u;
        RectF seal{right-b.w*.20f,b.y+.09f*b.h,b.w*.20f,b.h*.31f};
        if(i==3) {
            r.drawBevelPanel(seal.x,seal.y,seal.w,seal.h,{53,39,25},gold,1);
            label(seal,"AUTO",gold,bodySc*.9f);
            std::snprintf(text,sizeof(text),"AUTO  %.36s",sm.exists?sm.heroName.c_str():"Auto-Save");
        } else {
            r.drawBevelPanel(seal.x,seal.y,seal.w,seal.h,{20,44,36},{46,111,88},1);
            label(seal,i==checkpointSlot_?"Playing":"Saved",{110,231,183},bodySc*.9f);
            std::snprintf(text,sizeof(text),"S%d  %.36s",i+1,sm.exists?sm.heroName.c_str():"Saved game");
        }
        label({x,b.y+.09f*b.h,seal.x-x-2,b.h*.28f},text,gold,bodySc,false);
        if(sm.exists) {
            std::snprintf(text,sizeof(text),"Lv.%d %s   %d G",sm.heroLevel,tomeClass_[i].c_str(),sm.gold);
            label({x,b.y+.36f*b.h,right-x,b.h*.25f},text,kText,bodySc*.9f,false);
            label({x,b.y+.61f*b.h,right-x,b.h*.25f},tomeMap_[i],kMuted,bodySc*.86f,false);
        }
    }
    button(s.actions[0],art::Save,"Save",false,field && active<3);
    button(s.actions[1],art::Tome,"Load",false,exists[active]);
    const bool armed=deleteConfirmSlot_==active && inputTimeMs_<deleteDeadlineMs_;
    button(s.actions[2],art::Trash,armed?"Confirm":"Delete",armed,exists[active],true);
    const auto& opacity=s.opacity;
    const auto track=s.track();
    const float x=std::round(track.x+track.w*opacityPct_/100.f), y=std::round(track.cy());
    const float px=std::max(1.f,std::floor(track.h/25));
    glyphAt(r,art::Eye,opacity.x+.061f*opacity.w,y,track.h*.68f);
    r.drawBevelPanel(track.x-2*px,y-4*px,track.w+4*px,8*px,kBg,brass,px);
    if (x>track.x) r.drawRect(track.x,y-2*px,x-track.x,4*px,{69,199,178});
    r.drawRect(x-4*px,y-8*px,8*px,16*px,kBg);
    r.drawRect(x-3*px,y-7*px,6*px,14*px,opacityPointer_>=0?kText:gold);
    r.drawRect(x-px,y-4*px,2*px,8*px,{95,62,30});
    char percent[8];
    std::snprintf(percent,sizeof(percent),"%d%%",opacityPct_);
    label({opacity.x+.83f*opacity.w,opacity.y,.17f*opacity.w,opacity.h},percent,kText,bodySc);
    button(s.autoBattle,art::Shield,autoBattle?"Auto battle ON":"Auto battle OFF",autoBattle,field);
    const char* attacks[]={"Attack: Dual","Attack: Sword","Attack: ATK"};
    if(field) button(s.attack,art::Sword,attacks[std::clamp(attackStyle_,0,2)]);
    else button(s.attack,art::Globe,language?"Francais":"English");
    button(s.settings,art::Gear,"Settings",false,field);
    button(s.title,art::Gate,"Back to title",false,field,true);
    button(s.help,art::Help,"How to play");
    button(s.reimport,art::Reload,"Reload assets");
    if(!s.compact) {
        RectF hint{s.right.x+8*u,s.actions[0].y,s.right.w-16*u,s.actions[0].h};
        label(hint,opacityPct_==0?"HUD hidden. Tap the same SYS spot to restore.":
              field?"Tap Attack to change its icon":"Load a save to access gameplay options",kMuted,bodySc*.9f);
    }
}

namespace {
Color4 markerColor(int kind) {
    constexpr Color4 colors[]={{96,235,247},{157,255,119},{255,215,85},{255,141,74},{226,199,255}};
    return colors[std::clamp(kind,0,4)];
}
}

void AndroidHud::setMarkers(int id,std::vector<native::HudMarkerView> points) {
    int next=-1;
    if(id==markerMap_ && pin_>=0 && pin_<int(markers_.size())) {
        const auto& old=markers_[pin_];
        for(int i=0;i<int(points.size());++i) {
            const auto& m=points[i];
            if(m.label==old.label && m.tileX==old.tileX && m.tileY==old.tileY) {next=i;break;}
        }
    }
    if(id!=markerMap_) mapPage_=0;
    markerMap_=id;
    markers_=std::move(points);
    pin_=next;
    mapPage_=std::clamp(mapPage_,0,std::max(0,(int(markers_.size())-1)/3));
}

AndroidHud::RectF AndroidHud::mapRow(int i) const {
    const auto& b=sys_.right;
    return {b.x+6*unit_,b.y+b.h*(.025f+i*.185f),b.w-12*unit_,b.h*.17f};
}

AndroidHud::RectF AndroidHud::mapNav(int i) const {
    const auto& b=sys_.right;
    return {b.x+6*unit_+i*b.w*.68f,b.y+b.h*.59f,b.w*.32f-12*unit_,b.h*.16f};
}

void AndroidHud::touchMap(float x,float y,AndroidHudAction& out) {
    if(worldMapButton().contains(x,y)) {
        out.openWorldMap=true;
        closeModal();
        return;
    }
    const int count=int(markers_.size());
    if(mapNav(0).contains(x,y) && mapPage_>0) { --mapPage_; return; }
    if(mapNav(1).contains(x,y) && (mapPage_+1)*3<count) { ++mapPage_; return; }
    int hit=-1;
    for(int i=0;i<3 && 3*mapPage_+i<count;++i)
        if(mapRow(i).contains(x,y)) hit=3*mapPage_+i;
    if(sys_.left.contains(x,y) && mapCols_>0 && mapRows_>0) {
        float best=22*unit_*22*unit_;
        for(int i=0;i<count;++i) {
            const float dx=x-mapFit_.x-(markers_[i].tileX+.5f)*mapFit_.w/mapCols_;
            const float dy=y-mapFit_.y-(markers_[i].tileY+.5f)*mapFit_.h/mapRows_;
            if(dx*dx+dy*dy<best) {best=dx*dx+dy*dy;hit=i;}
        }
    }
    if(hit>=0) {
        pin_=pin_==hit ? -1 : hit;
        mapPage_=hit/3;
    }
}

void AndroidHud::drawMarkers(Gpu2dRenderer& r,const native::HudSnapshot& snap,RectF b,bool mini) {
    if(mapCols_<=0 || mapRows_<=0) return;
    const float u=unit_,size=(mini?2.6f:5.5f)*u;
    auto ink=[&](Color4 c){return mini?fade(c,hudAlpha(c.a)):c;};
    auto mark=[&](int i) {
        const auto& m=markers_[i];
        const float x=b.x+std::clamp((m.tileX+.5f)/mapCols_,0.f,1.f)*b.w;
        const float y=b.y+std::clamp((m.tileY+.5f)/mapRows_,0.f,1.f)*b.h;
        if(pin_==i) {
            r.drawRing(x,y,size*1.7f,size*2.15f,ink(kBg),20);
            r.drawRing(x,y,size*1.8f,size*2.02f,ink(gold),20);
        }
        if(m.kind==0) {
            r.drawRect(x-size,y-size,2*size,2*size,ink(kBg));
            r.drawRect(x-size*.64f,y-size*.64f,1.28f*size,1.28f*size,ink(markerColor(0)));
        } else {
            r.drawDiamond(x,y,size*1.3f,ink(kBg));
            r.drawDiamond(x,y,size*.89f,ink(markerColor(m.kind)));
        }
    };
    for(int i=0;i<int(markers_.size());++i)
        if(i!=pin_ && (!mini || markers_[i].kind!=4)) mark(i);
    if(pin_>=0) mark(pin_);
    const auto& hero=snap.party[std::clamp(snap.activePartyIdx,0,2)];
    const float x=b.x+std::clamp(float(hero.worldX)/(16*mapCols_),0.f,1.f)*b.w;
    const float y=b.y+std::clamp(float(hero.worldY)/(16*mapRows_),0.f,1.f)*b.h;
    r.drawCircle(x,y,size*1.45f,ink(kBg),16);
    r.drawCircle(x,y,size*1.12f,ink(kText),16);
    r.drawCircle(x,y,size*.76f,ink({196,42,30}),16);
}

void AndroidHud::renderMapModal(Gpu2dRenderer& r,GpuUiAssets& assets,const MapData& map,
                                const native::HudSnapshot& snap) {
    const auto& f=sys_.frame;
    const auto& close=sys_.close;
    const auto& left=sys_.left;
    const auto& right=sys_.right;
    const float u=unit_,sc=std::clamp(1.13f*u,1.5f,4.5f);
    r.drawRect(0,0,screenW_,screenH_,{5,10,17,125});
    iron(r,f.x,f.y,f.w,f.h,205,brass,true);
    for(auto b:{left,right}) iron(r,b.x,b.y,b.w,b.h,255);
    glyphAt(r,art::Globe,left.x+16*u,close.cy(),21*u);
    fittedText(r,left.x+32*u,close.cy(),left.w-40*u,snap.mapName,sc*1.25f,gold,false);
    fittedText(r,right.x+6*u,close.cy(),close.x-right.x-12*u,"Tap to pin",sc,kText,false);
    iconButton(r,close.x,close.y,close.w,close.h,art::Close,"Close",sc);
    const RectF area{left.x+12*u,left.y+12*u,left.w-24*u,left.h*.79f-16*u};
    mapCols_=map.width;mapRows_=map.height;
    assets.computeMinimapFitRect(area.x,area.y,area.w,area.h,mapFit_.x,mapFit_.y,mapFit_.w,mapFit_.h);
    assets.drawMinimapTerrain(r,area.x,area.y,area.w,area.h);
    drawMarkers(r,snap,mapFit_,false);
    const float ly=left.y+left.h*.89f;
    r.drawCircle(left.x+left.w*.10f,ly,5*u,kText,14);
    r.drawCircle(left.x+left.w*.10f,ly,3.5f*u,{196,42,30},14);
    fittedText(r,left.x+left.w*.15f,ly,left.w*.18f,"You",sc,kText,false);
    r.drawRect(left.x+left.w*.37f-4*u,ly-4*u,8*u,8*u,markerColor(0));
    fittedText(r,left.x+left.w*.42f,ly,left.w*.20f,"Exit",sc,kText,false);
    r.drawDiamond(left.x+left.w*.67f,ly,5*u,markerColor(2));
    fittedText(r,left.x+left.w*.72f,ly,left.w*.24f,"Quest",sc,kText,false);
    const int count=int(markers_.size());
    if(!count) fittedText(r,right.x+6*u,right.y+right.h*.3f,right.w-12*u,"No marked locations",sc,kMuted);
    for(int i=0;i<3 && 3*mapPage_+i<count;++i) {
        const int idx=3*mapPage_+i;
        const auto& m=markers_[idx];
        auto b=mapRow(i);
        buttonFace(r,b.x,b.y,b.w,b.h,255,pin_==idx);
        constexpr const char* tags[]={"Exit","Turn in quest","New quest","Quest in progress","NPC"};
        const auto color=markerColor(m.kind);
        if(m.kind==0) r.drawRect(b.x+10*u,b.cy()-4*u,8*u,8*u,color);
        else r.drawDiamond(b.x+14*u,b.cy(),6*u,color);
        const float tx=b.x+26*u,tw=b.w-36*u;
        fittedText(r,tx,b.y+b.h*.32f,tw,m.label.empty()?"Unknown":m.label,std::min(sc,b.h*.027f),kText,false);
        const std::string sub=std::string(tags[std::clamp(int(m.kind),0,4)])+(idx==pin_?"  /  Pinned":"");
        fittedText(r,tx,b.y+b.h*.68f,tw,sub,std::min(sc*.85f,b.h*.025f),color,false);
    }
    for(int i=0;i<2;++i) {
        const auto b=mapNav(i);
        const bool on=i?3*(mapPage_+1)<count:mapPage_>0;
        buttonFace(r,b.x,b.y,b.w,b.h,255,false,on);
        fittedText(r,b.x+6*u,b.cy()-u,b.w-12*u,i?"Next >":"< Prev",sc,on?kText:kMuted);
    }
    const auto nav=mapNav(0);
    const auto page=std::to_string(mapPage_+1)+" / "+std::to_string(std::max(1,(count+2)/3));
    fittedText(r,right.x+right.w*.33f,nav.cy(),right.w*.34f,page,sc,gold);
    const auto world=worldMapButton();
    iconButton(r,world.x,world.y,world.w,world.h,art::Globe,"World map",sc,true);
}

} // namespace inotia3::android
