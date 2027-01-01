// Render only the corridor needed by this flight. The full signed DEM remains
// in the verified VFS. Native coordinates: right-handed, Y up, 40 units/metre.
struct Route {
    std::unique_ptr<DrapeModel> fabric;
    std::optional<ViewLayer> presentation;
    std::optional<TravelOutput> output;
    std::vector<ViewLayer> slots,poses;
    float currentClearance{},tangent{};
    bool turned{};
    Uint32 lastTick{};
    TravelLease travel;
    Wind wind;
    bool fast{};
    float rate{},clock{},length{},heading{},sky{},altitude{},progress{},pitch{};
    Vec from{},along{},across{};
    std::array<float,129> clearance{};
    struct Mount {
        int first{},count{1},owner{-1};
        Vec offset{};
        std::unique_ptr<ActorRenderer> blade;
        Matrix local{};
        float length{};
    };
    std::vector<Passenger> people;
    std::vector<Mount> mounts;
    std::unique_ptr<SceneRenderer> wakes;
    ~Route(){if(travelLease==&travel)travelLease=nullptr;}
    void landscape(ChapterHost& h,const Spec& spec,SceneRenderer& terrain){
        auto data=gameResources.open(spec.at("grid").get<std::string>());
        auto [w,d]=spec.at("size").get<std::array<int,2>>();
        if(!data || data.size!=std::uint64_t(w)*d*2)throw std::runtime_error("missing route elevation field");
        auto bytes=data.bytes(32*1024*1024);
        auto [sx,sy]=spec.at("scale").get<std::array<float,2>>();
        const auto& map=h.world_map.View();
        auto marker=[&](std::string name)->Vec{
            auto [x,z]=spec.at("markers").at(name).get<std::array<float,2>>();
            return {-sx*x,0,-sx*z};
        };
        auto a=marker(h.arena->description.world);
        auto b=marker(std::string(map.locations.at(*map.pending).name));
        length=norm(difference(b,a));
        if(length<1)throw std::runtime_error("coincident route endpoints");
        along=unit(difference(b,a));across={along[2],0,-along[0]};
        heading=std::atan2(along[0],along[2]);
        auto read=[&](int x,int z){
            auto i=2*(std::clamp(z,0,d-1)*w+std::clamp(x,0,w-1));
            int v=int(bytes[i])+256*int(bytes[i+1]);
            return v>=32768?v-65536:v;
        };
        auto sample=[&](float x,float z){
            float u=-(x+a[0])/sx,v=-(z+a[2])/sx;
            return read(int(std::round(u)),int(std::round(v)));
        };
        const int rows=std::clamp(int(length/sx)+170,180,660);
        constexpr int cols=128;
        const float overshoot=sx*85;
        const float step=(length+2*overshoot)/rows;
        Scene mesh;
        mesh.vertices.reserve(std::size_t(rows)*cols*6);
        std::array<Vec,cols+1> back{},front{};
        std::array<bool,cols+1> water{};
        std::array<bool,cols+1> lastWater{};
        int trees=0,falls=0,maxTrees=0,maxFalls=0;
        if(spec.contains("environment")){
            auto& env=spec.at("environment");
            maxTrees=env.at("trees").get<int>();maxFalls=env.at("cascades").get<int>();
            fabric=std::make_unique<DrapeModel>();
            fabric->open(env.at("cloth").get<std::string>());
        }
        for(int z=0;z<=rows;++z){
            float dist=z*step-overshoot;
            for(int x=0;x<=cols;++x){
                const float t=(x-cols/2)/float(cols/2);
                auto p=plus(scaled(along,dist),scaled(across,sx*64*t*(1+2*t*t)));
                int raw=sample(p[0],p[2]);
                water[x]=raw<=0 || raw>=15000;
                p[1]=std::max(0,raw-(raw>=15000?16000:0))*sy;
                front[x]=p;
                if(std::abs(x-cols/2)<(presentation || output?18:9)){
                    int cell=std::clamp(int(128*dist/length),0,128);
                    for(int j=std::max(0,cell-3);j<=std::min(128,cell+3);j++)
                        clearance[j]=std::max(clearance[j],p[1]);
                }
                if(!z || !x)continue;
                auto color=[&](Vec p0,Vec p1,Vec p2){
                    auto n=unit(outer(difference(p2,p0),difference(p1,p0)));
                    const float slope=1-std::abs(n[1]);
                    float light=.77f+.33f*prod(n,{.3f,.83f,-.45f})+.10f*std::cos(p0[0]*.0031f+p0[2]*.005f);
                    float height=p0[1]/(sy*6400);
                    Vec green=between({.23f,.44f,.25f},{.54f,.60f,.37f},std::min(1.f,height*2));
                    auto rock=between(green,{.47f,.44f,.40f},std::clamp(slope*4,0.f,1.f));
                    auto land=between(rock,{.93f,.95f,1},std::clamp((height-.59f)*3.f,0.f,1.f));
                    if(water[x] && water[x-1])land={.10f,.50f,.62f};
                    return scaled(land,light);
                };
                auto p0=back[x-1],p1=back[x],p2=front[x],p3=front[x-1];
                face(mesh,p0,p1,p2,color(p0,p1,p2));face(mesh,p0,p2,p3,color(p0,p2,p3));
                if((trees<maxTrees || falls<maxFalls) && x>32 && x<96 && dist>=-600 && dist<=length+600){
                    // Terrain-anchored vegetation. The cell seed is invariant to frame
                    // rate, the number of actors and the gameplay RNG.
                    auto random=[](unsigned seed){
                        seed^=seed>>16;seed*=0x7feb352dU;seed^=seed>>15;seed*=0x846ca68bU;
                        return float((seed^(seed>>16))&65535)/65536.f;
                    };
                    unsigned id=unsigned(x+z*257);
                    auto top=between(p0,p1,.5f),bottom=between(p3,p2,.5f);
                    if(falls<maxFalls && water[x-1] && water[x] && lastWater[x] &&
                       std::abs(top[1]-bottom[1])>3 && std::abs(top[1]-bottom[1])<250){
                        if(top[1]<bottom[1])std::swap(top,bottom);
                        auto axis=unit(difference(p1,p0));axis[1]=0;
                        for(int k=0;k<6;k++){
                            float width=sx*(.02f+.04f*random(id+k));
                            auto offset=scaled(axis,(k-2.5f)*sx*.105f);
                            auto a1=plus(plus(top,offset),{0,2.f,0}),b1=plus(plus(bottom,offset),{0,3.f,0});
                            auto b2=plus(b1,scaled(axis,width*1.8f)),a2=plus(a1,scaled(axis,width));
                            auto tint=between({.56f,.85f,.93f},{.99f,1.f,1.f},random(id+47+k));
                            face(mesh,a1,b1,b2,tint);face(mesh,a1,b2,a2,tint);
                            face(mesh,b1,b2,plus(b1,{0,width*3,0}),tint);
                        }
                        ++falls;
                    }
                    const float slope=std::abs(top[1]-bottom[1])/step+std::abs(p2[1]-p3[1])/sx;
                    const float density=std::clamp(.42f-.44f*slope-.00014f*p2[1],0.f,.42f);
                    if(trees<maxTrees && !water[x] && !water[x-1] && !lastWater[x] && !lastWater[x-1] &&
                       random(id)<density && random(unsigned(x/5+z/6*769))>.22f){
                        const float u=.14f+.72f*random(id*7),v=.18f+.64f*random(id*11);
                        const auto origin=u>v?plus(p0,plus(scaled(difference(p1,p0),u-v),scaled(difference(p2,p0),v))):
                            plus(p0,plus(scaled(difference(p3,p0),v-u),scaled(difference(p2,p0),u)));
                        const float ht=16+random(id*13)*40;
                        auto tree=[&](float a1,float b1,float c1){return plus(origin,scaled({a1,b1,c1},ht));};
                        const auto bark=Vec{.24f,.18f,.12f};
                        face(mesh,tree(-.043f,-.06f,0),tree(0,.75f,0),tree(.043f,-.06f,0),bark);
                        face(mesh,tree(0,-.06f,.043f),tree(0,.75f,0),tree(0,-.06f,-.043f),bark);
                        auto leaves=between({.06f,.22f,.17f},{.27f,.43f,.14f},random(id*31));
                        for(unsigned k=0;k<3;k++){
                            float width=.34f-k*.062f,y=.2f+k*.18f;
                            auto edge=[&](int i){
                                float angle=i*(2*std::numbers::pi_v<float>/5)+random(id+k)*5;
                                return tree(width*std::cos(angle),y+.06f*random(id*(1+i%5)),width*std::sin(angle));
                            };
                            for(int j=0;j<5;j++)face(mesh,edge(j+1),tree(0,y+.49f,0),edge(j),
                                    scaled(leaves,.7f+k*.13f+random(id+j)*.24f));
                        }
                        ++trees;
                    }
                }
            }
            back=front;lastWater=water;
        }
        if(fabric)h.trace<<"view/modal fabric=fp32 trees="<<trees<<" cascades="<<falls<<std::endl;
        upload(terrain,mesh);
        sky=overshoot*1.15f;
        h.trace<<"view/modal DEM "<<w<<"x"<<d<<" from="<<h.arena->description.world
               <<" to="<<map.locations.at(*map.pending).name<<" span="<<length<<std::endl;
    }
    void load(ChapterHost& h,const Spec& spec,SceneRenderer& terrain,RenderBackend& backend){
        if(!h.arena_source || !h.arena)throw std::runtime_error("scene assets unavailable");
        landscape(h,spec,terrain);
        std::vector<unsigned> slots{h.players.Leader()};
        const int blades=spec.at("blades").get<int>();
        for(unsigned i=0;i<4 && blades;i++)if(i!=slots[0] && h.players.Slots()[i].inventory_enabled)slots.push_back(i);
        people.resize(slots.size());
        std::vector<Spec> equipment(slots.size());
        for(unsigned i=0;i<slots.size();i++){
            unsigned s=slots[i];people[i].build(h,backend,spec,s);people[i].drape.model=fabric.get();
            for(auto& slot:this->slots)if(compatible(h.players.Slots()[s],slot))people[i].slots.push_back(&slot);
            for(auto& pose:poses)if(compatible(h.players.Slots()[s],pose))people[i].poses.push_back(&pose);
            if(!people[i].slots.empty() || !people[i].poses.empty())
                h.trace<<"view/modal assembly slot="<<s<<" parts="<<people[i].slots.size()<<" poses="<<people[i].poses.size()<<std::endl;
            if(h.player_equipment)for(auto id:h.players.Slots().at(s).equipment)if(id)
                for(auto& item:h.player_equipment->Instances())if(item.sequence==id){
                    const auto key=std::to_string(item.definition);
                    if(spec.at("equipment").contains(key))equipment[i]=spec.at("equipment").at(key);
                }
        }
        if(output){
            int first=0;
            for(auto& group:output->groups){
                Mount m;m.first=first;m.count=group.count;m.offset=group.offset;m.owner=group.owner;
                if(m.owner>=0 && equipment.at(m.owner).is_null())throw std::runtime_error("missing carrier equipment");
                mounts.push_back(std::move(m));
                first+=group.count;
            }
            if(unsigned(first)!=people.size())throw std::runtime_error("incomplete carrier group");
        }else{
        const int groups=std::clamp(blades,1,int(slots.size()));
        mounts.resize(groups);
        int spare=int(people.size())-groups,first=0;
        auto requests=spec.at("seats").get<std::array<int,3>>();
        for(int i=0;i<groups && i<3;i++){
            int n=std::clamp(requests[i]-1,0,spare);
            mounts[i].count+=n;spare-=n;
        }
        while(spare)for(int i=0;i<groups && spare;i++)
            if(i==groups-1 || !requests[i]){++mounts[i].count;--spare;}
        for(int i=0;i<groups;i++){
            auto& m=mounts[i];m.first=first;
            m.offset=scaled(spec.at("offsets").at(groups-1).at(i).get<Vec>(),40);
            for(int j=0;j<m.count;j++,first++)
                if(!equipment[first].is_null() && m.owner<0)m.owner=first;
        }
        }
        bool used[4]{};
        for(auto& m:mounts)if(m.owner>=0)used[m.owner]=true;
        for(auto& m:mounts){
            if(presentation){
                m.length=75;
                for(auto& tri:presentation->mesh)
                    m.length=std::max(m.length,2.f*std::max({std::abs(tri.a[2]),std::abs(tri.b[2]),std::abs(tri.c[2])}));
                h.trace<<"view/modal carrier=mesh triangles="<<presentation->mesh.size()<<" seats="<<m.count<<std::endl;
                continue;
            }
            if(!output && m.owner<0)for(int i=0;i<int(people.size());i++)if(!equipment[i].is_null()){
                m.owner=i;if(!used[i]){used[i]=true;break;}
            }
            auto [model,variant]=(m.owner<0?spec.at("fallback"):equipment[m.owner]).get<std::array<std::string,2>>();
            auto actor=h.arena_source->ReadOriginalActorResource("gamedata\\PALWeapon\\"+model+"\\",model,variant,true);
            std::vector<Vertex> vertices;
            SampleActorVertices(actor,-1,0,vertices);
            Vec lo{1e7f,1e7f,1e7f},hi{-1e7f,-1e7f,-1e7f};
            for(auto& v:vertices)for(int k=0;k<3;++k){
                lo[k]=std::min(lo[k],v.position[k]);hi[k]=std::max(hi[k],v.position[k]);
            }
            const float source=hi[1]-lo[1];
            if(source<4)throw std::runtime_error("invalid carrier dimensions");
            m.length=std::max(source*1.24f,74.4f+(m.count-1)*36.4f/.55f);
            float width=std::clamp(m.length/source,1.45f,2.2f);
            m.local={width,0,0,0,0,0,m.length/source,0,0,-1,0,0,
                     -width*(lo[0]+hi[0])*.5f,(lo[2]+hi[2])*.5f,(-lo[1]/source-.6f)*m.length,1};
            m.blade=backend.createActor();
            if(!m.blade)throw std::runtime_error("carrier renderer unavailable");
            m.blade->Build(actor);
            h.trace<<"view/modal carrier="<<model<<" variant="<<variant<<" seats="<<m.count<<std::endl;
        }
        wakes=backend.createScene();
        if(!wakes)throw std::runtime_error("trail renderer unavailable");
        rate=spec.at("rate").get<float>()*.01f;
        wind.start(spec.at("wind").get<float>()*.01f);
        travel.map=&h.world_map;
        travel.sampleElapsed=output.has_value();
        travelLease=&travel;
    }
    void update(float orbit,float lift,RenderCamera& cam){
        float t=travel.progress;
        float cruise=std::sin(t*std::numbers::pi_v<float>);
        travel.speed=output?output->speed:rate*(fast?3.8f:1.f)*(.14f+.30f*cruise);
        if(presentation)travel.speed*=presentation->speed;
        auto now=SDL_GetTicks();
        clock+=(lastTick?std::min(.1f,(now-lastTick)*.001f):.016f)*(fast?2.35f:1.f);
        lastTick=now;
        auto flightHeight=[&](float fraction){
            float k=std::clamp(fraction*128.f,0.f,128.f);
            int i=int(k);
            return std::lerp(clearance[i],clearance[std::min(128,i+1)],k-i);
        };
        auto pos=scaled(along,length*t);
        currentClearance=flightHeight(t);
        pos[1]=currentClearance;
        Vec attitude=output?output->attitude:Vec{};
        Vec framing=output?output->camera:Vec{};
        if(output){
            pos=plus(pos,scaled(across,output->path[0]));pos[1]+=output->path[1];
        }else pos[1]+=145.f+410.f*cruise;
        tangent=0;
        if(presentation){
            auto track=presentation->sample(t);
            pos=plus(pos,scaled(across,track[0]));
            pos[1]+=track[1];
            tangent=TrackHeading(*presentation,t,length);
            if(!presentation->attitude.empty()){
                attitude=ViewLayer::sample(presentation->attitude,t);
                framing=ViewLayer::sample(presentation->framing,t);
            }
        }
        Vec tripod{};
        if(output && output->roadside){
            auto& f=output->flyby;
            tripod=plus(scaled(along,length*.5f),scaled(across,f[0]));
            tripod[1]=flightHeight(.5f)+555.f;
            pos=plus(tripod,scaled(along,f[1]));
        }
        const float yaw=heading+tangent+attitude[1]*rad;
        const float roll=output || (presentation && !presentation->attitude.empty())?attitude[2]*rad:.13f*std::sin(t*11)*cruise;
        const float speed=output?output->intensity:(fast?1.f:.35f+.5f*cruise);
        wind.level.store(wind.volume*(output?output->wind:speed*(.68f+.32f*speed)));
        wind.bank.store(output?output->pan:std::clamp(roll/.13f,-1.f,1.f));
        auto basis=InstanceMatrix(pos,yaw/rad);
        if(output || tangent!=0 || attitude!=Vec{})
            basis=MultiplyActorMatrices(basis,InstanceMatrix(Vec{},Vec{attitude[0],0,attitude[2]}));
        auto orientation=basis;
        auto local=[&](Vec p){return transformPoint(orientation,p);};
        auto place=[&](Vec p){auto m=orientation;auto w=local(p);for(int k=0;k<3;k++)m[12+k]=w[k];return m;};
        Scene streak;
        int group=0;
        for(auto& m:mounts){
            Vec offset=m.offset;
            if(output && !output->carriers.empty()){
                if(output->carriers.size()!=mounts.size())throw std::runtime_error("changed group count");
                const auto& c=output->carriers.at(group);
                offset=c.offset;
                orientation=MultiplyActorMatrices(basis,InstanceMatrix(Vec{},c.angles));
                // Rotate about the carrier centre, never the formation origin.
                auto anchor=transformPoint(basis,offset),moved=transformPoint(orientation,offset);
                for(int k=0;k<3;k++)orientation[12+k]+=anchor[k]-moved[k];
            }
            offset[1]+=1.04f*std::sin(clock*2.1f+group++*1.8f);
            if(presentation){
                auto placed=[&](Vec v){return local(plus(offset,v));};
                for(auto& tri:presentation->mesh)
                    face(streak,placed(tri.a),placed(tri.b),placed(tri.c),tri.color);
            }else m.blade->SetInstanceMatrix(MultiplyActorMatrices(place(offset),m.local));
            for(int seat=0;seat<m.count;seat++){
                Vec p=offset;p[2]+=((m.count-1)*.5f-seat)*36.4f;
                auto& rider=people[m.first+seat];
                p[1]+=1.5f-rider.sole;
                const auto placement=place(p);
                rider.fly(clock,speed,roll,seat,placement,output?&output->poses.at(m.first+seat):nullptr);
                for(auto* slot:rider.slots)
                    appendSlot(streak,*slot,MultiplyActorMatrices(placement,rider.pose.at(slot->frame)),clock);
            }
            for(int side:{-1,1})for(int i=0;i<22;i++){
                auto point=[&](int j,int edge){
                    float u=j/22.f;
                    return local(plus(offset,{side*(2.f+7.f*u+edge*2*(1-u))+2.f*u*std::sin(clock*4+7*u),
                            -3.f*u,-.56f*m.length-u*(96+130*speed)}));
                };
                const Vec tint{.52f,.96f,1.f};
                face(streak,point(i,0),point(i,1),point(i+1,1),tint);
                face(streak,point(i,0),point(i+1,1),point(i+1,0),tint);
                for(unsigned j=0;j<6;j++)streak.vertices[streak.vertices.size()-1-j].color[3]=.75f*(1-i/22.f);
            }
        }
        upload(*wakes,streak);
        const bool scripted=framing[0]>0;
        const float angle=yaw+orbit+(scripted?framing[2]*rad:.67f*cruise*std::sin(6.28f*t));
        float distance=161.f+30.f*mounts.size()+25.f*speed;
        float rise=std::clamp(lift+32.f*cruise,12.f,380.f);
        if(scripted){distance=framing[0];rise=std::clamp(framing[1]+lift-108.f,8.f,1000.f);}
        float tilt=std::atan2(rise-(output?output->aim:35.f),distance);
        const float s=std::sin(angle),c=std::cos(angle);
        cam.eye=plus(pos,{-s*distance,rise,-c*distance});
        cam.at={s*std::cos(tilt),-std::sin(tilt),c*std::cos(tilt)};
        cam.up={s*std::sin(tilt),std::cos(tilt),c*std::sin(tilt)};
        cam.right={c,0,-s};cam.farPlane=sky*1.8f;
        cam.viewWindow={.73f,.5475f};
        if(output)cam.viewWindow[0]=std::tan(output->fov*.5f*rad);
        if(output && output->roadside){
            auto& f=output->flyby;
            cam.eye=plus(tripod,scaled(across,f[2]));cam.eye[1]+=f[3];
            auto target=plus(tripod,scaled(along,f[4]));target[1]+=output->aim;
            cam.at=unit(difference(target,cam.eye));cam.right=unit({cam.at[2],0,-cam.at[0]});
            cam.up=outer(cam.at,cam.right);
        }
    }
    void submit(){
        SceneRenderQueue queue;
        ActorRenderOptions options;options.alpha_queue=&queue;
        for(auto& p:people)p.renderer->Render({},options);
        for(auto& m:mounts)if(m.blade)m.blade->Render({},options);
        queue.Flush();
        wakes->Render();
    }
};
