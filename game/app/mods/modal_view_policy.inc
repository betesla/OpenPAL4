// Main-thread policy stage: no service calls from render/mesh callbacks.
std::optional<TravelOutput> output;
Spec crew=Spec::array(),cameraPolicy;
std::string pendingAction,destination,lastObserver;
Uint32 flightStart{};
TravelHandoffClock handoff;
bool insetReported{},handing{},travelOpen{};
bool castHidden{};
void freeCast(){
    if(castHidden){actors::release(director.package+":camera");castHidden=false;}
}
void sendHandoff(ChapterHost& h,std::string reason){
    if(!travelProgram || !travelOpen)return;
    travelOpen=false;output.reset();
    handing=reason=="arrived" || reason=="skip";
    handoff.start(SDL_GetTicks());
    h.trace<<"travel.handoff "<<reason<<" destination="<<destination<<std::endl;
    if(!revision || *revision!=contentRevision)return;
    try{travelProgram.send({{"event","handoff"},{"reason",reason},{"destination",destination}});}
    catch(const std::exception& e){h.trace<<"travel.handoff rejected "<<e.what()<<std::endl;}
}
void sampleTravel(ChapterHost& h,bool available){
    if(!travelProgram)return;
    auto& map=h.world_map.View();
    if(handing){
        auto state=h.application_states?h.application_states->CurrentStateId():0;
        const std::string world=h.arena?h.arena->description.world:"";
        const bool ready=world==destination && ChapterWorldReady(h) && !h.loading_visible;
        const bool interrupted=state==3 || !available || (h.scene_cg && h.scene_cg->Active());
        const auto now=SDL_GetTicks();
        const auto elapsed=handoff.elapsed(now);
        const bool timeout=handoff.stalled(now,world==destination);
        const bool end=interrupted || ready || timeout || map.flying;
        if(end)handing=false;
        travelProgram.send({{"event",end?"release":"loading"},{"elapsed",elapsed},
            {"loading",h.loading_visible},{"ready",ready},{"world",world},{"stateId",state},
            {"interrupted",interrupted},{"destination",destination}});
        if(end)h.trace<<"travel.release ready="<<ready<<" world="<<world<<" interrupted="<<interrupted
                      <<" elapsed="<<elapsed<<" stalled="<<timeout<<" flying="<<map.flying<<std::endl;
    }
    if(!map.visible || !map.flying || !map.pending || !h.arena || !h.players.Prepared() || fallback ||
       h.graphics_abandoned || h.graphics_handoff || ChapterStage(h))return;
    auto* r=route();
    const bool open=!travelOpen;
    const auto now=SDL_GetTicks();
    if(open){
        flightStart=now;crew=Spec::array();travelProgram.state=nullptr;
        destination=std::string(map.locations.at(*map.pending).name);
        std::vector<unsigned> order{h.players.Leader()};
        for(unsigned slot=0;slot<h.players.Slots().size() && modal.at("blades")!=0;++slot)
            if(slot!=order.front() && h.players.Slots()[slot].inventory_enabled)order.push_back(slot);
        for(auto slot:order){
            auto& p=h.players.Slots().at(slot);
            std::string carrier;
            if(h.player_equipment)for(auto id:p.equipment)if(id)
                for(auto& item:h.player_equipment->Instances())if(item.sequence==id &&
                    modal.at("equipment").contains(std::to_string(item.definition)))carrier=std::to_string(item.definition);
            crew.push_back({{"slot",slot},{"role",std::to_string(p.role.Number("ROLE_ID"))},
                {"model",p.role.Text("RA_MODEL")},{"equipment",carrier}});
        }
        travelOpen=true;
    }
    Spec input={{"event",open?"open":"sample"},{"from",h.arena->description.world},{"destination",destination},
         {"crew",crew},{"seats",modal.at("seats")},{"rate",modal.at("rate")},{"blades",modal.at("blades")},
         {"progress",r?r->travel.progress:0.f},{"clearance",r?r->currentClearance:0.f},
         {"length",r?r->length:0.f},{"elapsed",now-flightStart},{"fast",r && r->fast}};
    input["aspect"]=float(h.width)/std::max(1.f,float(h.height));
    if(open){input["offsets"]=modal.at("offsets");input["actors"]=actors::snapshot(h).at("actors");}
    if(r){
        const auto next=std::min(128,int(r->travel.progress*128)+2);
        input["ahead"]=r->clearance.at(next);
    }
    auto answer=travelProgram.send(std::move(input));
    output=TravelOutput::parse(answer,unsigned(crew.size()),open);
    if(open)h.trace<<"travel.sample provider="<<travelProgram.package<<" groups="<<output->groups.size()<<std::endl;
}
void sampleCamera(ChapterHost& h){
    auto snap=actors::snapshot(h);
    snap["event"]=inCombat?"battle":performing(h)?"story":"explore";
    snap["action"]=std::exchange(pendingAction,std::string{});
    snap["elapsed"]=SDL_GetTicks();
    snap["controller"]=h.controller.Initialized()?h.controller.State().actor.value_or(0):0;
    snap["manual"]=manual;snap["pitch"]=pitch/rad;snap["fov"]=observer.at("fov");
    snap["acting"]=battle.previous.acting;
    snap["phase"]=battle.previous.phase;
    snap["hurt"]=battle.hurt;
    if(inCombat)battle.publish(snap);
    else snap["combatTarget"]=nullptr;
    snap["health"]=Spec::object();
    for(auto [id,hp]:battle.previous.partyHp)snap["health"][std::to_string(id)]=hp;
    if(!inCombat){
        auto root=h.players.Slots().at(*h.controller.State().actor).position;root[1]+=65;
        auto original=h.game_camera->RenderPose(float(h.width)/std::max(1.f,float(h.height)),0,GameCameraFit::preserve_vertical_widescreen);
        snap["forward"]=original.at;
        auto target=snap.at("target").get<Vec>();
        snap["blocked"]=WorldSegmentBlocked(h.DisplayedScene(),root,target);
    }
    try{dialogue::Enrich(h,snap);}
    catch(const std::exception& e){snap["dialogueObservation"]=nullptr;h.trace<<"dialogue observation unavailable: "<<e.what()<<std::endl;}
    auto answer=director.send(snap);
    if(inCombat){battle.policy=answer;return;}
    cameraPolicy=nullptr;
    if(answer.value("yield",false))return;
    auto id=answer.at("observer").get<std::string>();
    for(auto& actor:snap.at("actors"))if(actor.at("handle")==id && (actor.at("kind")=="player" || actor.at("kind")=="npc")){
        auto slot=actor.at("slot").get<unsigned>();
        bool substitute=actor.at("kind")=="npc";
        if(substitute && !h.scene_npcs)return;
        const Actor* model=substitute?&h.scene_npcs->ActorForNpc(slot):h.players.Slots().at(slot).actor.get();
        if(!model)return;
        auto index=joint(*model,1001);
        if(index && (substitute || slot!=*h.controller.State().actor)){
            auto sampled=actors::sample(h,Spec::array({Spec{{"handle",id},{"bone",*index}}}));
            answer["sampled"]=sampled.at(0).at("matrix");
        }else if(substitute || slot!=*h.controller.State().actor)return;
        if(substitute){
            actors::lease(h,director.package+":camera",Spec::array({id}));castHidden=true;
        }
        answer["slot"]=substitute?unsigned(*h.controller.State().actor):slot;
        answer["substitute"]=substitute;
        if(lastObserver!=id){
            h.trace<<"camera.provider "<<director.package<<" observer="<<id<<" slot="<<slot<<std::endl;
            lastObserver=id;
        }
        cameraPolicy=std::move(answer);
        if(cameraPolicy.contains("viewport") && !cameraPolicy.at("viewport").is_null()){
            try{
                bool submitted=actors::viewport(h,director.package,cameraPolicy.at("viewport"));
                if(!insetReported)h.trace<<"camera.provider inset="<<submitted<<std::endl;
                insetReported=true;
            }catch(const std::exception& e){
                if(!insetReported)h.trace<<"camera.provider inset unavailable "<<e.what()<<std::endl;
                insetReported=true;
            }
        }else insetReported=false;
        return;
    }
}
