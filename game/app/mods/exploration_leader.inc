// Exploration borrows the original movement body, camera, collision and action
// clock. No script actor, party slot, loaded clip or DAT identity is replaced.
struct ExplorationLeader {
    std::string owner,id,model,action;
    std::uint64_t revision{};
    std::unique_ptr<ArenaSource> source;
    std::unique_ptr<Actor> actor;
    std::unique_ptr<ActorRenderer> renderer;
    std::shared_ptr<const AnimationClip> loaded;
    const AnimationClip* clip{};
    std::vector<Matrix> palette;
    bool reported{};
    void clear(){
        renderer.reset();loaded.reset();clip=nullptr;actor.reset();source.reset();
        action.clear();id.clear();model.clear();revision=0;reported=false;
    }
    void bind(){
        clear();owner.clear();
        if(auto selected=GetContent("control/leader"))owner=selected->package;
    }
    void prepare(ChapterHost& h){
        if(owner.empty() || revision==ActiveParty().revision())return;
        const auto roster=ActiveParty().scene();
        auto who=std::find_if(roster.begin(),roster.end(),[&](const auto& p){const auto* c=ActiveParty().companion(p.id);
            return p.owner==owner && p.hp>0 && (!c || c->leading);});
        if(who==roster.end()){clear();revision=ActiveParty().revision();return;}
        if(who->id==id && who->model==model){revision=ActiveParty().revision();return;}
        clear();revision=ActiveParty().revision();
        try{
            id=who->id;model=who->model;
            if(model.empty() || model.size()>32 || model.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")!=std::string::npos)
                throw std::invalid_argument("expected actor member name");
            source=std::make_unique<ArenaSource>(h.game_data);
            actor=std::make_unique<Actor>(source->ReadOriginalActorResource(
                "gamedata\\PALActor\\"+model+"\\",model,{},true));
            renderer=h.scene_renderer->Backend().createActor();
            if(!renderer)throw std::runtime_error("renderer unavailable");
            renderer->Build(*actor);
        }catch(const std::exception& e){
            clear();revision=ActiveParty().revision();
            h.trace<<"party leader fallback "<<e.what()<<std::endl;
        }
    }
    bool submit(ChapterHost& h,unsigned slot){
        if(!renderer || revision!=ActiveParty().revision() || !h.free_movement ||
           slot!=h.players.Leader() || h.controller.State().actor!=slot || !h.player_actions ||
           (h.player_walks && h.player_walks->Active()) || (h.chapter_jump && h.chapter_jump->InFlight()))return false;
        const auto* playback=h.player_actions->Playback(slot);
        if(!playback)return false;
        try{
            const bool casting=recruitment::casting().actor==id && !recruitment::casting().clip.empty();
            const std::string requested=casting?recruitment::casting().clip:std::string(playback->Action());
            if(action!=requested){
                action=requested;
                loaded.reset();clip=nullptr;
                const auto it=std::find_if(actor->clips.begin(),actor->clips.end(),[&](const auto& c){
                    return SDL_strcasecmp(c.name.c_str(),action.c_str())==0;
                });
                if(it==actor->clips.end())return false;
                if(actor->clip_loader)loaded=actor->clip_loader(it->name);
                clip=loaded?loaded.get():&*it;
            }
            if(!clip)return false;
            SampleActorClipFrames(*actor,clip,casting?recruitment::castTime:playback->Time(),AnimationTimeMode::loop,palette);
            renderer->SetFrames(palette);
            const auto& p=h.players.Slots().at(slot);
            renderer->SetInstanceMatrix(InstanceMatrix(p.position,p.rotation));
            SceneRenderQueue queue;
            ActorRenderOptions options;options.alpha_queue=&queue;
            renderer->Render({},options);queue.Flush();
            if(!reported){
                h.trace<<"party leader submitted id="<<id<<" model="<<model<<" action="<<action
                       <<" scriptSlot="<<slot<<std::endl;
                reported=true;
            }
            return true;
        }catch(const std::exception& e){
            clear();revision=ActiveParty().revision();
            h.trace<<"party leader fallback "<<e.what()<<std::endl;
            return false;
        }
    }
};
