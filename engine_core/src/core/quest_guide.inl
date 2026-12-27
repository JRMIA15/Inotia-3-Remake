// Phone directions are read-only. Never move the hero or run an event to find a destination.
bool GameApp::canWalkToMap(int from,int to) const {
    return storyAllowsTravel(to) || (from==16 && to==11) || (from==12 && to==16) ||
        ((from==13 || from==14 || from==15 || from==18) && to==12) ||
        ((from==17 || from==182) && to==15);
}

bool GameApp::portalBlocked(const MapPortal& p) const {
    for (const auto& n:npcs_) {
        if (!n.alive) continue;
        if (std::floor(n.pos.x/16)==p.x && std::floor(n.pos.y/16)==p.y) return true;
        const float dx=n.pos.x-(p.x*16+8), dy=n.pos.y-(p.y*16+8);
        if (dx*dx+dy*dy<=256 && db_.npcInfo(n.refId).displayType==0) return true;
    }
    return false;
}

// Point around corners rather than through a cliff. Stop one tile short of
// a solid NPC and look ahead along the walkable part of the route.
static Vec2 guideWaypoint(const WorldMap& map, Vec2 start, Vec2 target) {
    const auto& grid=map.collision();
    const int w=map.data().width, h=map.data().height;
    if (!w || !h || grid.clearWalkSegment(start,target)) return target;
    const auto index=[&](Vec2 p) {
        return std::clamp(int(p.y/16),0,h-1)*w+std::clamp(int(p.x/16),0,w-1);
    };
    const auto point=[&](int i){return Vec2{float(i%w*16+8),float(i/w*16+8)};};
    const int begin=index(start), goal=index(target);
    if (begin==goal) return target;
    std::vector<int> parent(w*h,-1), queue{begin};
    parent[begin]=begin;
    for (size_t head=0;head<queue.size();++head) {
        const int u=queue[head];
        const auto pos=point(u);
        if (u==goal || (std::abs(pos.x-target.x)<=16 && std::abs(pos.y-target.y)<=16)) {
            if (u==begin) return target;
            int step=u;
            while (parent[step]!=begin && !grid.clearWalkSegment(start,point(step))) step=parent[step];
            return point(step);
        }
        for (int v : {u-1,u+1,u-w,u+w}) {
            if (v<0 || v>=w*h || std::abs(v%w-u%w)>1 || parent[v]!=-1 ||
                grid.isTileBlocked(v%w,v/w)) continue;
            parent[v]=u;
            queue.push_back(v);
        }
    }
    return start;
}

void GameApp::refreshQuestGuide() {
    guide_={};
    const int here=map_.mapId();
    guide_.map=here;
    guide_.refresh=.25f;
    if (trackedQuest_>=0 && !quests_.isActive(trackedQuest_)) trackedQuest_=-1;
    if (here<0 || here>=int(db_.mapCount()) || quests_.active.empty()) return;
    const Vec2 hero=party_[activePartyIdx_].pos;
    const auto center=[](int x,int y){return Vec2{x*16.f+8,y*16.f+8};};
    auto candidates=visibleActiveQuestIndices();
    std::stable_partition(candidates.begin(),candidates.end(),[&](size_t i){
        return db_.questMeta(quests_.active[i].questId).isMainQuest;
    });
    // Only load a few new map headers per update. Keep links and spawn IDs,
    // never a second world or any of its textures.
    guideMaps_.resize(db_.mapCount());
    int budget=6;
    for (auto index:candidates) {
        const auto& q=quests_.active[index];
        if (trackedQuest_>=0 && q.questId!=trackedQuest_) continue;
        const auto meta=db_.questMeta(q.questId);
        const bool talk=q.complete || meta.completeType==0 || meta.completeType==2;
        int dest=talk || meta.completeType>=6 ? meta.targetMapId : -1;
        int npc=talk ? meta.endNpcId : -1;
        std::vector<uint16_t> monsters;
        std::vector<int> sources;
        float nearest=1e20f;
        auto offer=[&](Vec2 pos,int actor=-1,int exit=-1) {
            const float dx=pos.x-hero.x,dy=pos.y-hero.y;
            const float dist=dx*dx+dy*dy;
            if (dist>=nearest) return;
            nearest=dist;
            guide_.target=pos;
            guide_.npc=actor;
            guide_.exit=exit;
            guide_.quest=q.questId;
        };
        // The appraisal step of Q3 is at Ralph's shop. Tanner Chess is
        // the recipient only after the dagger has been identified.
        if (q.questId==3 && !q.complete) { dest=2; npc=10; }
        if (meta.completeType==6 || (meta.completeType==7 && npc<0) ||
            (q.questId==11 && !events_.completedEvents.count(16))) {
            const auto area=events_.nextQuestArea(db_,q.questId);
            if (area.map>=0) {
                dest=area.map;
                npc=-1;
                if (dest==here) offer(center(area.x,area.y));
            }
        }
        if (npc>=0) {
            for (const auto& rec:persistentNpcs_)
                if (rec.actorType==2 && rec.actorId==npc && rec.mapId>=0) dest=rec.mapId;
            if (dest<0 || dest==here) {
                for (const auto& n:npcs_)
                    if (n.alive && n.refId==npc && db_.npcInfo(n.refId).displayType>=0) offer(n.pos,npc);
            }
        }
        if (!talk) {
            for (size_t j=0;j<meta.objectives.size() && j<q.objProgress.size();++j) {
                const auto& obj=meta.objectives[j];
                if (q.objProgress[j]>=std::max<int>(1,obj.requiredCount)) continue;
                if (meta.completeType==3) {
                    for (const auto& n:npcs_) if (n.alive && n.refId==obj.targetId) offer(n.pos,n.refId);
                } else if (meta.completeType==4) monsters.push_back(obj.targetId);
                else if (meta.completeType==1) {
                    const auto& drops=db_.questDropMonstersForItem(obj.targetId);
                    monsters.insert(monsters.end(),drops.begin(),drops.end());
                    for (const auto& pickup:questPickups_)
                        if (pickup.quest==q.questId && !pickup.taken && pickup.item==obj.targetId)
                            offer(pickup.pos);
                }
            }
            if (const auto* gen=db_.table(TableId::QUESTGENBASE);gen && gen->rowSize>=10) {
                for (uint32_t j=0;j<gen->rowCount;++j) {
                    const auto* row=gen->data.data()+j*gen->rowSize;
                    if ((row[0]|row[1]<<8)!=q.questId) continue;
                    for (size_t k=0;k<meta.objectives.size() && k<q.objProgress.size();++k) {
                        const auto& o=meta.objectives[k];
                        if (o.targetId==(row[3]|row[4]<<8) && q.objProgress[k]<std::max<int>(1,o.requiredCount))
                            sources.push_back(row[5]|row[6]<<8);
                    }
                }
            }
        }
        const auto wanted=[&](uint16_t id){return std::find(monsters.begin(),monsters.end(),id)!=monsters.end();};
        if (!monsters.empty())
            for (const auto& m:monsters_) if (m.alive && m.faction==1 && wanted(m.refId)) offer(m.pos);
        if (guide_.quest<0 && dest!=here && (dest>=0 || !sources.empty() || !monsters.empty())) {
            // Breadth-first search returns the first exit on a shortest unlocked route.
            std::vector<int> first(guideMaps_.size(),-1), queue{here};
            first[here]=here;
            for (size_t head=0;head<queue.size();++head) {
                const int id=queue[head];
                auto& node=guideMaps_[id];
                if (!node.loaded) {
                    if (budget==0) return;
                    --budget;
                    WorldMap reader;
                    const MapData* data=&map_.data();
                    if (id!=here) {
                        if (!reader.loadMap(resDir_,id,db_)) { node.loaded=true; continue; }
                        data=&reader.data();
                    }
                    for (const auto& p:data->portals)
                        if (p.destMapId<guideMaps_.size()) node.exits.push_back(p.destMapId);
                    for (const auto& sp:data->mapMonsterSpawns) node.monsters.push_back(sp.monsterId);
                    node.loaded=true;
                }
                const bool source=std::find(sources.begin(),sources.end(),id)!=sources.end() ||
                    (!monsters.empty() && std::any_of(node.monsters.begin(),node.monsters.end(),wanted));
                if (source) { dest=id; break; }
                for (const int next:node.exits) {
                    if (first[next]!=-1 || !canWalkToMap(id,next)) continue;
                    if (id==here && std::none_of(map_.data().portals.begin(),map_.data().portals.end(),
                        [&](const auto& p){return p.destMapId==next && !portalBlocked(p);})) continue;
                    first[next]=id==here ? next : first[id];
                    if (next==dest) break;
                    queue.push_back(next);
                }
                if (dest>=0 && dest<int(first.size()) && first[dest]>=0) break;
            }
            if (dest>=0 && dest!=here && dest<int(first.size()) && first[dest]>=0) {
                for (const auto& p:map_.data().portals)
                    if (p.destMapId==first[dest] && !portalBlocked(p)) offer(center(p.x,p.y),-1,p.destMapId);
            }
        }
        if (guide_.quest>=0) {
            guide_.waypoint=guideWaypoint(map_,hero,guide_.target);
            return;
        }
    }
}

void GameApp::drawQuestGuide(IRender2D& r,const WorldView& v) const {
    if (guide_.quest<0 || guide_.map!=map_.mapId() || !quests_.isActive(guide_.quest)) return;
    const auto hero=party_[activePartyIdx_].pos;
    const float dx=guide_.waypoint.x-hero.x, dy=guide_.waypoint.y-hero.y;
    const float dist=std::hypot(dx,dy);
    const float end=std::hypot(guide_.target.x-hero.x,guide_.target.y-hero.y);
    if (dist<2 || end<8) return;
    const float s=v.scale;
    const auto dot=[&](float x,float y,Color c){
        r.drawRect({v.snapX((x-v.camX)*s),v.snapY((y-v.camY)*s),s,s},c);
    };
    // One small mint chevron with a warm tip, below badges and clear of faces.
    const bool near=end<43;
    const float ux=near?0.f:dx/dist, uy=near?-1.f:dy/dist;
    const float x=near?guide_.target.x:hero.x+ux*27;
    const float y=near?guide_.target.y+8:hero.y-10+uy*27;
    for (int j=-4;j<=4;++j) {
        const float px=x-ux*std::abs(j)-uy*j,py=y-uy*std::abs(j)+ux*j;
        dot(px,py+1,{27,32,24,150});
        dot(px,py,j==0?Color{255,222,143,218}:Color{143,237,210,195});
        dot(px-ux,py-uy,{113,204,174,145});
    }
}
