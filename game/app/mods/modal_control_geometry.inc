// Read-only query batch. Never dispatch gameplay events from search nodes.
// Successful ground movement still goes through the live free-move solver.
struct GroundQueries {
    std::unique_ptr<SceneCollision> snapshot;
    float radius{},height{};
    unsigned owner{};
    void build(ChapterHost& h,unsigned slot){
        auto& player=h.players.Slots().at(slot);
        const auto sphere=ActorBindSphere(*player.actor);
        if(!sphere || (*sphere)[3]<=0)throw std::runtime_error("no player bounds");
        radius=std::clamp(h.controller.State().collision_radius,4.f,55.f);
        height=std::clamp((*sphere)[3]*2.f,24.f,220.f);
        owner=h.players.ActorIdentity(slot);
        snapshot=h.scene_collision->SnapshotForDiagnostic(6); // physical walls and objects, no triggers
    }
    bool clear(Vec a,Vec b)const{
        auto wanted=difference(b,a);
        std::array<float,4> upper{a[0],a[1]+height*.625f,a[2],radius};
        std::array<float,4> lower{a[0],a[1]+height*.375f,a[2],radius};
        auto resolved=wanted;
        snapshot->Resolve(upper,lower,resolved,owner);
        return norm(difference(wanted,resolved))<.25f;
    }
    std::optional<Vec> walk(ChapterHost& h,Vec a,Vec b)const{
        const int n=std::max(1,int(std::ceil(steering::horizontal(a,b)/std::max(6.f,radius*.65f))));
        auto start=a;
        for(int i=1;i<=n;i++){
            auto next=between(start,b,float(i)/n);
            next[1]=a[1];
            if(!h.game_movement->CheckPrimaryAndAdjust(next,16,20) || !clear(a,next))return {};
            a=next;
        }
        return a;
    }
    // Bounded steps guard against tunnelling. Collision-only geometry can
    // include invisible walls, visible geometry can include low overhangs.
    bool fly(ChapterHost& h,Vec a,Vec b)const{
        const auto& world=h.DisplayedScene();
        int n=std::max(1,int(std::ceil(norm(difference(b,a))/std::max(5.f,radius*.6f))));
        const auto start=a;
        for(int i=1;i<=n;i++){
            const auto next=between(start,b,float(i)/n);
            if(!clear(a,next))return false;
            for(float dy:{3.f,height*.5f,height*.94f})
                if(WorldSegmentBlocked(world,plus(a,{0,dy,0}),plus(next,{0,dy,0})))return false;
            if(WorldSegmentBlocked(world,plus(next,{0,3,0}),plus(next,{0,height*.94f,0})))return false;
            a=next;
        }
        return true;
    }
    static std::optional<Vec> pick(ChapterHost& h,const RenderCamera& camera,float u,float v){
        if(!(u>=0 && u<=1 && v>=0 && v<=1))return {};
        auto direction=steering::ray(camera.at,camera.right,camera.up,camera.viewWindow,u,v);
        auto to=plus(camera.eye,scaled(direction,std::min(9000.f,camera.farPlane)));
        auto hit=h.game_movement->SweepFloor(camera.eye,to);
        if(!hit || norm(difference(camera.eye,hit->position))<camera.nearPlane)return {};
        return hit->position;
    }
};

// A flight is a collision-tested visual proxy. The grounded actor remains
// authoritative for saving, cancellation and script interruptions. Only a
// confirmed, freshly tested landing is passed to the native placement system.
struct LocalFlight {
    Vec origin{},position{};
    float heading{},pitch{},range{205};
    AssemblyLease draw;
    GroundQueries space;
    std::unique_ptr<ActorRenderer> body;
    std::unique_ptr<SceneRenderer> platform;
    bool reported{},blocked{};
    unsigned slot{};
    std::unique_ptr<ActorRenderer> vehicle;
    Matrix mount{};
    std::vector<Matrix> pose;
    float foot{};
    void mountOwned(ChapterHost& h,const Spec& cfg,const std::string& owner){
        auto& p=h.players.Slots().at(slot);
        auto v=mounts::resolve(h,slot,cfg.at("type").get<unsigned>(),owner);
        auto [model,variant]=cfg.at("fallback").get<std::array<std::string,2>>();
        if(!v.model.empty()){model=v.model;variant=v.texture;}
        auto actor=h.arena_source->ReadOriginalActorResource("gamedata\\PALWeapon\\"+model+"\\",model,variant,true);
        std::vector<Vertex> vertices;
        SampleActorVertices(actor,-1,0,vertices);
        Vec lo{1e7f,1e7f,1e7f},hi{-1e7f,-1e7f,-1e7f};
        for(auto& vertex:vertices)for(int k=0;k<3;++k){
            lo[k]=std::min(lo[k],vertex.position[k]);hi[k]=std::max(hi[k],vertex.position[k]);
        }
        const float span=hi[1]-lo[1],length=cfg.at("length").get<float>();
        if(!(span>4))throw std::runtime_error("invalid vehicle extent");
        const auto width=std::clamp(length/span,1.45f,2.2f);
        mount={width,0,0,0,0,0,length/span,0,0,-1,0,0,
               -width*(lo[0]+hi[0])*.5f,(lo[2]+hi[2])*.5f,(-lo[1]/span-.6f)*length,1};
        vehicle=h.scene_renderer->Backend().createActor();
        if(!vehicle)throw std::runtime_error("no vehicle backend");
        vehicle->Build(actor);
        auto rig=p.role.Text("RA_MODEL");
        auto& poses=cfg.at("poses");
        if(poses.contains(rig)){
            const auto& posture=poses.at(rig);
            auto& a=*p.actor;
            for(const auto& c:a.clips)if(SDL_strcasecmp(c.name.c_str(),posture.at(0).get_ref<const std::string&>().c_str())==0){
                auto loaded=a.clip_loader?a.clip_loader(c.name):nullptr;
                std::vector<Vertex> skin;
                SampleActorClipVertices(a,loaded?loaded.get():&c,posture.at(1).get<float>()/cfg.at("fps").get<float>(),
                                        skin,AnimationTimeMode::clamp,&pose);
                foot=skin.at(0).position[1];
                for(const auto& vertex:skin)foot=std::min(foot,vertex.position[1]);
                break;
            }
        }
        h.trace<<"scene/control vehicle="<<model<<" variant="<<variant<<" rig="<<rig<<" postureFrames="<<pose.size()<<std::endl;
    }
    ~LocalFlight(){if(assemblyLease==&draw)assemblyLease=nullptr;}
    void prepare(ChapterHost& h,unsigned i,const Spec& payload){
        slot=i;
        auto& p=h.players.Slots().at(slot);
        auto& backend=h.scene_renderer->Backend();
        auto facing=h.game_camera->Pose().forward;
        heading=std::atan2(facing[0],facing[2]);pitch=.26f;
        origin=p.position;position=origin;
        space.build(h,i);
        if(payload.contains("owned"))mountOwned(h,payload.at("owned"),payload.at("owner").get<std::string>());
        else {
        const auto& triangles=payload.at("mesh");
        if(!triangles.is_array() || triangles.empty() || triangles.size()>256)
            throw std::runtime_error("expected bounded local carrier");
        for(auto& t:triangles){
            if(!t.is_array() || t.size()!=4)throw std::runtime_error("bad carrier triangle");
            auto color=checkedVec(t[3],1);
            if(*std::min_element(color.begin(),color.end())<0)throw std::runtime_error("bad carrier color");
            mesh.push_back({checkedVec(t[0],120),checkedVec(t[1],120),checkedVec(t[2],120),color});
        }
        platform=backend.createScene();
        }
        body=backend.createActor();
        if(!body || (!platform && !vehicle))throw std::runtime_error("no flight rendering backend");
        body->Build(*p.actor);
        draw.host=&h;draw.replace=slot;
        draw.draw=[this,&h](auto){
            SceneRenderQueue queue;
            ActorRenderOptions options;options.alpha_queue=&queue;
            if(vehicle)vehicle->Render({},options);else platform->Render();
            body->Render({},options);queue.Flush();
            if(!reported){
                h.trace<<"scene/control submitted slot="<<slot<<" triangles="<<mesh.size()<<std::endl;
                reported=true;
            }
        };
    }
    std::vector<ViewLayer::Triangle> mesh;
    bool move(ChapterHost& h,Vec delta){
        auto dest=plus(position,delta);
        if(steering::horizontal(dest,origin)>2200 || std::abs(dest[1]-origin[1])>900 ||
           !space.fly(h,position,dest))return false;
        auto floor=dest;
        if(!h.game_movement->CheckPrimaryAndAdjust(floor,0,1000) || dest[1]-floor[1]<4)return false;
        position=dest;return true;
    }
    bool land(ChapterHost& h){
        GroundQueries now;
        now.build(h,slot);
        auto point=position;
        if(!h.game_movement->CheckPrimaryAndAdjust(point,0,1000) || !now.fly(h,position,point))return false;
        // Explicit stand clearance also checks a zero-distance last step.
        if(!now.clear(point,point))return false;
        h.game_placement->SetCurrent(point);
        return true;
    }
    void prepareDraw(ChapterHost& h){
        if(vehicle){
            auto basis=InstanceMatrix(position,heading/rad);
            vehicle->SetInstanceMatrix(MultiplyActorMatrices(basis,mount));
            if(!pose.empty()){body->SetFrames(pose);basis[13]+=1.5f-foot;}
            else body->SetFrames(h.player_pose_frames);
            body->SetInstanceMatrix(basis);assemblyLease=&draw;return;
        }
        if(h.player_pose_frames.size()!=h.players.Slots().at(slot).actor->frames.size())
            throw std::runtime_error("flight pose unavailable");
        body->SetFrames(h.player_pose_frames);
        auto matrix=InstanceMatrix(position,heading/rad);
        body->SetInstanceMatrix(matrix);
        Scene shape;
        for(const auto& tri:mesh)face(shape,transformPoint(matrix,tri.a),transformPoint(matrix,tri.b),
                                       transformPoint(matrix,tri.c),tri.color);
        upload(*platform,shape);
        assemblyLease=&draw;
    }
    void camera(ChapterHost& h,RenderCamera& c)const{
        float s=std::sin(heading),co=std::cos(heading);
        auto aim=plus(position,{0,space.height*.54f,0});
        c.at={s*std::cos(pitch),-std::sin(pitch),co*std::cos(pitch)};
        c.right={co,0,-s};c.up=outer(c.at,c.right);
        float distance=range;
        while(distance>16 && WorldSegmentBlocked(h.DisplayedScene(),aim,plus(aim,scaled(c.at,-distance))))
            distance*=.72f;
        c.eye=plus(aim,scaled(c.at,-distance));c.nearPlane=std::min(c.nearPlane,1.f);
    }
};
