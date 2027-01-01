    std::string previousMap;
    std::uint64_t previousGeneration{},startCast{};
    bool casting{},struck{},requestCast{},landingDue{};
    static constexpr Box skillIcon{528,109,60,60};
    void cancelCast(){
        casting=false;struck=false;requestCast=false;recruitment::stop();
    }
    void visitField(portable::ChapterHost& h,const Companion& c){
        const auto& f=c.field;
        const auto slot=h.players.Leader();
        if(f.clip.empty() || !h.arena || !c.leading || slot>=h.players.Slots().size() ||
           !focused || h.controller.State().actor!=slot || !ActiveParty().find(recruit)->hp){
            cancelCast();previousMap.clear();landingDue=false;return;
        }
        const auto& here=h.arena->description.world;
        if(previousMap!=here || previousGeneration!=h.scene_load_generation){
            cancelCast();
            landingDue=SDL_strcasecmp(previousMap.c_str(),f.from.c_str())==0 &&
                       SDL_strcasecmp(here.c_str(),f.to.c_str())==0;
            previousGeneration=h.scene_load_generation;previousMap=here;
        }
        if((h.game && h.game->Depth() && h.game->State()!=portable::ScriptState::finished) ||
           (h.player_walks && h.player_walks->Active()) || (h.chapter_jump && h.chapter_jump->InFlight())){
            cancelCast();return;
        }
        const auto& player=h.players.Slots().at(slot);
        if(landingDue){
            landingDue=false;
            // Respect the landing the stock story already assigned. In VK the
            // scene controller and visual guest share the stock player's pose.
            if(!f.contains(player.position)){
                auto position=f.landing;
                for(const auto& candidate:h.players.Slots())
                    if(candidate.inventory_enabled && candidate.world==here &&
                       candidate.scene==player.scene && f.contains(candidate.position)){
                        position=candidate.position;break;
                    }
                auto angles=player.rotation;angles[1]=f.yaw;
                h.players.SetPosition(slot,position);h.players.SetRotation(slot,angles);
                if(player.auto_seek && h.placement_services)h.placement_services->FollowPlayer(slot);
                log<<"companion landing restored "<<here<<" at "<<position[0]<<","<<position[1]<<","<<position[2]<<std::endl;
            }else log<<"companion landing retained "<<here<<std::endl;
        }
        const auto now=SDL_GetTicks64();
        if(std::exchange(requestCast,false) && !casting){
            casting=true;startCast=now;struck=false;
            recruitment::casting().actor=recruit;recruitment::casting().clip=f.clip;
            log<<"companion cast "<<f.clip<<std::endl;
        }
        if(!casting)return;
        const auto elapsed=now-startCast;
        recruitment::castTime=float(elapsed)*.001f;
        if(!struck && elapsed>=f.strike){
            struck=true;
            unsigned n=0;
            if(h.monster_scene_runtime && h.arena_skill_state){
                portable::MonsterSceneSkills skills(*h.monster_scene_runtime,*h.arena_skill_state);
                n=skills.immobilize(f.seconds,[&](const auto& p){return f.range(player.position,p);},
                    [&](const auto& p){
                        if(!h.effect_playback)return;
                        try{(void)h.effect_playback->CreateUnpausedAt(f.effect,p,1);}
                        catch(const std::exception& e){log<<"companion FX unavailable "<<e.what()<<std::endl;}
                    });
            }
            log<<"companion field hit="<<n<<" seconds="<<f.seconds<<std::endl;
        }
        if(elapsed>=f.end)cancelCast();
    }
