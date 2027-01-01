// Optional, owner-scoped blocking and rigid prop attachments. Reuse the
// standard bound actors, clocks and render ownership of the stage transaction.
void blocking(const SceneSpec& s,SceneSpec& view,bool show,ScenePoint& center) {
    const auto src=GetContent("venue/staging/"+s.key.substr(6));
    if(!src)return;
    const auto target=GetContent(s.key);
    venue::check(target && src->package==s.owner && src->author==target->author &&
                 src->generation==target->generation && src->text.size()<=8192,"Scene staging owner mismatch");
    const auto j=Json::parse(src->text);
    venue::check(j.is_object() && j.at("schema")==1 && j.at("props").is_array() &&
                 j.at("props").size()==2 && j.at("offsets").is_array() &&
                 j.at("offsets").size()==s.interaction.at("seats").size(),"Invalid staging");
    const auto dx=j.at("offsets").at(table.seat).get<double>();
    const auto speed=j.at("speed").get<double>(),interval=j.at("interval").get<double>();
    const auto lane=j.at("lane").get<std::array<double,3>>();
    const auto walk=j.at("walk").get<std::string>();
    venue::check(std::abs(dx)<=200 && speed>=10 && speed<=500 && interval>=.1 && interval<=2 &&
                 std::abs(lane[0])<100000 && std::abs(lane[1])<100000 && std::abs(lane[2])<100000 &&
                 lane[0]>lane[2] && scene_assets::valid(walk),"Invalid staging movement");
    center[0]+=float(dx);
    for(auto& camera:view.camera){camera[1]+=dx;camera[4]+=dx;}
    auto& actors=view.actors;
    const auto hostMat=actors[0].path.front();
    const auto side=hostMat[3]>center[2]?1.:-1.;
    const unsigned server=actors.at(1).clips.size()==3?2u:1u;
    if(server==2){
        auto& guest=actors[1].path.front();
        guest[4]=std::atan2(hostMat[1]-guest[1],hostMat[3]-guest[3]-19*side)*180./std::numbers::pi;
    }
    auto& waiter=actors.at(server);
    waiter.clips.push_back({view.duration+1,1,0,walk,true});
    int rank=0;
    for(int k=0;k<int(actors.size())-int(server)-1;++k){
        const auto i=side>0?server+1+k:actors.size()-1-k;
        auto& actor=actors.at(i);
        auto mark=actor.path.back();
        mark[1]+=dx;mark[0]=0;
        actor.path={mark};
        if(show)continue;
        const auto chosen=(table.picks&(1u<<(i-server-1)))!=0;
        if(chosen || mark[1]>=lane[2]){
            actor.clips.push_back({view.duration+1,1,0,walk,true});
            continue;
        }
        // Stagger the gait from the upper landing through the foot of the
        // stair. Opposite seats reverse columns, not the physical stair.
        const auto start=rank++*interval;
        const auto foot=start+(lane[0]-lane[2])/speed;
        const auto finish=foot+(lane[2]-mark[1])/speed;
        const auto yaw=side>0?360.:180.;
        actor.path={{0,lane[0],lane[1]-10000,mark[3],270}};
        if(start>0)actor.path.push_back({start,lane[0],lane[1]-10000,mark[3],270});
        actor.path.push_back({start+.001,lane[0],lane[1],mark[3],270});
        actor.path.push_back({foot,lane[2],mark[2],mark[3],270});
        actor.path.push_back({finish,mark[1],mark[2],mark[3],270});
        actor.path.push_back({finish+.14,mark[1],mark[2],mark[3],270});
        actor.path.push_back({finish+.53,mark[1],mark[2],mark[3],yaw});
        auto idle=actor.clips.front();idle.at=finish;
        actor.clips={{0,1,0,walk,true},idle};
    }
    int n=0;
    for(const auto& prop:j.at("props")){
        auto& a=actors.emplace_back();
        a.model=prop.at("model").get<std::string>();
        venue::check(scene_assets::scoped(a.model) && scene_assets::valid(a.model.substr(6)) &&
                     std::abs(prop.at("tilt").get<float>())<=3.2f,"Invalid prop");
        venue::range(prop.at("wrist"),0,1023);
        a.id="attachment"+std::to_string(n++);a.path={{0,hostMat[1],hostMat[2]-10000,hostMat[3],0}};
    }
    view.interaction=j;
}
