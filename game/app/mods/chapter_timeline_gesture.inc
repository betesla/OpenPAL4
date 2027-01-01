// Signed role tracks share the same mixer time as the performance; temporary
// gestures never seek, pause or replace the dancers' clocks.
unsigned chosen{};
std::array<float,6> offset{};
double previousSample{};
int gesture{-1};
double began{};
bool together{},returning{};
ScenePoint target{};
void poseTable(SceneFrame& f) {
    const auto& spec=timeline.spec();
    if(spec.actors.size()<2)return;
    const auto& hostPose=f.actors.front();
    const auto side=hostPose.position[2]>target[2]?1.f:-1.f;
    auto server=std::size_t(1);
    if(spec.actors[1].clips.size()==3)++server;
    const auto elapsed=timeline.seconds()-began;
    if(elapsed>=3.2 || elapsed<0)gesture=-1;
    const auto play=[&](std::size_t which,std::size_t index){
        auto& a=f.actors.at(which);
        a.clip=spec.actors.at(which).clips.at(index).clip;
        a.time=elapsed;a.loop=false;
    };
    const auto dt=float(std::max(0.,timeline.seconds()-previousSample));
    previousSample=timeline.seconds();
    const bool staged=spec.interaction.contains("props");
    const auto limit=f.actors.size()-(staged?2:0);
    for(auto i=server+1;i<limit && i<=server+6;++i){
        const auto slot=i-server-1;
        auto& step=offset[slot];
        const auto goal=chosen&(1u<<slot)?32.f:0.f;
        step=dt>0?step+std::clamp(goal-step,-73*dt,73*dt):goal;
        f.actors[i].position[2]+=side*step;
        if(staged && std::abs(goal-step)>.01f){
            f.actors[i].clip=spec.interaction.at("walk").get<std::string>();
            f.actors[i].time=std::abs(goal-step)/73.;
            f.actors[i].loop=true;
            if(step<goal)f.actors[i].time=32./73.-f.actors[i].time;
        }
    }
    if(audience){
        f.eye=hostPose.position;f.eye[1]+=47;f.eye[2]-=side*22;f.target=target;
        const auto pan=ui::scenePan;
        if(pan.active && (pan.yaw!=0 || pan.pitch!=0)){
            const float dx=target[0]-f.eye[0],dz=target[2]-f.eye[2];
            const auto yaw=std::atan2(dx,-dz)+pan.yaw;
            const auto pitch=std::clamp(std::atan2(target[1]-f.eye[1],std::hypot(dx,dz))+pan.pitch,-1.32f,1.32f);
            f.target={f.eye[0]+300*std::sin(yaw)*std::cos(pitch),f.eye[1]+300*std::sin(pitch),
                      f.eye[2]-300*std::cos(yaw)*std::cos(pitch)};
        }
    }
    if(staged){
        // Bring the server in from the aisle, finish the service and walk
        // back; leave the table visible during both approaches.
        auto& waiter=f.actors[server];
        if(gesture!=1 && began>0 && elapsed>=3.2 && elapsed<3.85 && returning){
            waiter.position=hostPose.position;
            waiter.position[0]+=side*(5+54*float(elapsed-3.2)/.65f);
            waiter.position[1]-=6.39f;waiter.position[2]-=side*28;
            waiter.yaw=side>0?90.f:270.f;
            play(server,1);waiter.loop=true;
        }
    }
    if(gesture<0)return;
    returning=gesture==1;
    if(gesture==0){play(0,1);if(together && server>1)play(1,1);}
    if(gesture==1){
        auto& waiter=f.actors[server];waiter.position=hostPose.position;
        waiter.position[0]+=side*5;waiter.position[1]-=6.39f;waiter.position[2]-=side*28;
        waiter.yaw+=180;play(server,0);
        if(staged && elapsed<.32){
            waiter.position[0]+=side*54*(1-float(elapsed)/.32f);
            waiter.yaw=side>0?270.f:90.f;play(server,1);waiter.loop=true;
        }
    }
    if(gesture==2)play(0,2);
    if(gesture==3 && server>1)play(1,2);
    if(staged && audience && gesture==3 && server>1){
        f.target=f.actors[1].position;f.target[1]+=29;
        return;
    }
    f.target=hostPose.position;f.target[1]+=23;f.target[2]-=side*12;
    if(server>1)f.target[0]=(f.target[0]+f.actors[1].position[0])*.5f;
    f.eye=f.target;f.eye[2]-=side*112;f.eye[0]+=side*68;f.eye[1]+=36;
}
