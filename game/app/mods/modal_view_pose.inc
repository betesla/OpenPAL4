// Included inside modal_view.cpp's private namespace. All indices, chain
// directions and gait parameters come from the signed carrier rig.
Vec plus(Vec a,Vec b){for(unsigned i=0;i<3;i++)a[i]+=b[i];return a;}
Vec scaled(Vec a,float f){for(auto& n:a)n*=f;return a;}
Vec difference(Vec a,Vec b){return plus(a,scaled(b,-1));}
Vec center(const Matrix& m){return {m[12],m[13],m[14]};}
float prod(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
float norm(Vec a){return std::sqrt(prod(a,a));}
Vec unit(Vec a){return scaled(a,1.f/std::max(.00001f,norm(a)));}
Vec outer(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
Vec between(Vec a,Vec b,float t){return plus(scaled(a,1-t),scaled(b,t));}
struct Passenger {
    DrapeState drape;
    const Actor* actor{};
    std::unique_ptr<ActorRenderer> renderer;
    std::vector<Matrix> rest,pose;
    Spec rig,style;
    unsigned slot{};
    float sole{};
    void build(ChapterHost& h,RenderBackend& backend,const Spec& spec,unsigned index){
        slot=index;
        const auto& player=h.players.Slots().at(index);
        actor=player.actor.get();
        if(!actor)throw std::runtime_error("missing passenger");
        const auto& model=player.role.Text("RA_MODEL");
        rig=spec.at("rigs").at(model);
        style=spec.at("styles").at(slot);
        if(actor->frames.size()!=rig.at(0).get<unsigned>())throw std::runtime_error("incompatible passenger rig "+model);
        const std::string clip=spec.at("clip").get<std::string>();
        auto it=std::find_if(actor->clips.begin(),actor->clips.end(),[&](const auto& c){
            return SDL_strcasecmp(c.name.c_str(),clip.c_str())==0;
        });
        if(it==actor->clips.end())throw std::runtime_error("missing posture "+clip+" for "+model);
        auto loaded=actor->clip_loader?actor->clip_loader(it->name):nullptr;
        std::vector<Vertex> skin;
        SampleActorClipVertices(*actor,loaded?loaded.get():&*it,0,skin,AnimationTimeMode::clamp,&rest);
        sole=skin.at(0).position[1];
        for(auto& vertex:skin)sole=std::min(sole,vertex.position[1]);
        renderer=backend.createActor();
        if(!renderer)throw std::runtime_error("passenger renderer unavailable");
        renderer->Build(*actor);
        h.trace<<"view/modal costume="<<model<<" clip="<<clip<<" frames="<<rest.size()<<" seatSlot="<<slot<<std::endl;
    }
    Vec point(int i)const{return center(pose.at(i));}
    void rotate(int root,Matrix m){
        auto r=point(root);
        for(int i=0;i<3;i++)m[12+i]=r[i]-m[i]*r[0]-m[4+i]*r[1]-m[8+i]*r[2];
        for(int i=root;i<int(pose.size());++i){
            int p=i;
            while(p>root)p=actor->frames.at(p).parent;
            if(p==root)pose[i]=MultiplyActorMatrices(m,pose[i]);
        }
    }
    void aim(int root,int tip,Vec target){
        const auto a=unit(difference(point(tip),point(root))),b=unit(target);
        auto axis=outer(a,b);
        const auto s=norm(axis),c=std::clamp(prod(a,b),-1.f,1.f);
        if(s<.00001f)return;
        const auto [x,y,z]=unit(axis);
        float v=1-c;
        rotate(root,{c+x*x*v,x*y*v+z*s,x*z*v-y*s,0,
                     x*y*v-z*s,c+y*y*v,y*z*v+x*s,0,
                     x*z*v+y*s,y*z*v-x*s,c+z*z*v,0,0,0,0,1});
    }
    void leg(const Spec& chain,float side,float stride,float sink){
        auto [hip,knee,foot]=chain.get<std::array<int,3>>();
        auto a=point(hip),b=point(knee),c=point(foot);
        Vec target{side*1.35f,c[1]+sink,stride*side-1.5f};
        float upper=norm(difference(b,a)),lower=norm(difference(c,b)),d=std::max(.01f,norm(difference(target,a)));
        float along=(upper*upper-lower*lower+d*d)/(2*d);
        auto axis=unit(difference(target,a));
        Vec pole{side*.24f,0,1};
        pole=unit(difference(pole,scaled(axis,prod(axis,pole))));
        auto flat=pose.at(foot);
        aim(hip,knee,plus(scaled(axis,along),scaled(pole,std::sqrt(std::max(0.f,upper*upper-along*along)))));
        aim(knee,foot,difference(target,point(knee)));
        Matrix inv{};
        for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++)inv[i*4+j]=pose[foot][j*4+i];
        inv[15]=1;
        rotate(foot,MultiplyActorMatrices(flat,inv));
    }
    std::vector<const ViewLayer*> poses,slots;
    void fly(float time,float speed,float bank,int seat,Matrix placement,const TravelOutput::Rider* directed){
        pose=rest;
        const float phase=directed?directed->phase:time*style[5].get<float>()+float(slot)*1.3f+seat*.6f;
        const float breath=std::sin(phase),turn=directed?directed->sway:std::clamp(bank/.4f,-1.f,1.f);
        const float sink=directed?directed->sink:style[1].get<float>()*(.84f+.36f*speed)+.18f*breath+.35f*std::abs(turn);
        auto origin=point(rig[1].get<int>());
        for(auto& m:pose){
            m[12]-=origin[0]-turn*1.2f;m[13]-=sink;m[14]-=origin[2]+speed*1.6f;
        }
        for(int i=0;i<2;++i)leg(rig[4][i],i?-1.f:1.f,style[0].get<float>(),sink);
        const float lean=directed?directed->lean:style[2].get<float>()*(.45f+.62f*speed)+.018f*breath;
        const float twist=directed?directed->twist:style[3].get<float>()+.033f*std::sin(phase*.7f);
        auto euler=[&](int root,float x,float y,float z){
            rotate(root,InstanceMatrix(Vec{},Vec{x/rad,y/rad,z/rad}));
        };
        euler(rig[2].get<int>(),lean,twist,-.075f*turn);
        euler(rig[3].get<int>(),-.81f*lean,-.85f*twist+.29f*turn,.15f*turn);
        for(int i=0;i<2;i++){
            const float side=i?-1.f:1.f,lift=side*turn*style[4].get<float>()+.047f*std::sin(phase+i);
            auto [shoulder,elbow,wrist]=rig[5][i].get<std::array<int,3>>();
            Vec upper=style[6+i][0].get<Vec>(),lower=style[6+i][1].get<Vec>();
            if(seat){
                upper=between(upper,{side*.59f,-.78f,-.15f},.56f);
                lower=between(lower,{side*.63f,-.41f,.60f},.57f);
            }
            aim(shoulder,elbow,plus(upper,{0,lift,-.16f*speed}));
            const auto reach=plus(lower,{0,lift*1.3f,-.12f*speed});
            aim(elbow,wrist,reach);
            if(directed?directed->wrist==i:((slot==0 && i==1) || (slot==3 && i==0)))
                aim(wrist,rig[7][i].get<int>(),plus(reach,{0,-.12f,.10f}));
        }
        if(rig.size()>8)for(auto& chain:rig[8]){
            auto [root,tip]=chain.get<std::array<int,2>>();
            const auto down=unit(difference(center(rest.at(tip)),center(rest.at(root))));
            const auto held=unit(difference(point(tip),point(root)));
            aim(root,tip,plus(between(down,held,.3f),{-.13f*turn,0,-.08f-speed*(.4f+.07f*std::sin(phase*1.8f+root*.45f))}));
        }
        drape.update(time,speed,turn,phase,unsigned(rig[6].size()));
        unsigned strand=0;
        for(auto& node:rig[6]){
            int root=node.get<int>();
            bool fitted=rig.size()>9 && std::find(rig[9].begin(),rig[9].end(),node)!=rig[9].end();
            float wave=std::sin(phase*2.35f+root*.73f);
            const auto& d=drape.offset[strand++%DrapeState::limit];
            euler(root,(.055f+speed*(.29f+.061f*wave)-d[2]*8.f)*(fitted?.36f:1.f),d[1]*3,-.1f*turn+.029f*wave+d[0]*7);
        }
        for(auto* layer:poses){
            auto angles=layer->sample(std::fmod(time,layer->seconds)/layer->seconds);
            rotate(layer->frame,InstanceMatrix(Vec{},angles));
        }
        renderer->SetFrames(pose);
        renderer->SetInstanceMatrix(placement);
    }
};
