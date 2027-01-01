// Per-instance attachments, camera and overlay anchors resolve only after
// absolute animation seek. No native handles ever go into a render callback.

struct Emitter {
    Anchor from,to;
    double start{},until{};
    unsigned count{},color{};
    float size{};
    std::optional<ScenePoint> origin;
};
struct Pick {
    Anchor center;
    int slot{};
    float radius{};
};
directed::Tracks tracks;
std::map<int,Pick> picks;
std::vector<Emitter> emitters;
std::map<unsigned,std::vector<Matrix>> bones;
std::map<unsigned,Matrix> props;
std::uint64_t surfaceSerial{++surface::nextSerial};
ScenePoint origin{};
bool nativeActors{};
Json requests=Json::array();
Anchor bindPoint(const Json& arg){
    Anchor b;
    if(arg.is_array()){b.offset=point(arg);return b;}
    b.role=int(directed::actor(timeline.spec(),arg.at("role")));
    if(arg.contains("offset"))b.offset=point(arg.at("offset"));
    if(arg.contains("bone")){
        const auto& p=*players.at(b.role);
        directed::need(p.playback && p.actor->dff_source,"Missing bone actor");
        const auto index=directed::index(arg.at("bone"),0,1023);
        b.bone=int(p.actor->dff_source->hierarchy.at(index));
        directed::need(b.bone>=0,"Invalid hierarchy index");
    }
    return b;
}
Matrix actorMatrix(const SceneFrame& f,unsigned i)const{
    if(auto it=props.find(i);it!=props.end())return it->second;
    const auto& pose=f.actors.at(i);
    return InstanceMatrix(pose.position,pose.yaw);
}
const std::vector<Matrix>& worldBones(const SceneFrame& f,unsigned i){
    auto [it,fresh]=bones.try_emplace(i);
    if(fresh && players.at(i)->playback){
        players.at(i)->playback->SampleFrames(it->second);
        const auto root=actorMatrix(f,i);
        for(auto& bone:it->second)bone=MultiplyActorMatrices(root,bone);
    }
    return it->second;
}
ScenePoint anchor(const SceneFrame& f,const Anchor& b){
    if(b.role<0)return b.offset;
    const auto m=b.bone<0?actorMatrix(f,b.role):worldBones(f,b.role).at(b.bone);
    ScenePoint out{};
    for(int i=0;i<3;++i)out[i]=m[12+i]+b.offset[i];
    return out;
}
void patch(const Json& c){
    tracks.patch(timeline,origin,c);
    const bool reset=c.value("reset",false);
    if(reset){
        cues.clear();emitters.clear();picks.clear();requests=Json::array();
        surfaceSerial=++surface::nextSerial;
    }
    if(c.contains("sample") || c.contains("hide"))directed::need(nativeActors,"Missing native actor declaration");
    if(c.contains("sample")){
        const auto& input=c.at("sample");
        directed::need(input.is_array() && input.size()<=16,"Scene sample budget");
        if(!input.empty())(void)actors::sample(host,input);
        requests=input;
    }
    if(nativeActors && (c.contains("hide") || reset)){
        auto handles=c.value("hide",Json::array());
        directed::need(handles.is_array() && handles.size()<=32,"Scene lease budget");
        actors::lease(host,timeline.spec().owner,handles);
    }
}
void surfaceCommand(const Json& c){
    const auto& op=c.at("op");
    if(op=="hit.clear"){
        picks.clear();surfaceSerial=++surface::nextSerial;return;
    }
    if(op=="hit.bind"){
        const auto slot=directed::index(c.at("id"),0,31);
        const auto radius=c.value("radius",20.f);
        directed::need(radius>=2 && radius<=96,"Scene hit radius");
        picks[slot]={bindPoint(c),slot,radius};
        surfaceSerial=++surface::nextSerial;
        return;
    }
    Emitter e;
    e.start=timeline.seconds()+double(c.contains("delay")?directed::index(c.at("delay"),0,60000):0)/1000.;
    e.until=e.start+directed::index(c.at("ms"),1,10000)/1000.;
    e.from=bindPoint(c.at("from"));
    if(c.at("kind")=="line")e.to=bindPoint(c.at("to"));
    else{
        directed::need(c.at("kind")=="burst","Unknown scene emitter");
        e.count=c.contains("count")?directed::index(c.at("count"),1,32):8;
    }
    e.size=c.value("size",2.f);
    directed::need(e.size>=.5f && e.size<=24,"Invalid FX size");
    if(c.contains("color")){
        const auto& color=c.at("color");
        directed::need(color.is_number_integer() && color>=0 && color<=UINT32_MAX,"Invalid RGBA");
    }
    e.color=c.value("color",0xffffffffu);
    std::erase_if(emitters,[&](const auto& old){return old.until<=timeline.seconds();});
    std::size_t total=std::max(1u,e.count);
    for(const auto& old:emitters)total+=std::max(1u,old.count);
    directed::need(emitters.size()<32 && total<=256,"Scene effect budget");
    emitters.push_back(e);
}
void publishSurface(const SceneFrame& f){
    if(activeStage!=this)return;
    const auto& spec=timeline.spec();
    if(nativeActors)for(unsigned i=0;i<players.size();++i){
        const auto& actor=spec.actors.at(i);
        const auto m=actorMatrix(f,i);
        actors::publish(host,spec.owner,actor.id,actor.model,{m[12],m[13],m[14]},worldBones(f,i));
    }
    if(picks.empty() && emitters.empty()){
        if(surface::frame.serial)surface::frame={};
        return;
    }
    surface::Frame dst;
    dst.owner=spec.owner;dst.key=spec.key;dst.serial=surfaceSerial;
    if(host.height && host.width){
        const auto view=camera.Matrix(float(host.width)/host.height,0,GameCameraFit::preserve_vertical_widescreen);
        for(const auto& [slot,pick]:picks){
            if(tracks.hidden.contains(pick.center.role))continue;
            const auto where=anchor(f,pick.center);
            const auto at=surface::project(view,where);
            if(at)dst.hits.push_back({*at,pick.radius,slot,where[2]});
        }
        const auto t=timeline.seconds();
        std::erase_if(emitters,[&](const auto& e){return e.until<=t;});
        for(auto& e:emitters){
            if(t<e.start)continue;
            if(!e.count){
                const auto a=surface::project(view,anchor(f,e.from)),b=surface::project(view,anchor(f,e.to));
                if(a && b)dst.strokes.push_back({*a,*b,e.size,e.color});
                continue;
            }
            if(!e.origin)e.origin=anchor(f,e.from);
            const auto u=float((t-e.start)/(e.until-e.start));
            for(unsigned n=0;n<e.count;++n){
                auto p=*e.origin;
                const float angle=float(n)*2.39996323f;
                const float radius=(18.f+float(n%6)*4.f)*u;
                p[0]+=std::sin(angle)*radius;p[2]+=std::cos(angle)*radius;
                p[1]+=u*(74.f+float(n%4)*9.f-120.f*u);
                if(auto pt=surface::project(view,p)){
                    const auto alpha=unsigned(float(e.color&255u)*std::min(1.f,(1-u)*4.f));
                    dst.strokes.push_back({*pt,*pt,e.size,(e.color&0xffffff00u)|alpha});
                }
            }
        }
    }
    surface::frame=std::move(dst);
}
