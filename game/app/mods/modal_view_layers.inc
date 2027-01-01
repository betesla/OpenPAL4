// Compiled on generation change; rendering only samples plain bounded tracks.
struct ViewLayers {
    std::vector<ViewLayer> cameras,outfits,slots,poses;
    std::optional<ViewLayer> travel;
    const Actor* bound{};
    std::vector<std::vector<unsigned>> matches;
    std::vector<Vec> colors;
    bool logged{};
    Uint32 epoch{};
    bool active()const{return !cameras.empty() || !outfits.empty();}
    void load(ChapterHost& h){
        *this={};epoch=SDL_GetTicks();
        auto collect=[&](const char* prefix,auto& out){
            for(auto& [key,file]:SelectedContent(prefix))out.push_back(ReadViewLayer(key,file.text));
            std::stable_sort(out.begin(),out.end(),[](auto& a,auto& b){return a.order<b.order;});
        };
        try{
            collect("camera/layer/",cameras);collect("outfit/layer/",outfits);
            collect("outfit/slot/",slots);collect("pose/layer/",poses);
            if(slots.size()>16 || poses.size()>32)throw std::runtime_error("presentation layer budget exceeded");
            if(auto f=GetContent("travel/presentation"))travel=ReadViewLayer("travel/presentation",f->text);
        }catch(const std::exception& e){h.trace<<"view/layers fallback "<<e.what()<<std::endl;*this={};}
    }
    void bind(ChapterHost& h,const Actor& actor){
        bound=&actor;matches.clear();matches.resize(outfits.size());colors.clear();
        if(outfits.empty() || !actor.render_bindings)return;
        auto& binding=*actor.render_bindings;
        colors.resize(actor.mesh.draws.size());
        for(unsigned j=0;j<outfits.size();++j){
            auto& layer=outfits[j];
            auto bone=layer.joint<0?std::optional<unsigned>{}:joint(actor,layer.joint);
            if(layer.joint>=0 && !bone)continue;
            std::optional<unsigned> hook;
            if(!layer.hook.empty()){
                if(!binding.geometry_user_data || !binding.atomic_frames)continue;
                hook=FindActorHookAtomic(actor,layer.hook);
                if(!hook)continue;
            }
            for(unsigned i=0;i<colors.size();++i){
                auto b=binding.draws.at(i);
                if((hook && *hook!=b.atomic) || (layer.atomic>=0 && unsigned(layer.atomic)!=b.atomic) ||
                   (layer.slot>=0 && unsigned(layer.slot)!=b.material_slot))continue;
                if(bone){
                    const auto& draw=actor.mesh.draws[i];
                    double weighted{};
                    for(unsigned v=0;v<draw.count;++v){
                        auto& skin=actor.influences.at(draw.first+v);
                        for(unsigned k=0;k<4;k++)if(skin.weights[k]>0){
                            auto id=actor.palettes.at(skin.bones[k]).frame;
                            while(id>*bone && actor.frames.at(id).parent>=0)id=unsigned(actor.frames.at(id).parent);
                            if(id==*bone)weighted+=skin.weights[k];
                        }
                    }
                    if(!draw.count || weighted/draw.count<layer.weight)continue;
                }
                matches[j].push_back(i);
            }
            h.trace<<"view/layers material "<<layer.key<<" draws="<<matches[j].size()<<std::endl;
        }
    }
    void sample(ChapterHost& h,const PlayerSlot& player,RenderCamera& camera){
        const auto& actor=*player.actor;
        if(bound!=&actor)bind(h,actor);
        float seconds=(SDL_GetTicks()-epoch)*.001f;
        auto value=[&](auto& l){return l.sample(std::fmod(seconds,l.seconds)/l.seconds);};
        std::fill(colors.begin(),colors.end(),Vec{1,1,1});
        for(unsigned j=0;j<outfits.size();++j){
            auto tint=value(outfits[j]);
            for(auto i:matches[j])for(unsigned k=0;k<3;++k)colors[i][k]*=tint[k];
        }
        for(auto& layer:cameras){
            Vec pivot=camera.eye;
            if(layer.joint>=0){
                auto frame=joint(actor,layer.joint);
                if(!frame || *frame>=h.player_pose_frames.size())continue;
                pivot=center(MultiplyActorMatrices(InstanceMatrix(player.position,player.rotation),h.player_pose_frames[*frame]));
            }
            auto offset=value(layer);
            auto result=plus(pivot,plus(scaled(camera.right,offset[0]),plus(scaled(camera.up,offset[1]),scaled(camera.at,offset[2]))));
            if(layer.collision && WorldSegmentBlocked(h.DisplayedScene(),pivot,result)){
                float lo=0,hi=1;
                for(int i=0;i<6;i++){
                    float mid=(lo+hi)*.5f;
                    if(WorldSegmentBlocked(h.DisplayedScene(),pivot,between(pivot,result,mid)))hi=mid;
                    else lo=mid;
                }
                result=between(pivot,result,lo*.95f);
            }
            camera.eye=result;
            if(!logged)h.trace<<"view/layers camera "<<layer.key<<" joint="<<layer.joint<<std::endl;
        }
        logged=true;
    }
};
