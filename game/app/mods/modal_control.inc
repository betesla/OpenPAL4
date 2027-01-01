// One selected package supplies a pure policy. Native code owns the flight
// proxy, path, map generation, physical inputs and all placement authority.
struct ScenePilot {
    Spec carrier;
    ViewProgram program;
    bool allowed{},supportsFlight{},pointer{},idle{},held{},pressed{},released{},right{},blurred{},failed{};
    unsigned context{},slot{};
    float u{},v{},dx{},dy{},stuck{};
    std::string action;
    std::optional<SDL_FingerID> finger;
    std::optional<SDL_FingerID> touchButton;
    std::set<std::string> buttons;
    std::map<int,std::string> keys;
    std::string touchAction;
    std::optional<RenderCamera> presented;
    std::unique_ptr<LocalFlight> air;
    const Actor* actor{};
    std::vector<Vec> route;
    Spec query=nullptr;
    std::optional<Vec> destination;
    std::size_t next{};
    bool navigating()const{return next<route.size();}
    void stop(ChapterHost& h,const char* reason){
        if(air || navigating())h.trace<<"scene/control release reason="<<reason<<std::endl;
        route.clear();next=0;stuck=0;air.reset();query=nullptr;destination.reset();
        held=pressed=released=right=false;action.clear();buttons.clear();keys.clear();
        finger.reset();touchButton.reset();dx=dy=0;
        allowed=false;presented.reset();actor=nullptr;program.state=nullptr;
    }
    void load(ChapterHost& h){
        stop(h,"generation");program={};failed=idle=false;
        try{
            if(auto f=GetContent("control/scene")){
                auto config=ReadSceneControl(f->text);
                program.bind(*f,config,"scene.control");
                carrier=nullptr;
                if(config.contains("carrier")){
                    carrier=config.at("carrier");
                    const auto settings=Spec::parse(DevRequest(R"({"op":"status"})")).at("lock").at("settings");
                    const auto values=settings.value(f->package,Spec::object());
                    for(auto& row:program.bindings)if(row.contains("setting")){
                        auto name=values.value(row.at("setting").get<std::string>(),std::string());
                        if(name.starts_with("Shift+")){name.erase(0,6);row["shift"]=true;}
                        if(!name.empty() && name.size()<=48)row["key"]=name;
                    }
                }
                supportsFlight=config.at("flight").get<bool>();
                pointer=config.at("pointer").get<bool>();
                h.trace<<"scene/control provider="<<program.package<<std::endl;
            }
        }catch(const std::exception& e){program={};h.trace<<"scene/control disabled "<<e.what()<<std::endl;}
    }
    bool ready(ChapterHost& h)const{
        return !blurred && canObserve(h) && h.scene_collision && h.game_movement && h.game_placement &&
               h.free_movement && h.game_movement->ActiveChild()==0 && h.controller.State().actor==h.players.Leader() &&
               h.players.Slots().at(h.players.Leader()).actor && (!h.chapter_jump || !h.chapter_jump->InFlight()) &&
               (!h.player_walks || !h.player_walks->Active());
    }
    void gate(ChapterHost& h,bool available){
        if(!program || failed)return;
        if(allowed && (!available || !ready(h) || h.context_generation!=context || slot!=h.players.Leader() ||
           h.players.Slots().at(slot).actor.get()!=actor ||
           (air && norm(difference(h.players.Slots().at(slot).position,air->origin))>1)))
            stop(h,"preempt");
    }
    void passive(const SDL_Event& e,ChapterHost& h){
        if(!program)return;
        if(e.type==SDL_APP_WILLENTERBACKGROUND || (e.type==SDL_WINDOWEVENT &&
           (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST || e.window.event==SDL_WINDOWEVENT_MINIMIZED))){
            blurred=true;stop(h,"focus");return;
        }
        if(e.type==SDL_APP_DIDENTERFOREGROUND || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED))
            blurred=false;
        if(e.type==SDL_KEYUP){
            if(auto it=keys.find(e.key.keysym.sym);it!=keys.end()){buttons.erase(it->second);keys.erase(it);}
        }
        if(e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_RIGHT)right=false;
        if(e.type==SDL_FINGERUP && touchButton==e.tfinger.fingerId){
            buttons.erase(touchAction);touchButton.reset();
        }
        if(held && ((e.type==SDL_FINGERUP && finger==e.tfinger.fingerId) ||
           (e.type==SDL_MOUSEBUTTONUP && !finger && e.button.button==SDL_BUTTON_LEFT))){
            held=false;released=true;finger.reset();
        }
    }
    bool input(const SDL_Event& e,ChapterHost& h,SDL_Window* window){
        if(!program || !allowed || failed || !window)return false;
        if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_RIGHT){right=true;return false;}
        int width{},height{};
        SDL_GetWindowSize(window,&width,&height);
        if(width<=0 || height<=0)return false;
        if(e.type==SDL_KEYDOWN && !(e.key.keysym.mod&(KMOD_CTRL|KMOD_ALT|KMOD_GUI))){
            if(e.key.repeat)return keys.contains(e.key.keysym.sym);
            const bool shift=(e.key.keysym.mod&KMOD_SHIFT)!=0;
            for(auto& b:program.bindings)if(b.contains("key") && (!b.value("air",false) || air) && b.value("shift",false)==shift &&
               e.key.keysym.sym!=SDLK_UNKNOWN && e.key.keysym.sym==SDL_GetKeyFromName(b.at("key").get_ref<const std::string&>().c_str())){
                action=b.at("id").get<std::string>();buttons.insert(action);keys[e.key.keysym.sym]=action;
                return true;
            }
        }
        const bool touch=e.type==SDL_FINGERDOWN;
        const bool click=e.type==SDL_MOUSEBUTTONDOWN && e.button.which!=SDL_TOUCH_MOUSEID && e.button.button==SDL_BUTTON_LEFT;
        if(touch || click){
            const auto mapped=actors::action(e,program.bindings,width,height);
            if(!mapped.empty()){
                if(!air)for(auto& b:program.bindings)if(b.at("id")==mapped && b.value("air",false))return false;
                if(touch){
                    if(touchButton)return false;
                    touchButton=e.tfinger.fingerId;touchAction=mapped;buttons.insert(mapped);
                }
                action=mapped;
                return true;
            }
            if((!pointer && !(air && !carrier.is_null() && touch && e.tfinger.x>.31f && e.tfinger.x<.81f)) || held || right || (click && SDL_GetRelativeMouseMode()))return false;
            if(touch)finger=e.tfinger.fingerId;
            held=pressed=true;
            u=touch?e.tfinger.x:float(e.button.x)/width;
            v=touch?e.tfinger.y:float(e.button.y)/height;
            return true;
        }
        if(held && ((e.type==SDL_FINGERMOTION && finger==e.tfinger.fingerId) ||
           (e.type==SDL_MOUSEMOTION && !finger && e.motion.which!=SDL_TOUCH_MOUSEID))){
            const bool mobile=e.type==SDL_FINGERMOTION;
            float x=mobile?e.tfinger.x:float(e.motion.x)/width,y=mobile?e.tfinger.y:float(e.motion.y)/height;
            dx+=x-u;dy+=y-v;u=x;v=y;return true;
        }
        return false;
    }
    void drawLabels(DrawOverlayView& ui){
        if(!program || !allowed || failed)return;
        auto size=ui.ViewportSize();
        float w=float(size[0]),h=float(size[1]);
        for(auto& b:program.bindings)if(b.contains("label")){
            if(!air && b.value("air",false))continue;
            auto r=b.at("touch").get<std::array<float,4>>();
            OverlayRectangle a{r[0]*w,r[1]*h,(r[0]+r[2])*w,(r[1]+r[3])*h};
            ui.Text("system",b.at("label").get_ref<const std::string&>(),a,a,1.f,std::min(w/800.f,h/600.f)*1.13f);
        }
    }
    void navigate(ChapterHost& h,const Vec& from,const Vec& goal){
        GroundQueries map;map.build(h,slot);
        route=steering::plan(from,goal,std::clamp(map.radius,12.f,32.f),[&](Vec a,Vec b){return map.walk(h,a,b);});
        next=0;stuck=0;
        h.trace<<"scene/control route nodes="<<route.size()<<" target="<<Spec(goal).dump()<<std::endl;
    }
    void follow(ChapterHost& h,const Vec& position,float seconds){
        while(navigating() && steering::horizontal(position,route[next])<(next+1<route.size()?2.5f:.6f))++next;
        if(!navigating()){
            h.trace<<"scene/control reached position="<<Spec(position).dump()<<std::endl;
            query={{"kind","reached"},{"point",position}};idle=false;return;
        }
        auto move=difference(route[next],position);move[1]=0;
        const float speed=std::max(1.f,h.controller.State().input.speed);
        auto before=norm(move);
        const auto heading=h.game_camera->Pose().angles[0];
        h.free_movement->AdvanceKeyboard(unit(move),std::min(seconds,before/speed));
        if(canObserve(h) && h.game_camera->Pose().angles[0]!=heading)h.game_camera->SetYaw(heading);
        const auto after=steering::horizontal(h.players.Slots()[slot].position,route[next]);
        stuck=after+.001f<before?0:stuck+seconds;
        if(stuck>.5f){
            route.clear();h.trace<<"scene/control blocked live"<<std::endl;
            query={{"kind","blocked"},{"point",position}};idle=false;
        }
    }
    void run(ChapterHost& h,float seconds,bool available,bool wideFlight){
        if(!program || failed)return;
        gate(h,available);
        if(!available || !ready(h) || !(seconds>0 && seconds<=.16f))return;
        try{
            slot=h.players.Leader();context=h.context_generation;
            auto& p=h.players.Slots().at(slot);
            actor=p.actor.get();allowed=true;
            auto pos=p.position;
            const bool manual=std::hypot(h.input_x,h.input_y)>.06f;
            if(manual && navigating())route.clear();
            if(idle && !held && !released && !pressed && !air && !navigating() && action.empty())return;
            auto camera=presented?*presented:h.game_camera->RenderPose(float(h.width)/std::max(1.f,float(h.height)),
                                        0,GameCameraFit::preserve_vertical_widescreen);
            Spec data={{"event","step"},{"dt",seconds},{"position",pos},{"role",int(p.role.Number("ROLE_ID"))},
                {"model",p.role.Text("RA_MODEL")},{"controller",slot},{"context",context},{"forward",camera.at},
                {"eye",camera.eye},{"air",air?Spec(air->position):Spec(nullptr)},{"navigating",navigating()},
                {"query",query},{"blocked",air && air->blocked},{"remaining",navigating()?route.size()-next:0u},
                {"axis",{h.input_x,h.input_y}},{"right",right},{"action",action},{"buttons",buttons},
                {"pointer",{{"held",held},{"pressed",pressed},{"released",released},{"x",u},{"y",v},{"dx",dx},{"dy",dy}}}};
            if(!carrier.is_null()){
                const auto* k=SDL_GetKeyboardState(nullptr);
                data["keyboard"]=bool(k[SDL_SCANCODE_W]||k[SDL_SCANCODE_A]||k[SDL_SCANCODE_S]||k[SDL_SCANCODE_D]);
            }
            auto result=program.send(std::move(data));
            idle=!result.value("poll",false);action.clear();dx=dy=0;pressed=released=false;query=nullptr;
            if(result.value("cancel",false)){stop(h,"return");return;}
            if(result.value("takeoff",false) && supportsFlight && !air){
                auto pilot=std::make_unique<LocalFlight>();
                result.erase("owned");
                if(!carrier.is_null() && result.value("carrier",false)){
                    result["owned"]=carrier;result["owner"]=program.package;
                }
                pilot->prepare(h,slot,result);
                const auto height=bounded(result.at("height"),8,250);
                if(!pilot->move(h,{0,height,0})){h.trace<<"scene/control takeoff blocked"<<std::endl;return;}
                route.clear();air=std::move(pilot);
                h.trace<<"scene/control takeoff origin="<<Spec(pos).dump()<<std::endl;
            }
            if(air){
                h.input_x=h.input_y=0;h.camera_relative_keyboard=false;
                if(result.value("land",false)){
                    if(air->land(h)){
                        h.trace<<"scene/control landed position="<<Spec(p.position).dump()<<std::endl;
                        stop(h,"landed");
                    }else h.trace<<"scene/control landing blocked"<<std::endl;
                    return;
                }
                air->heading+=rad*(h.camera_yaw_input+bounded(result.at("turn"),-180,180));
                air->pitch=std::clamp(air->pitch+rad*(h.camera_pitch_input+bounded(result.at("pitch"),-90,90)),wideFlight?-85.f*rad:-1.1f,wideFlight?90.f*rad:1.25f);
                air->range=std::clamp(air->range+h.camera_distance_steps*17.f,80.f,500.f);
                h.camera_yaw_input=h.camera_pitch_input=0;h.camera_distance_steps=0;
                auto velocity=checkedVec(result.at("velocity"),450);
                Vec f{std::sin(air->heading),0,std::cos(air->heading)};
                auto delta=scaled(plus(scaled(f,velocity[2]),{-f[2]*velocity[0],velocity[1],f[0]*velocity[0]}),seconds);
                if(norm(delta)>.0001f){
                    bool blocked=!air->move(h,delta);
                    if(blocked!=air->blocked)h.trace<<"scene/control blocked="<<blocked<<std::endl;
                    air->blocked=blocked;
                }
                return;
            }
            if(manual)return;
            if(result.contains("pick") || result.contains("ray")){
                auto& screen=result.at(result.contains("pick")?"pick":"ray");
                destination=GroundQueries::pick(h,camera,bounded(screen.at(0),0,1),bounded(screen.at(1),0,1));
                query={{"kind","ray"},{"point",destination?Spec(*destination):Spec(nullptr)}};idle=false;
                if(destination)h.trace<<"scene/control hit="<<Spec(*destination).dump()<<std::endl;
                else h.trace<<"scene/control miss"<<std::endl;
            }
            if(result.contains("pick") || result.value("navigate",false)){
                route.clear();
                if(destination)navigate(h,pos,*destination);
                query={{"kind","route"},{"point",destination?Spec(*destination):Spec(nullptr)},{"nodes",route.size()}};
                idle=false;
            }
            if(!right && result.contains("turn")){
                auto turn=bounded(result.at("turn"),-180,180);
                h.camera_yaw_input+=turn;
                float yaw=std::atan2(camera.at[0],camera.at[2])+turn*rad;
                if(result.value("face",false)){
                    auto r=p.rotation;r[1]=yaw/rad;h.players.SetRotation(slot,r);
                }
                if(result.value("walk",false)){
                    route.clear();
                    h.free_movement->AdvanceKeyboard({std::sin(yaw),0,std::cos(yaw)},seconds);
                }
            }
            if(navigating())follow(h,pos,seconds);
        }catch(const std::exception& e){
            stop(h,"error");failed=true;h.trace<<"scene/control fallback "<<e.what()<<std::endl;
        }
    }
};
