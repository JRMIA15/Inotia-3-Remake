// Phone controls shared by front end, field overlays and pause menus.
void phoneGlyph(IRender2D& r,phone_art::Glyph glyph,float x,float y,float scale=2.f) {
    phone_art::glyph(glyph,[&](int col,int row,int len,unsigned rgb){
        r.drawRect({x+col*scale,y+row*scale,len*scale,scale},
                   {uint8_t(rgb>>16),uint8_t(rgb>>8),uint8_t(rgb),255});
    });
}

// Burnished corner plates and a small inset turquoise stud.
void phoneTrim(IRender2D& r,Rect b) {
    for (int dx : {-1,1}) for(int dy : {-1,1}) {
        const float x=dx>0?b.x:b.x+b.w, y=dy>0?b.y:b.y+b.h;
        auto block=[&](int u,int v,int w,int h,Color c) {
            r.drawRect({x+(dx>0?u:-u-w),y+(dy>0?v:-v-h),float(w),float(h)},c);
        };
        block(0,0,15,3,{122,66,34,255}); block(0,0,3,15,{122,66,34,255});
        block(1,1,11,1,brightGold); block(1,1,1,11,brightGold);
        block(2,2,5,5,{213,145,64,255}); block(3,3,3,3,{41,98,88,255});
        block(3,3,2,1,{142,242,190,255});
        block(12,0,2,2,brightGold); block(0,12,2,2,brightGold);
    }
}

// Teal is reserved for controls. Flat slate surfaces carry read-only content.
constexpr Color phoneWell{13,22,31,248};
constexpr Color phoneEdge{66,93,104,255};
void phoneInset(IRender2D& r,Rect b,bool selected=false) {
    r.drawRect(b,selected?Color{26,46,55,255}:phoneWell);
    r.drawBorder(b,1,selected?brightGold:phoneEdge);
}

void phonePanel(IRender2D& r,Rect b,bool modal=false) {
    r.drawRect(b,{17,23,34,uint8_t(modal?252:208)});
    r.drawBorder(b,1,{10,13,21,255});
    r.drawBorder(insetRect(b,2),1,{193,139,73,255});
    r.drawRect({b.x+4,b.y+4,b.w-8,2},{255,218,139,88});
    phoneTrim(r,b);
}

void phoneScenery(IRender2D& r,Rect b) {
    // Dusk, pine silhouettes and a little illuminated keep behind the actor.
    constexpr Color sky[]={{44,36,53,255},{60,42,56,255},{85,51,52,255},{117,66,52,255},
                           {157,84,48,255},{194,115,59,255},{229,154,72,255},{249,191,99,255}};
    for(int i=0;i<8;++i) {
        float y=std::floor(b.h*i/8);
        r.drawRect({b.x,b.y+y,b.w,std::ceil(b.h*(i+1)/8)-y},sky[i]);
    }
    for (int i=0;i<14;++i)
        r.drawRect({b.x+3+float(i*31%int(b.w-7)),b.y+4+float(i*i*7%int(b.h*.4f)),i%4?1.f:2.f,1},
                   {255,216,132,188});
    const float bottom=b.y+b.h, moonX=b.x+b.w*.74f;
    for(int i=-6;i<=6;++i) {
        const float w=std::floor(std::sqrt(float(42-i*i)));
        r.drawRect({moonX-w,b.y+14+i,2*w,1},{255,215,137,255});
    }
    for(int i=0;i<3;++i) {
        const float x=b.x+7+i*9, y=bottom-(i==1?41:30);
        r.drawRect({x,y,8,bottom-y},{78,47,48,255});
        for(int j=0;j<5;++j) r.drawRect({x+3-j,y-10+2*j,2.f+2*j,2},{55,38,45,255});
        r.drawRect({x+3,y+4,2,4},brightGold);
    }
    for(int i=0;i<14;++i) {
        const float x=b.x+7+(b.w-14)*i/13;
        const float h=9+float((i*7)%13)+(i==0||i==13?15:0);
        Color pine=i%2?Color{45,32,37,255}:Color{61,38,39,255};
        for(int j=0;j<5;++j) r.drawRect({x-1-j,bottom-h+j*h/5,2.f+2*j,std::ceil(h/5)},pine);
    }
    r.drawRect({b.x,bottom-4,b.w,4},{44,29,26,255});
}

void phoneButton(IRender2D& r, Rect b, const std::string& title, bool selected=false,
                 bool enabled=true, bool danger=false, int maxTextScale=2) {
    const int textScale = maxTextScale>1 && b.h >= 38 && b.w >= 12.f * title.size() + 20.f ? 2 : 1;
    const float inset=std::min(6.f,b.w*.08f);
    const Rect labelBox{b.x+inset,b.y,b.w-2*inset,b.h-(b.h>=24 ? 3.f : 1.f)};
    if (!enabled) {
        phoneInset(r,b);
        centerLabel(r,labelBox,title,{166,178,181,255},textScale);
        return;
    }
    // Raised upper lip, recessed bottom edge and cast shadow, contained in the hit box.
    r.drawRect({b.x+1,b.y+b.h-3,b.w-2,3},{12,7,5,255});
    if (b.h>=24) b.h-=2;
    const Color edge=danger?Color{255,147,95,255}:selected?brightGold:Color{100,211,193,255};
    const Color light=danger?Color{151,55,33,255}:selected?Color{139,72,24,255}:Color{38,88,91,255};
    const Color body=danger?Color{100,28,23,255}:selected?Color{124,64,26,255}:Color{24,57,65,255};
    r.drawRect(b,{9,15,23,255});
    r.drawBorder(insetRect(b,1),1,edge);
    r.drawRect(insetRect(b,2),body);
    r.drawRect({b.x+2,b.y+2,b.w-4,std::floor(b.h*.42f)},light);
    r.drawRect({b.x+3,b.y+2,b.w-6,1},selected || danger?Color{255,212,116,255}:Color{155,239,215,255});
    r.drawRect({b.x+2,b.y+b.h-4,b.w-4,2},{9,15,23,200});
    // Step the corners inward so active controls have a distinct silhouette.
    for (float x:{b.x+1,b.x+b.w-3}) {
        r.drawRect({x,b.y+1,2,2},{9,15,23,255});
        r.drawRect({x,b.y+b.h-3,2,2},{9,15,23,255});
    }
    if (selected) {
        for (int d : {-1,1}) {
            const float x=d>0?b.x+1:b.x+b.w-3;
            r.drawRect({x,b.y+2,2,b.h-4},brightGold);
            r.drawRect({x+(d>0?0:-3),b.y+1,5,2},warmText);
            r.drawRect({x+(d>0?0:-3),b.y+b.h-3,5,2},warmText);
        }
    }
    if (!title.empty()) {
        centerLabel(r,{labelBox.x,labelBox.y+1,labelBox.w,labelBox.h},title,{34,16,9,255},textScale);
        centerLabel(r,labelBox,title,selected?Color{255,232,158,255}:warmText,textScale);
    }
}
