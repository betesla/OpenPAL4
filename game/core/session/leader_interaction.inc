// Included once, in the chapter implementation. No shadow party or save data.
// A stand-in exists only while its corresponding role is the controlled body.
struct SceneLeaderLease {
    const SceneNpcs* owner{};
    std::string world,area;
    struct Figure {std::uint32_t token{};Point3 position{},rotation{};bool visible{};};
    std::array<Figure,4> figures{};
    std::optional<interaction::LeaderReturn> returnTo;
    // Only the script lease can cross an arena load. NPC identities, anchors,
    // pose, and visibility always belong to the arena that is being retired.
    void transition(ChapterHost& h,std::string_view destination,bool saved){
        auto prior=returnTo;
        *this={};
        if(prior && prior->survives(interaction::current,interaction::revision,destination,saved,
                                   h.game && h.game->HasActiveContext(prior->context))){
            returnTo=prior;
            h.trace<<"interaction leader carried slot="<<prior->original<<" destination="<<destination<<std::endl;
        }
    }
    bool plotComplete{},plotInProgress{};
    std::array<bool,4> keep{};
    static std::string label(unsigned i){return "_vk_role_"+std::to_string(i);}
    bool ready(ChapterHost& h){
        if(!h.arena || !h.scene_npcs || !h.player_scene || !h.players.Prepared())return false;
        const auto& map=h.arena->description;
        if(owner!=h.scene_npcs.get() || world!=map.world || area!=map.scene){
            owner=h.scene_npcs.get();world=map.world;area=map.scene;
            figures={};keep={};plotComplete=false;plotInProgress=false;
        }
        return true;
    }
    bool anchored(ChapterHost& h,const interaction::Anchor& a,unsigned index)const{
        if(plotComplete || a.world!=world || a.area!=area || a.slot!=index)return false;
        for(const auto& n:h.scene_npcs->States())if(n.name==a.npc && n.active)return true;
        return false;
    }
    void before(ChapterHost& h,unsigned index){
        keep={};
        if(!interaction::choosingLeader || !ready(h) || index>=4 || index==h.players.Leader() ||
           !interaction::allow(world,&interaction::Rules::standIns))return;
        const auto& slots=h.players.Slots();
        if(!slots[index].inventory_enabled)return;
        for(unsigned i=0;i<4;i++)
            keep[i]=i!=index && i!=h.players.Leader() && slots[i].active &&
                slots[i].world==world && slots[i].scene==area;
        const auto& selected=slots[index];
        const bool visible=selected.active && selected.world==world && selected.scene==area;
        const interaction::Anchor* anchor=nullptr;
        if(plotComplete)for(const auto& a:interaction::current->anchors)
            if(a.slot==index && a.area==area && a.world==world){
                if(visible)h.player_scene->SetVisible(static_cast<int>(index),false);
                return;
            }
        if(!visible)for(const auto& a:interaction::current->anchors)if(anchored(h,a,index)){anchor=&a;break;}
        if(!visible && !anchor)return;
        auto& fig=figures[index];
        const auto name=label(index);
        auto handle=h.scene_npcs->FindPlacementNpc(name);
        if(handle && handle!=fig.token)throw std::runtime_error("stand-in identity already used");
        fig.position=anchor?anchor->point:selected.position;
        fig.rotation=anchor?Point3{0.f,anchor->angle,0.f}:selected.rotation;
        if(!handle){
            const auto& p=fig.position;
            h.game_services->npc_create(name,selected.name,p[0],p[1],p[2]);
            handle=h.scene_npcs->FindPlacementNpc(name);
            if(!handle)throw std::runtime_error("stand-in actor was not registered");
            fig.token=handle;
        }else{
            h.scene_npcs->SetPlacementNpcPosition(handle,fig.position);
            h.scene_npcs->SetVisible(name,true);
        }
        h.scene_npcs->SetPlacementNpcRotation(handle,fig.rotation);
        fig.visible=true;
        if(visible)h.player_scene->SetVisible(static_cast<int>(index),false);
        h.trace<<"interaction stand-in slot="<<index<<" scene="<<world<<'/'<<area<<std::endl;
    }
    void after(ChapterHost& h,unsigned previous){
        if(!interaction::choosingLeader || !ready(h) || !interaction::allow(world,&interaction::Rules::standIns))return;
        for(unsigned i=0;i<4;i++)if(keep[i])h.player_scene->SetBlendPlayerActive(i);
        keep={};
        auto& fig=figures.at(previous);
        if(!fig.visible || h.players.Leader()==previous)return;
        if(h.scene_npcs->FindPlacementNpc(label(previous))==fig.token){
            h.scene_npcs->SetVisible(label(previous),false);
            h.players.SetPosition(previous,fig.position);
            h.players.SetRotation(previous,fig.rotation);
            h.player_scene->SetVisible(static_cast<int>(previous),true);
        }
        fig.visible=false;
    }
    void lock(ChapterHost& h){
        const auto* rules=interaction::current;
        if(!rules || !h.game || !ready(h) || !rules->accepts(world))return;
        if(returnTo){
            if(returnTo->valid(rules,interaction::revision,world) &&
               h.game->HasActiveContext(returnTo->context))return;
            returnTo.reset();plotInProgress=false;
        }
        const auto context=h.game->TopId();
        if(!context)return;
        auto old=h.players.Leader();
        if(old==rules->storyLeader || !h.players.Slots()[rules->storyLeader].inventory_enabled)return;
        bool match=false,anchorMatch=false;
        const auto entries=rules->stories.find(world);
        if(entries!=rules->stories.end())
            for(const auto& name:entries->second)
                if(h.game->ContainsCall(world,name)){match=true;break;}
        for(const auto& a:rules->anchors){
            if(!anchored(h,a,old) || !figures[old].visible || !h.game->ContainsCall(world,a.entry))continue;
            const auto& p=h.players.Slots()[old].position;
            const auto x=p[0]-a.point[0],z=p[2]-a.point[2];
            if(x*x+z*z<=a.radius*a.radius){match=true;anchorMatch=true;}
        }
        if(!match)return;
        interaction::ChoiceScope control(true);
        h.game_services->set_leader(static_cast<int>(rules->storyLeader));
        if(h.players.Leader()==rules->storyLeader){
            returnTo=interaction::LeaderReturn{context,interaction::revision,static_cast<unsigned>(old),rules->storyLeader};
            plotInProgress=anchorMatch;
            h.trace<<"interaction leader temporarily "<<old<<" -> "<<rules->storyLeader<<std::endl;
        }
    }
    void unlock(ChapterHost& h){
        if(!returnTo)return;
        // An initializer or nested script may release its own lock while
        // the script responsible for the handoff is still suspended.
        if(!h.game || h.game->TopId()!=returnTo->context){
            if(!h.game || !h.game->HasActiveContext(returnTo->context)){
                returnTo.reset();plotInProgress=false;
            }
            return;
        }
        const auto lease=*returnTo;
        returnTo.reset();
        const auto old=lease.original;
        if(!ready(h) || !lease.valid(interaction::current,interaction::revision,world)){
            plotInProgress=false;return;
        }
        if(plotInProgress){plotComplete=true;plotInProgress=false;}
        if(!lease.mayRestore(interaction::current,interaction::revision,world,
                             h.players.Leader(),h.players.Slots()[old].inventory_enabled))return;
        interaction::ChoiceScope control(true);
        h.game_services->set_leader(static_cast<int>(old));
        h.trace<<"interaction leader returned "<<old<<std::endl;
    }
};
thread_local SceneLeaderLease sceneLeader;
