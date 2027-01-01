// Per-battle perspective. The combat provider, geometry pass, UI contact
// tests and effect projection all read the same applied camera. No simulation
// position or actor visibility flag is edited.
struct BattleLens {
    Spec policy;
    CombatViewLease loan;
    Anchor focus;
    std::uint32_t last{},requested{};
    Vec anchor{};
    bool cycle{},failed{};
    ViewBattleFrame previous;
    Spec hurt=Spec::array(),heads=Spec::object();
    std::uint32_t loggedActing{},loggedTarget{},loggedAim{},loggedViewer{};
    std::string_view loggedMode{},loggedStage{};
    // Camera service input: a sealed value copy from the last completed
    // render sample. The director never calls into combat or a mesh callback.
    void publish(Spec& snap) const {
        const auto& f=previous;
        auto token=[](std::uint32_t id){return id ? Spec(id) : Spec(nullptr);};
        snap["combatTarget"]=token(f.target);
        auto& c=snap["combat"];
        c={{"schema",1},{"valid",f.valid},{"encounter",f.encounter},{"mode",f.mode},
           {"kind",f.kind},{"stage",f.stage},{"command",token(f.command)},
           {"selecting",token(f.selecting)},{"selected",token(f.selected)},
           {"wounded",f.wounded},{"heads",heads},{"roles",Spec::object()},{"partyOrder",f.partyOrder},
           {"enemyHp",Spec::object()},{"manual",manual && SDL_GetTicks()-manualAt<1300u}};
        for(auto [id,value]:f.enemyHp)c["enemyHp"][std::to_string(id)]=value;
        for(auto [id,value]:f.roles)c["roles"][std::to_string(id)]=value;
    }
    Uint32 glanceAt{},manualAt{};
    bool glancing{},manual{};
    float yawOffset{},pitchOffset{};
    Vec glanceTarget{};
    void pan(float x,float y){
        yawOffset=std::clamp((manual?yawOffset:0.f)-x*rad,-120*rad,120*rad);
        pitchOffset=std::clamp((manual?pitchOffset:0.f)+y*rad,-55*rad,55*rad);
        manualAt=SDL_GetTicks();manual=true;glancing=false;
    }
    void stop(){
        if(combatViewLease==&loan)combatViewLease=nullptr;
        loan.owner=nullptr;loan.actor=0;loan.mask.clear();loan.prepare={};
        last=requested=0;focus={};failed=cycle=false;
        previous={};manual=glancing=false;
        heads=Spec::object();loggedActing=loggedTarget=loggedAim=loggedViewer=0;loggedMode={};loggedStage={};
        hurt=Spec::array();
        policy=nullptr;
    }
    ~BattleLens(){stop();}
    void update(ChapterHost& h,const Spec& spec,std::span<const CombatBoundModelView> views,float aspect){
        actors::combat(h,views);
        const CombatBoundModelView* selected=nullptr;
        std::vector<const CombatBoundModelView*> party;
        std::vector<Vec> opponents;
        ViewBattleFrame frame;
        if(battleViewReader){
            frame=battleViewReader->read();
            if(!frame.valid || frame.partyHp.empty()){
                previous={};heads=Spec::object();hurt=Spec::array();return;
            }
            if(previous.encounter!=frame.encounter){
                previous={};if(policy.is_object())policy=Spec{{"yield",true}};
                last=requested=0;manual=glancing=false;focus={};
            }
        }
        std::uint32_t wounded{};
        for(auto& v:views){
            const auto model=v.playback.ModelName();
            bool ally=false;
            for(auto& member:h.players.Slots()){
                auto& name=member.role.Text("RA_MODEL");
                if(!name.empty() && model.starts_with(name)){ally=true;break;}
            }
            if(battleViewReader)ally=frame.partyHp.contains(v.parent);
            if(ally){
                if(frame.partyHp.contains(v.parent)){
                    auto hp=frame.partyHp.at(v.parent);
                    if(hp<=0)continue;
                    if(!wounded && v.parent!=last && previous.partyHp.contains(v.parent) &&
                       hp<previous.partyHp.at(v.parent))wounded=v.parent;
                }
                party.push_back(&v);
            }
            else if(!battleViewReader || (frame.enemyHp.contains(v.parent) &&
                                         frame.enemyHp.at(v.parent)>0))
                opponents.push_back(v.position);
        }
        hurt=Spec::array();
        for(auto [id,hp]:frame.partyHp)if(previous.partyHp.contains(id) && hp<previous.partyHp.at(id))
            hurt.push_back({{"slot",id},{"before",previous.partyHp.at(id)},{"after",hp}});
        heads=Spec::object();
        // Sample named head joints only when a wounded task is live. The
        // package decides whether to glance and retains the onset direction.
        if(!frame.wounded.empty())for(auto* member:party){
            try {
                auto bone=joint(member->actor,1001);
                if(!bone)continue;
                std::vector<Matrix> pose;
                member->playback.SampleFrames(pose);
                if(*bone<pose.size()){
                    const auto point=center(MultiplyActorMatrices(member->instance_transform,pose[*bone]));
                    if(std::isfinite(point[0]) && std::isfinite(point[1]) && std::isfinite(point[2]))
                        heads[std::to_string(member->parent)]=point;
                }
            } catch(const std::exception&) { /* Optional aim joint unavailable. */ }
        }
        if(party.empty() || opponents.empty()){previous=frame;return;}
        if(frame.acting && frame.acting!=previous.acting && frame.acting!=wounded)requested=0;
        if(frame.valid && (loggedActing!=frame.acting || loggedTarget!=frame.target ||
           loggedMode!=frame.mode || loggedStage!=frame.stage || previous.wounded!=frame.wounded)){
            h.trace<<"camera.combat frame="<<frame.encounter<<" phase="<<frame.phase
                   <<" mode="<<frame.mode<<" kind="<<frame.kind<<" stage="<<frame.stage
                   <<" source="<<frame.acting<<" target="<<frame.target
                   <<" command="<<frame.command<<" selected="<<frame.selected
                   <<" wounded="<<Spec(frame.wounded).dump()<<std::endl;
            loggedMode=frame.mode;loggedStage=frame.stage;
            loggedActing=frame.acting;loggedTarget=frame.target;
        }
        previous=frame;
        if(cycle){
            auto found=std::find_if(party.begin(),party.end(),[&](auto* v){return v->parent==last;});
            requested=(found==party.end() || ++found==party.end()?party.front():*found)->parent;
            cycle=false;
        }
        // Retain the last friendly observer during enemy turns. Among allies
        // an advancing combatant takes priority when moving into melee range.
        auto nearest=[&](Vec p){
            return *std::min_element(opponents.begin(),opponents.end(),[&](Vec a,Vec b){
                return norm(difference(a,p))<norm(difference(b,p));
            });
        };
        float best=1.e12f;
        for(auto* v:party){
            float distance=norm(difference(v->position,nearest(v->position)));
            if(v->parent==last)distance*=.76f;
            if(!last && v->playback.ModelName().starts_with(h.players.Slots()[h.players.Leader()].role.Text("RA_MODEL")))distance*=.3f;
            if(v->parent==requested)distance=0;
            else if(requested)distance+=100000.f;
            else if(v->parent==frame.acting && !wounded)distance=0;
            else if(v->parent==last && (wounded || !frame.partyHp.contains(frame.acting)) && battleViewReader)distance=0;
            if(distance<best){selected=v;best=distance;}
        }
        if(policy.is_object()){
            if(policy.value("yield",false))return;
            const auto chosen=policy.value("slot",0u);
            if(chosen)selected=nullptr;
            for(auto* v:party)if(v->parent==chosen){selected=v;break;}
        }
        if(!selected)return;
        auto& hero=*selected;
        bool changed=last!=hero.parent || focus.actor!=&hero.actor;
        if(changed){
            glancing=manual=false;
            focus={};focus.bind(hero.actor,spec);
            loan.mask.clear();
            for(auto& draw:hero.actor.mesh.draws)
                loan.mask.push_back({true,{draw.color[0],draw.color[1],draw.color[2],draw.color[3]}});
            for(auto i:focus.hidden)loan.mask.at(i).visible=false;
            h.trace<<"view/observer combat actor="<<hero.parent<<" model="<<hero.playback.ModelName()
                   <<" bone="<<focus.bone<<" masked="<<focus.hidden.size()<<std::endl;
            last=hero.parent;
        }
        std::vector<Matrix> frames;
        hero.playback.SampleFrames(frames);
        auto head=center(MultiplyActorMatrices(hero.instance_transform,frames.at(focus.bone)));
        auto local=difference(head,hero.position);
        if(changed)anchor=local;
        Vec delta=difference(local,anchor);
        if(norm(delta)>1.5f)anchor=difference(local,scaled(unit(delta),1.5f));
        head=plus(hero.position,anchor);
        auto foe=nearest(hero.position);
        foe[1]+=std::clamp(anchor[1]*.68f,18.f,90.f);
        if(policy.contains("target"))foe=checkedVec(policy.at("target"),1000000);
        std::uint32_t tracked{};
        if(policy.contains("aimSlot")){
            if(!policy.at("aimSlot").is_number_unsigned())return;
            const auto id=policy.at("aimSlot").get<std::uint64_t>();
            const auto lift=bounded(policy.at("aimHeight"),-1024.f,1024.f);
            if(!id || id>0xffffffffu || id==hero.parent)return;
            bool found=false;
            for(const auto& v:views)if(v.parent==id){
                if(battleViewReader){
                    const auto& hp=frame.partyHp.contains(v.parent)?frame.partyHp:frame.enemyHp;
                    if(!hp.contains(v.parent) || hp.at(v.parent)<=0)return;
                }
                foe=v.position;foe[1]+=lift;tracked=v.parent;found=true;break;
            }
            if(!found)return; // selected actor retired after the director sample
        }
        Vec forward=unit(difference(foe,head));
        if(std::hypot(forward[0],forward[2])<.01f)return;
        const auto now=SDL_GetTicks();
        if(!policy.is_object() && wounded && !glancing && !manual)for(auto* v:party)if(v->parent==wounded){
            auto delta=difference(plus(v->position,{0,anchor[1]*.86f,0}),head);
            float flat=std::hypot(delta[0],delta[2]);
            if(flat>=22 && flat<=1000 &&
               std::abs(std::remainder(std::atan2(delta[0],delta[2])-std::atan2(forward[0],forward[2]),360*rad))<=120*rad){
                glanceTarget=unit(delta);glancing=true;glanceAt=now;
            }
        }
        if(glancing){
            const auto elapsed=now-glanceAt;
            if(elapsed>=1050)glancing=false;
            else if(elapsed<780){
                float weight=std::min({1.f,elapsed/215.f,(780-elapsed)/305.f});
                forward=unit(between(forward,glanceTarget,weight*weight*(3-2*weight)));
            }
        }
        if(manual){
            auto elapsed=now-manualAt;
            if(elapsed>=1600)manual=false;
            else{
                float weight=std::min(1.f,(1600-elapsed)/300.f);
                float y=std::atan2(forward[0],forward[2])+yawOffset*weight;
                float p=std::clamp(std::asin(std::clamp(forward[1],-1.f,1.f))+pitchOffset*weight,-80*rad,80*rad);
                forward={std::sin(y)*std::cos(p),std::sin(p),std::cos(y)*std::cos(p)};
            }
        }
        Vec left=unit(outer({0,1,0},forward));
        Vec ahead=outer(left,{0,1,0});
        auto offset=spec.at("offset").get<Vec>();
        auto& c=loan.camera;
        c.eye=plus(head,plus(scaled(ahead,offset[2]),{0,offset[1],0}));
        c.at=forward;c.right=left;c.up=outer(forward,left);
        c.viewWindow[0]=std::tan(spec.at("fov").get<float>()*.5f*rad);
        c.viewWindow[1]=c.viewWindow[0]/aspect;c.nearPlane=1;c.farPlane=44700;
        loan.matrix=projection(c);loan.actor=hero.parent;
        if(policy.is_object() && frame.valid &&
           (loggedAim!=tracked || loggedViewer!=loan.actor)){
            h.trace<<"camera.combat.lens encounter="<<frame.encounter
                   <<" observer="<<loan.actor<<" tracking="<<tracked
                   <<" source="<<frame.acting<<" target="<<frame.target<<std::endl;
            loggedAim=tracked;loggedViewer=loan.actor;
        }
        live::view="view/observer";
    }
    void begin(ChapterHost& h,const Spec& spec){
        loan.prepare=[this,&h,&spec](std::span<const CombatBoundModelView> views,float aspect){
            if(failed)return;
            try{update(h,spec,views,aspect);}
            catch(const std::exception& e){failed=true;h.trace<<"view/observer combat fallback "<<e.what()<<std::endl;}
        };
        combatViewLease=&loan;
    }
};
