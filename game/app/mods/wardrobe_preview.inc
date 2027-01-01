// Inside modal_view.cpp's game-thread namespace. Never detach the real
// animation controller, resource binding, slot or world on a failed preview.
struct WardrobePreview {
    struct Costume {
        std::string model,composed;
        const Actor* source{};
        std::unique_ptr<Actor> actor;
        std::unique_ptr<ActorRenderer> renderer;
        std::vector<Matrix> palette;
        bool reported{};
    };
    using Collection=std::map<unsigned,Costume>;
    PlayerSkinLease lease;
    Collection current;
    std::string revision,lastError;
    std::uint32_t last{};
    std::uint64_t context{},policyGeneration{};
    ExplorationLeader leader;
    ~WardrobePreview(){if(playerSkinLease==&lease)playerSkinLease=nullptr;}
    void release(){
        current.clear();revision.clear();
    }
    static void reading(bool active){
        const auto reply=Spec::parse(DevRequest(Spec{{"op","wardrobe.read"},{"active",active}}.dump()));
        if(!reply.contains("revision"))throw std::runtime_error("wardrobe read denied");
    }
    static std::string contentHash(const wardrobe::geometry::Bytes& bytes){
        integrity::DataSha256 digest;digest.Update(bytes.data(),bytes.size());return digest.Finish();
    }
    static Actor assemble(ArenaSource& source,const std::string& model,const Spec& plan,std::string& composed){
        const auto directory="gamedata\\PALActor\\"+model+"\\";
        const auto read=[&](const Spec& part,bool extra){
            if(extra){
                auto result=Spec::parse(DevRequest(Spec{{"op","wardrobe.read"},{"active",true},{"component",part.at("owner")}}.dump()));
                if(!result.contains("revision"))throw std::runtime_error("Wardrobe component unavailable");
            }
            auto bytes=source.ReadObjectMember(directory,model+".dff");
            if(extra)reading(true);
            const auto& hash=part.at("sha256").get_ref<const std::string&>();
            if(!bytes || (!hash.empty() && contentHash(*bytes)!=hash))
                throw std::runtime_error("Wardrobe component bytes changed");
            return std::move(*bytes);
        };
        auto data=read(plan.at("base"),false);
        for(const auto& layer:plan.at("extras")){
            const auto add=read(layer,true);
            const auto indices=layer.at("geometry").get<std::vector<unsigned>>();
            data=wardrobe::geometry::combine(data,add,indices);
        }
        auto actor=ReadOriginalActor(data,[&](std::string_view texture){return source.ReadOriginalTexture(directory,texture);});
        PrepareActorTextureFiltering(actor);
        PrepareActorGeometryFlags(actor);
        composed=contentHash(data);
        return actor;
    }
    bool submit(ChapterHost& h,unsigned i){
        if(context!=h.context_generation || !canObserve(h))return false;
        if(leader.submit(h,i))return true;
        const auto it=current.find(i);
        if(it==current.end())return false;
        auto& dress=it->second;
        const auto& p=h.players.Slots().at(i);
        if(p.actor.get()!=dress.source)return false;
        if(h.player_actions && h.player_actions->Playback(i))h.player_actions->SampleFrames(i,dress.palette);
        else if(h.controller.State().actor && *h.controller.State().actor==i)dress.palette=h.player_pose_frames;
        else return false;
        if(dress.palette.size()!=dress.actor->frames.size())return false;
        dress.renderer->SetFrames(dress.palette);
        dress.renderer->SetInstanceMatrix(InstanceMatrix(p.position,p.rotation));
        SceneRenderQueue queue;
        ActorRenderOptions options;options.alpha_queue=&queue;
        dress.renderer->Render({},options);queue.Flush();
        if(!dress.reported){
            h.trace<<"wardrobe submitted revision="<<revision<<" model="<<dress.model<<" slot="<<i<<std::endl;
            if(!dress.composed.empty())h.trace<<"wardrobe composed revision="<<revision<<" model="<<dress.model
                       <<" slot="<<i<<" sha256="<<dress.composed<<" frames="<<dress.palette.size()<<std::endl;
            dress.reported=true;
        }
        return true;
    }
    void tick(ChapterHost& h){
        if(!h.scene_renderer || h.graphics_handoff || h.graphics_abandoned || context!=h.context_generation){
            release();leader.clear();context=h.context_generation;
        }
        if(!canObserve(h) || h.graphics_handoff || h.graphics_abandoned)return;
        leader.prepare(h);
        lease.host=&h;
        lease.submit=[this,&h](unsigned slot){return submit(h,slot);};
        refresh(h);
        if(leader.renderer || !current.empty())playerSkinLease=&lease;
        else if(playerSkinLease==&lease)playerSkinLease=nullptr;
    }
    void refresh(ChapterHost& h){
        const auto now=SDL_GetTicks();
        if(last && now-last<500)return;
        last=now;
        std::string checking;
        const auto acknowledge=[&](bool ok){
            if(checking.empty())return;
            auto result=Spec::parse(DevRequest(Spec{{"op","wardrobe.checked"},{"revision",checking},{"ok",ok}}.dump()));
            if(!result.contains("revision"))throw std::runtime_error("Wardrobe preview confirmation failed");
            checking.clear();
        };
        try{
            const auto meta=Spec::parse(DevRequest(R"({"op":"wardrobe.probe"})"));
            if(!meta.contains("revision")){release();return;}
            const auto next=meta.at("revision").get<std::string>();
            const auto& actors=meta.at("actors");
            const auto pending=meta.value("pending",std::string{});
            if(!pending.empty())checking=next;
            if(next.empty()){
                if(!revision.empty())h.trace<<"wardrobe restored revision="<<revision<<std::endl;
                release();return;
            }
            std::map<unsigned,std::string> wanted;
            const auto generation=meta.value("policyGeneration",std::uint64_t{});
            bool same=next==revision && generation==policyGeneration;
            h.players.VisitActive([&](unsigned i){
                const auto& p=h.players.Slots().at(i);
                const auto model=p.role.Text("RA_MODEL");
                if(std::find(actors.begin(),actors.end(),model)==actors.end())return;
                wanted.emplace(i,model);
                if(!current.contains(i) || current.at(i).source!=p.actor.get())same=false;
            });
            if(checking.empty() && same && wanted.size()==current.size())return;
            if(checking.empty() && wanted.empty()){release();return;}
            Collection candidate;
            reading(true);
            try{
                // A fresh source isolates the texture cache from the active
                // game and from discarded candidate generations.
                ArenaSource source(h.game_data);
                // An off-party model has no renderer to validate it. Decode
                // just the requested composition once, including its textures.
                if(!pending.empty() && meta.at("components").contains(pending) &&
                   std::none_of(wanted.begin(),wanted.end(),[&](const auto& row){return row.second==pending;})){
                    std::string digest;
                    (void)assemble(source,pending,meta.at("components").at(pending),digest);
                }
                for(const auto& [i,name]:wanted){
                    auto& c=candidate[i];c.model=name;c.source=h.players.Slots().at(i).actor.get();
                    if(meta.contains("components") && meta.at("components").contains(name))
                        c.actor=std::make_unique<Actor>(assemble(source,name,meta.at("components").at(name),c.composed));
                    else c.actor=std::make_unique<Actor>(source.ReadOriginalActorResource(
                        "gamedata\\PALActor\\"+name+"\\",name,{},true));
                    if(!c.source || c.source->frames.size()!=c.actor->frames.size() ||
                       !std::equal(c.source->frames.begin(),c.source->frames.end(),c.actor->frames.begin(),
                           [](const auto& a,const auto& b){return a.parent==b.parent;}))
                        throw std::runtime_error("wardrobe incompatible skeleton");
                    if(!c.composed.empty() && (!c.source->dff_source || !c.actor->dff_source ||
                       c.source->dff_source->hierarchy!=c.actor->dff_source->hierarchy))
                        throw std::runtime_error("Wardrobe component bone mapping mismatch");
                    c.renderer=h.scene_renderer->Backend().createActor();
                    if(!c.renderer)throw std::runtime_error("wardrobe renderer unavailable");
                    c.renderer->Build(*c.actor);
                }
            }catch(...){reading(false);throw;}
            reading(false);
            acknowledge(true);
            revision=next;policyGeneration=generation;current.swap(candidate);
            lastError.clear();
        }catch(const std::exception& e){
            if(!checking.empty()){
                try{acknowledge(false);}catch(const std::exception&){release();}
                last=0;
            }else release();
            if(lastError!=e.what()){lastError=e.what();h.trace<<"wardrobe fallback "<<lastError<<std::endl;}
        }
    }
};
