// Commands are validated before billing; bindings are stage-local indices,
// not guest pointers. Sampling here never re-enters the guest.
struct Anchor {
    int role{-1},bone{-1};
    ScenePoint offset{};
};
struct Cue {
    Anchor eye,target;
    std::string op,clip;
    unsigned index{},carrier{},bone{};
    double start{},until{};
    float tilt{},yaw{};
    ScenePoint from{},to{};
    bool loop{};
};
std::vector<Cue> cues;
bool panEnabled{};
static ScenePoint point(const Json& v){
    directed::need(v.is_array() && v.size()==3,"Expected xyz");
    const auto p=v.get<ScenePoint>();
    for(float x:p)directed::need(std::abs(x)<=100000,"Invalid coordinate");
    return p;
}
#include "chapter_timeline_surface.inc"
void schedule(const Json& c){
    if(c.at("op")=="scene.patch"){patch(c);return;}
    if(c.at("op")=="fx.emit" || c.at("op")=="hit.bind" || c.at("op")=="hit.clear"){surfaceCommand(c);return;}
    const auto& spec=timeline.spec();
    Cue e;e.op=c.at("op").get<std::string>();
    e.start=timeline.seconds()+double(c.contains("delay")?directed::index(c.at("delay"),0,3600000):0)/1000.;
    e.until=e.start+double(c.contains("ms")?directed::index(c.at("ms"),1,3600000):3600000)/1000.;
    if(e.op=="camera.look"){
        e.eye=bindPoint(c.at("eye"));e.target=bindPoint(c.at("target"));
        if(e.eye.role<0 && e.target.role<0)
            directed::need(std::hypot(e.eye.offset[0]-e.target.offset[0],e.eye.offset[2]-e.target.offset[2])>=5,"Degenerate view");
    }else{
        e.index=directed::actor(spec,c.at("role"));
        if(e.op=="actor.play"){
            e.clip=directed::text(c.at("clip"),64);e.loop=c.value("loop",false);
            directed::checkClip(spec.actors.at(e.index),e.clip);
        }else if(e.op=="actor.move"){
            e.from=point(c.at("from"));e.to=point(c.at("to"));e.yaw=c.at("yaw").get<float>();
            directed::need(std::abs(e.yaw)<=3600,"Invalid yaw");
        }else{
            directed::need(e.op=="actor.attach" && spec.actors[e.index].clips.empty(),"Expected rigid attachment");
            e.carrier=directed::actor(spec,c.at("carrier"));
            const auto& p=*players.at(e.carrier);
            directed::need(p.playback && p.actor->dff_source,"Missing carrier");
            const auto& tree=p.actor->dff_source->hierarchy;
            const auto wrist=directed::index(c.at("bone"),0,1023);
            e.bone=tree.at(wrist);
            e.tilt=c.at("tilt").get<float>();directed::need(std::abs(e.tilt)<=3.2f,"Invalid attachment angle");
        }
    }
    std::erase_if(cues,[&](const auto& old){return old.until<=timeline.seconds() ||
        (e.op==old.op && e.index==old.index && (e.start<=old.start && e.until>=old.until));});
    directed::need(cues.size()<128,"Too many stage cues");
    cues.push_back(std::move(e));
}
void effects(SceneFrame& f){
    const auto t=timeline.seconds();
    for(const auto& e:cues){
        if(t<e.start || t>=e.until)continue;
        if(e.op=="camera.look")continue;
        auto& pose=f.actors.at(e.index);
        if(e.op=="actor.play"){pose.clip=e.clip;pose.time=t-e.start;pose.loop=e.loop;}
        if(e.op=="actor.move"){
            for(int i=0;i<3;++i)pose.position[i]=std::lerp(e.from[i],e.to[i],float((t-e.start)/(e.until-e.start)));
            pose.yaw=e.yaw;
        }
    }
    for(const auto index:tracks.hidden)f.actors.at(index).position={0,-100000,0};
}
void aim(SceneFrame& f){
    const auto t=timeline.seconds();
    for(const auto& e:cues){
        if(e.op!="camera.look" || t<e.start || t>=e.until)continue;
        const auto eye=anchor(f,e.eye),target=anchor(f,e.target);
        if(std::hypot(eye[0]-target[0],eye[2]-target[2])>=5){f.eye=eye;f.target=target;}
    }
    if(panEnabled && ui::scenePan.active){
        const auto pan=ui::scenePan;
        if(pan.yaw!=0 || pan.pitch!=0){
            const auto dx=f.target[0]-f.eye[0],dz=f.target[2]-f.eye[2];
            const auto yaw=std::atan2(dx,-dz)+pan.yaw;
            const auto pitch=std::clamp(std::atan2(f.target[1]-f.eye[1],std::hypot(dx,dz))+pan.pitch,-1.32f,1.32f);
            f.target={f.eye[0]+300*std::sin(yaw)*std::cos(pitch),f.eye[1]+300*std::sin(pitch),
                      f.eye[2]-300*std::cos(yaw)*std::cos(pitch)};
        }
    }
}
void attachments(const SceneFrame& f){
    const auto t=timeline.seconds();
    for(const auto& e:cues){
        if(e.op!="actor.attach" || t<e.start || t>=e.until)continue;
        if(tracks.hidden.contains(e.index))continue;
        const auto& pose=f.actors.at(e.carrier);
        const auto m=worldBones(f,e.carrier).at(e.bone);
        const auto u=float((t-e.start)/(e.until-e.start));
        const auto angle=e.tilt*std::clamp((u-.22f)*8,0.f,1.f)*std::clamp((.8f-u)*8,0.f,1.f);
        const auto c=std::cos(angle),v=std::sin(angle);
        const Matrix rot={1,0,0,0,0,c,v,0,0,-v,c,0,0,0,0,1};
        const auto base=InstanceMatrix({m[12],m[13],m[14]},pose.yaw);
        props[e.index]=MultiplyActorMatrices(base,rot);
        host.scene_renderer->SetDynamicWorldActorTransform(players.at(e.index)->handle,props.at(e.index));
    }
}
