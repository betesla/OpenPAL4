// Executed from the game thread before drawing. A provider owns only a bounded
// JSON continuation. Neither GPU submission nor the audio thread enters a VM.
struct ViewProgram {
    std::string package,api;
    Spec state=nullptr,bindings=Spec::array();
    std::uint64_t generation{};
    explicit operator bool()const{return !package.empty();}
    void bind(const TextContent& source,const Spec& doc,std::string name){
        package=source.package;generation=source.generation;api=std::move(name);
        bindings=doc.at("bindings");
    }
    Spec send(Spec input){
        input["state"]=state;
        Spec request={{"op","service.json"},{"api",api},{"owner",package},{"handler","director"},
                      {"version","^1.0.0"},{"value",std::move(input)}};
        auto reply=Spec::parse(DevRequest(request.dump()));
        if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
        if(reply.at("provider")!=package || reply.value("generation",generation)!=generation)
            throw std::runtime_error("presentation provider retired");
        auto result=reply.at("result");
        if(!result.is_object() || result.dump().size()>32768 || result.at("state").dump().size()>8192)
            throw std::runtime_error("presentation provider budget exceeded");
        state=result.at("state");
        return result;
    }
};
float bounded(const Spec& data,float lo,float hi){
    if(!data.is_number())throw std::invalid_argument("numeric output required");
    float x=data.get<float>();
    if(!std::isfinite(x) || x<lo || x>hi)throw std::invalid_argument("view output exceeds bounds");
    return x;
}
Vec checkedVec(const Spec& data,float range){
    if(!data.is_array() || data.size()!=3)throw std::invalid_argument("three components required");
    return {bounded(data[0],-range,range),bounded(data[1],-range,range),bounded(data[2],-range,range)};
}
bool compatible(const PlayerSlot& p,const ViewLayer& layer){
    return p.actor && p.actor->frames.size()==unsigned(layer.frames) &&
        (!layer.role || p.role.Number("ROLE_ID")==unsigned(layer.role)) &&
        (layer.model.empty() || layer.model==p.role.Text("RA_MODEL"));
}
Vec transformPoint(const Matrix& matrix,Vec v){
    auto r=center(matrix);
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)r[i]+=matrix[j*4+i]*v[j];
    return r;
}
void appendSlot(Scene& scene,const ViewLayer& layer,const Matrix& transform,float clock){
    auto offset=layer.sample(std::fmod(clock,layer.seconds)/layer.seconds);
    auto at=[&](Vec v){return transformPoint(transform,plus(v,offset));};
    for(auto& tri:layer.mesh)face(scene,at(tri.a),at(tri.b),at(tri.c),tri.color);
}
struct Assembly {
    AssemblyLease lease;
    std::map<unsigned,std::unique_ptr<SceneRenderer>> pieces;
    std::set<std::string> logged;
    void retire(){
        if(assemblyLease==&lease)assemblyLease=nullptr;
        pieces.clear();lease={};
    }
    ~Assembly(){retire();}
    void sample(ChapterHost& h,const std::vector<ViewLayer>& slots,const std::vector<ViewLayer>& poses,float clock){
        if(assemblyLease==&lease)assemblyLease=nullptr;
        if(slots.empty() || !h.scene_renderer || !h.players.Prepared() || !ChapterWorldReady(h) ||
           ChapterStage(h) || h.graphics_abandoned || h.graphics_handoff || h.world_map.View().visible ||
           !h.application_states || h.application_states->CurrentStateId()!=1u){
            pieces.clear();return;
        }
        auto snapshot=actors::snapshot(h);
        Spec requests=Spec::array();
        std::vector<std::pair<unsigned,const ViewLayer*>> selection;
        for(auto& item:snapshot.at("actors")){
            if(item.at("kind")!="player")continue;
            auto index=item.at("slot").get<unsigned>();
            auto& player=h.players.Slots().at(index);
            if(!player.active)continue;
            for(auto& layer:slots)if(compatible(player,layer)){
                requests.push_back({{"handle",item.at("handle")},{"bone",layer.frame}});
                selection.emplace_back(index,&layer);
            }
        }
        if(selection.empty()){pieces.clear();return;}
        auto samples=actors::sample(h,requests);
        if(samples.size()!=selection.size())throw std::runtime_error("incomplete attachment samples");
        std::map<unsigned,Scene> meshes;
        for(unsigned i=0;i<selection.size();++i){
            auto [index,layer]=selection[i];
            auto transform=samples.at(i).at("matrix").get<Matrix>();
            for(auto& pose:poses)if(pose.frame==layer->frame && compatible(h.players.Slots()[index],pose)){
                auto angles=pose.sample(std::fmod(clock,pose.seconds)/pose.seconds);
                transform=MultiplyActorMatrices(transform,InstanceMatrix(Vec{},angles));
            }
            appendSlot(meshes[index],*layer,transform,clock);
            if(logged.insert(layer->key).second)
                h.trace<<"view/assembly bound "<<layer->key<<" slot="<<index<<" bone="<<layer->frame<<std::endl;
        }
        for(auto it=pieces.begin();it!=pieces.end();)
            if(!meshes.contains(it->first))it=pieces.erase(it);else ++it;
        for(auto& [index,mesh]:meshes){
            auto& piece=pieces[index];
            if(!piece)piece=h.scene_renderer->Backend().createScene();
            if(!piece)throw std::runtime_error("missing assembly backend");
            upload(*piece,mesh);
        }
        lease.host=&h;
        lease.draw=[this,&h](std::uint32_t index){
            auto it=pieces.find(index);
            if(it!=pieces.end()){
                it->second->Render();
                if(logged.insert(":submitted"+std::to_string(index)).second)
                    h.trace<<"view/assembly submitted slot="<<index<<std::endl;
            }
        };
        assemblyLease=&lease;
    }
};
