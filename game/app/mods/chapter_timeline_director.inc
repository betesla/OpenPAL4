std::map<std::string,directed::Session> directors;
std::mt19937 entropy{unsigned(std::chrono::steady_clock::now().time_since_epoch().count())};
void releaseDirector(const SceneSpec& s,directed::Session& session){
    ui::scenePanels.erase({s.owner,s.key});
    auto* wallet=venue::live;
    if(!session.held.empty() && wallet && wallet->owner==s.owner && wallet->operation==session.held)wallet->release();
    session={};
}
void clearDirectors(){
    for(auto& [key,d]:directors)releaseDirector(catalog.all().at(key),d);
    if(!directors.empty())ui::scenePan={};
    directors.clear();
}
void direct(ChapterHost& h,const SceneSpec& s,std::string_view event,int button=-1,std::string timer={}){
    using directed::need;
    auto& session=directors.at(s.key);
    if(stage && stage->timeline.spec().key!=s.key)return;
    if(event=="choice"){
        if(!session.panel.bindings.contains(button))return;
        button=session.panel.bindings.at(button);
    }
    const auto& declaration=s.interaction;
    if(declaration.contains("liveSettings") && event=="enter"){
        const auto loaded=Json::parse(DevRequest(Json{{"op","live.settings.read"},{"owner",s.owner}}.dump()));
        if(loaded.contains("error")){
            const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
            session.liveRevision=nullptr;session.liveSettings=status.at("lock").at("settings").value(s.owner,Json::object());
            h.trace<<"live settings read conflict owner="<<s.owner<<" detail="<<loaded.at("error").dump()<<std::endl;
        } else {session.liveRevision=loaded.at("revision");session.liveSettings=loaded.at("values");}
    }
    auto* wallet=venue::live;
    if(!declaration.value("wallet",false) || !wallet || wallet->host!=&h || wallet->revision!=contentRevision)
        wallet=nullptr;
    Json snapshot={{"event",event},{"state",session.state},{"button",button},{"timer",timer},
        {"position",session.position},{"nearNpc",session.nearNpc},{"seed",entropy()},
        {"balance",wallet && wallet->balance?wallet->balance():0},
        {"ms",stage?std::int64_t(stage->timeline.seconds()*1000):0},{"paused",stage && stage->timeline.paused()}};
    if(declaration.contains("liveSettings"))snapshot["settings"]=session.liveSettings;
    if(declaration.value("nativeActors",false)){
        auto sceneActors=actors::snapshot(h);
        auto& list=sceneActors.at("actors");
        need(list.is_array(),"Invalid actor snapshot");
        // Limit the guest envelope while retaining the declared NPC even on
        // crowded maps. Do not send privately sampled matrices every frame.
        if(list.size()>64){
            if(declaration.contains("npc")){
                const auto match=std::find_if(list.begin()+64,list.end(),[&](const auto& actor){
                    return actor.at("role")==declaration.at("npc");
                });
                if(match!=list.end())list[63]=*match;
            }
            list.erase(list.begin()+64,list.end());
        }
        snapshot["actors"]=std::move(list);
        snapshot["samples"]=stage && !stage->requests.empty()?actors::sample(h,stage->requests):Json::array();
    }
    const auto reply=Json::parse(DevRequest(Json{{"op","service.json"},{"api","scene.director"},
        {"owner",s.owner},{"version","^1.0.0"},{"handler",declaration.at("director")},{"value",snapshot}}.dump()));
    if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
    need(reply.at("provider")==s.owner,"Wrong director owner");
    const auto& result=reply.at("result");
    const auto& commands=result.at("commands");
    need(commands.is_array() && commands.size()<=64 && result.at("state").dump().size()<=16384,"Scene result budget");
    auto next=session;
    next.state=result.at("state");
    std::optional<SceneSpec> spawn;
    std::optional<bool> claim,paused;
    std::optional<int> audioGain;
    std::optional<Json> liveEdit;
    bool close=false,confirm=false,cancel=false;
    int reserve=0;
    std::string notice,ticket;
    std::vector<Json> effects;
    for(const auto& c:commands){
        const auto op=directed::text(c.at("op"),48);
        if(op=="ui.present")next.panel.present(c.at("buttons"));
        else if(op=="ui.notice")notice=directed::text(c.at("text"),300);
        else if(op=="actor.spring"){
            need(declaration.contains("poseProfiles") && c.size()==(c.contains("role")?3u:2u),"Missing spring profiles or invalid command");
            if(c.contains("role"))(void)directed::text(c.at("role"),64);
            (void)directed::index(c.at("strength"),0,140);
            effects.push_back(c);
        }
        else if(op=="scene.spawn"){
            need(!spawn && !close,"Duplicate scene transition");
            spawn=directed::spawn(s,c);next.timers.clear();
        }else if(op=="scene.close"){
            need(!spawn && !close,"Duplicate scene transition");close=true;next.timers.clear();
        }else if(op=="wallet.reserve"){
            need(wallet && !reserve && !cancel && !confirm && next.held.empty() && !wallet->held,"Reservation busy");
            reserve=directed::index(c.at("amount"),1,1000000);
            next.held=s.key.substr(6)+":"+directed::text(c.at("id"),48);
            if(c.contains("ticket"))ticket=s.key.substr(6)+":"+directed::text(c.at("ticket"),96);
        }else if(op=="wallet.cancel" || op=="wallet.commit"){
            need(wallet && !confirm && !cancel && !next.held.empty() &&
                 (reserve || (wallet->owner==s.owner && wallet->operation==next.held)),"Invalid wallet lease");
            confirm=op=="wallet.commit";cancel=!confirm;
        }else if(op=="input.claim")claim=c.at("pan").get<bool>();
        else if(op=="settings.persist"){
            need(declaration.contains("liveSettings") && !liveEdit && c.size()==3,"Invalid live settings command");
            const auto key=directed::text(c.at("key"),64);
            const auto& allowed=declaration.at("liveSettings");
            need(std::find(allowed.begin(),allowed.end(),key)!=allowed.end(),"Live setting not declared by scene");
            liveEdit=Json{{key,c.at("value")}};
        }
        else if(op=="audio.pause")paused=c.at("paused").get<bool>();
        else if(op=="audio.gain"){
            need(!audioGain,"Duplicate scene gain");
            audioGain=directed::index(c.at("percent"),0,100);
        }
        else if(op=="timeline.at"){
            need(next.timers.size()<64,"Timer budget");
            const auto id=directed::text(c.at("id"),48);
            const auto ms=directed::index(c.at("ms"),0,3600000);
            next.timers.push_back({id,ms/1000.});
        }else if(op=="scene.patch" || op=="hit.bind" || op=="hit.clear" || op=="fx.emit" || op=="actor.play" || op=="actor.move" || op=="actor.attach" || op=="camera.look" || op=="camera.reset")
            effects.push_back(c);
        else throw std::invalid_argument("Unknown scene command: "+op);
    }
    need((!spawn || !stage || !stage->audio || spawn->audio.empty()) && (!close || !confirm),"Invalid transition");
    need((!close && (spawn || stage)) || (!paused && !audioGain && !claim && effects.empty() && next.timers.empty()),"Missing active scene");
    need(!audioGain || ((spawn && !spawn->audio.empty()) || (!spawn && stage && stage->audio)),"Missing scene audio for gain");
    if(liveEdit){
        need(!spawn && !close && !reserve && !confirm && !cancel,"Live settings cannot join a transition or transaction");
        const auto reply=Json::parse(DevRequest(Json{{"op","live.settings.write"},{"owner",s.owner},
            {"expectedRevision",session.liveRevision},{"edits",*liveEdit}}.dump()));
        if(reply.contains("error")){
            h.trace<<"live settings write conflict owner="<<s.owner<<" detail="<<reply.at("error").dump()<<std::endl;
            if(reply.at("error").value("code",std::string{})=="live.readonly"){
                for(const auto& [key,value]:liveEdit->items())next.liveSettings[key]=value;
                notice=portable::i18n::Tr("vkmod.feast.trial");
            }else {tell(h,portable::i18n::Tr("vkmod.feast.conflict"));return;}
        }else {next.liveRevision=reply.at("revision");next.liveSettings=reply.at("values");}
    }
    if(reserve){
        need(wallet->reserve(s.owner,next.held,reserve,ticket),"Reservation rejected");
        session.held=next.held; // rollback even if decoding or rendering throws
    }
    if(close){
        if(stage)stage->retire();
        stage.reset();view.reset();ui::scenePan={};
        cancel=!next.held.empty();
    }
    if(spawn){
        enter(h,*spawn,spawn->audio.empty(),false);
        ui::scenePan={};
    }
    if(audioGain){
        need(stage->audio && stage->audio->gain(static_cast<unsigned>(*audioGain)),"No active scene audio");
        h.trace<<"stage audio gain key="<<s.key<<" percent="<<*audioGain<<std::endl;
    }
    if(claim){stage->panEnabled=*claim;ui::scenePan={*claim,0,0};}
    if(paused)stage->control({s.key,*paused?"pause":"resume",0});
    for(const auto& c:effects){
        if(c.at("op")=="camera.reset")std::erase_if(stage->cues,[](const auto& e){return e.op=="camera.look";});
        else if(c.at("op")=="actor.spring")stage->tuneSprings(c);
        else stage->schedule(c);
    }
    if(!effects.empty() || claim || (spawn && stage->nativeActors))stage->sample();
    if(cancel){need(wallet && wallet->operation==next.held && wallet->owner==s.owner,"Reservation changed");wallet->release();}
    if(confirm){need(wallet->confirm(),"Director transaction expired");}
    if(cancel || confirm)next.held.clear();
    session=std::move(next);
    ui::scenePanels[{s.owner,s.key}]=session.panel.captions;
    if(!notice.empty())tell(h,notice);
    h.trace<<"director "<<s.key<<" event="<<event<<" button="<<button<<" commands="<<commands.size()
           <<" commit="<<confirm<<" slots="<<session.panel.bindings.size()<<std::endl;
}
template<class Match> void directorTick(ChapterHost& h,const Match& matches){
    for(const auto& [key,s]:catalog.all()){
        const auto& d=s.interaction;
        if(!d.contains("director"))continue;
        auto& session=directors[key];
        if(!matches(s) || session.world!=h.scene_load_generation || (stage && stage->timeline.spec().key!=key)){
            if(!session.key.empty())releaseDirector(s,session);
            if(!matches(s) || stage)continue;
        }
        if(stage){
            for(auto it=session.timers.begin();it!=session.timers.end();++it)
                if(it->seconds<=stage->timeline.seconds()){
                    auto id=it->id;session.timers.erase(it);direct(h,s,"timer",-1,id);break;
                }
            continue;
        }
        const auto pos=h.players.Slots().at(h.players.Leader()).position;
        bool nearNpc=false;
        if(h.scene_npcs && d.contains("npc")){
            const auto& npc=d.at("npc").get_ref<const std::string&>();
            for(const auto& n:h.scene_npcs->States())if(n.name==npc && n.active){
                nearNpc=std::hypot(n.position[0]-pos[0],n.position[2]-pos[2])<=d.at("near").get<float>();
                break;
            }
        }
        const bool first=session.key.empty();
        if(!first && nearNpc==session.nearNpc &&
           std::hypot(pos[0]-session.position[0],pos[2]-session.position[2])<4 &&
           std::abs(pos[1]-session.position[1])<4)continue;
        session.world=h.scene_load_generation;session.position=pos;session.nearNpc=nearNpc;session.key=key;
        direct(h,s,first?"enter":"move");
    }
}
