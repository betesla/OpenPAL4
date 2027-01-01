// Session-owned continuation. Only bounded values cross the service, never a model pointer.
    bool directed_{},ready_{},waiting_{};
    Doc continuation_;
    director::Spec spec_;
    std::vector<BattleUnit> staged_;
    std::vector<director::Vitals> maxima_;
    std::vector<int> oldQi_;
    std::vector<std::uint32_t> tokens_;
    portable::LayerRegistry writers_;
    portable::records::Key bookKey_{"battle.director"};
    int rounds_{},rating_{};
    std::vector<portable::EffectPlayback::Handle> ownedCues_;
    director::Wallet wallet_;
    portable::BattleLook battleLook_;
    struct StyledCue { portable::EffectPlayback::Handle handle; portable::ParticleStyle style; };
    std::vector<StyledCue> styledCues_;
    struct PoseLease {
        std::string before,active;
        float elapsed{},restoreAt{},position{};
    };
    std::map<int,PoseLease> poses_;
    portable::ActorPlayback* playback(int i){
        if(i<0 || std::size_t(i)>=tokens_.size())return nullptr;
        const auto token=tokens_[std::size_t(i)];
        auto& registry=in_.start.Registry();
        if(!token || !registry.Contains(token))return nullptr;
        if(std::size_t(i)<players_.size()){
            auto& p=registry.Player(token);return p.HasModelChild()?&p.Playback():nullptr;
        }
        auto& p=registry.Monster(token);return p.HasModelChild()?&p.Playback():nullptr;
    }
    void animateDirector(float dt,bool release=false) noexcept {
        for(auto it=poses_.begin();it!=poses_.end();){
            auto& pose=it->second;
            pose.elapsed+=dt;
            if(!release && pose.elapsed<pose.restoreAt){++it;continue;}
            try {
                if(auto* actor=playback(it->first);actor && actor->Action()==pose.active){
                    if(actor->SelectCaseInsensitive(pose.before))
                        actor->Seek(std::clamp(pose.position,0.f,actor->Duration()));
                }
            }catch(...){}
            it=poses_.erase(it);
        }
    }
    void motionDirector(const Doc& motion) {
        using namespace director;
        require(spec_.loadout && motion.is_array() && motion.size()<=8,"invalid motion batch");
        for(const auto& action:motion){
            require(action.is_array() && action.size()==3,"invalid motion request");
            const int i=integer(action.at(0),0,int(tokens_.size())-1);
            const int hold=integer(action.at(1),60,5000);
            const auto& names=action.at(2);
            require(names.is_array() && names.size()<=4,"invalid clip alternatives");
            for(const auto& value:names){
                const auto& name=value.get_ref<const std::string&>();
                require(!name.empty() && name.size()<=32 &&
                    name.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-")==name.npos,
                    "invalid motion clip");
            }
            try {
                auto* actor=playback(i);
                if(!actor || actor->Action().empty())continue;
                auto current=poses_.find(i);
                PoseLease lease;
                if(current!=poses_.end() && current->second.active==actor->Action())lease=current->second;
                else {lease.before=actor->Action();lease.position=actor->Time();}
                for(const auto& value:names)if(actor->SelectCaseInsensitive(value.get_ref<const std::string&>())){
                    lease.active=actor->Action();lease.elapsed=0.f;lease.restoreAt=float(hold)/1000.f;
                    poses_[i]=lease;
                    in_.log<<"battle.director motion target="<<i<<" clip="<<lease.active<<" hold="<<hold<<'\n';
                    break;
                }
            }catch(const std::exception& e){in_.log<<"battle.director motion skipped "<<e.what()<<'\n';}
        }
    }

    void releaseCues() noexcept {
        if(portable::battleLook==&battleLook_)portable::battleLook=nullptr;
        styledCues_.clear();
        animateDirector(0,true);
        for(auto& cue:ownedCues_)try{
            if(in_.effects.Contains(cue))in_.effects.Release(cue,true);
        }catch(const std::exception& e){in_.log<<"battle.director cleanup "<<e.what()<<'\n';}
        ownedCues_.clear();
    }
    void prepareDirector(std::vector<BattleUnit> units) {
        director::require(units.size()<=48,"director exceeds bounded stage");
        writers_[source_.package]={source_.author,1,[](std::string_view s){return s=="battle.1";},{}};
        auto mounted=portable::records::Mount(in_.saveLayers,writers_,bookKey_);
        director::require(!mounted.suspended.contains(source_.package),"director book unavailable");
        Doc book=Doc::object();
        if(auto it=mounted.active.find(source_.package);it!=mounted.active.end()){
            const auto& data=it->second.payload;
            director::require(data.size()<=8192,"oversized director book");
            book=Doc::parse(std::string_view(reinterpret_cast<const char*>(data.data()),data.size()));
        }
        Doc rows=Doc::array();
        auto& registry=in_.start.Registry();
        const auto& enemies=in_.start.StageEntry()->Stage();
        const auto split=units.size()-enemies.size();
        for(std::size_t i=0;i<units.size();++i){
            auto& u=units[i];
            Doc r={{"id",u.id},{"name",u.name},{"enemy",u.enemy},{"hp",u.hp},{"max",u.max_hp},
                {"mp",u.mp},{"mana",u.max_mp},{"atk",u.attack},{"def",u.defense},{"speed",u.speed},
                {"qi",0},{"magic",Doc::array()},{"arts",Doc::array()},{"level",1},{"spirit",u.attack},{"luck",0}};
            int qi{};
            std::uint32_t token{};
            if(i<players_.size()){
                token=players_[i];
                auto& actor=registry.Player(token);
                r["role"]=actor.RoleId();r["level"]=actor.SourceProgress().level;
                qi=actor.CurrentStat(8u);r["qi"]=qi;
                oldQi_.push_back(qi);
                r["luck"]=actor.Stat(6u);r["spirit"]=actor.Stat(7u);
                for(const auto& school:actor.Collections().indexed)
                    for(auto id:school)r["magic"].push_back(id);
                r["arts"]=actor.Collections().learned;
                if(spec_.affinity)r["affinity"]=director::affinity(actor);
                if(spec_.loadout){
                    r["forbidden"]=actor.Collections().forbidden;
                    r["equipment"]=Doc::array();
                    for(const auto& gear:actor.EquipmentInstances())r["equipment"].push_back(gear.definition);
                }
            }else if(i>=split){
                token=enemies[i-split];
                auto& actor=registry.Monster(token);
                r["role"]=actor.Id();r["luck"]=actor.Stat(6u);r["spirit"]=actor.Stat(7u);
                if(spec_.affinity){
                    r["affinity"]=director::affinity(actor);
                    if(const auto level=director::number(actor.BaseProperties(),"CA_LEVEL"))r["level"]=level;
                }
                auto* boss=actor.BaseProperties().Find("IS_BOSS");
                r["boss"]=boss && std::holds_alternative<std::uint32_t>(*boss) && std::get<std::uint32_t>(*boss)!=0;
                if(spec_.loadout){
                    qi=std::max(0,actor.CurrentStat(8u));r["qi"]=qi;
                    director::addEnemy(wallet_,r,i,actor.BaseProperties(),in_.data,in_.inventory);
                }
                if(const auto pos=actor.FormationPosition())r["position"]=*pos;
            }
            maxima_.push_back({u.max_hp,u.max_mp,std::max(100,qi)});
            rows.push_back(std::move(r));tokens_.push_back(token);
        }
        staged_=std::move(units);
        continuation_={{"roster",std::move(rows)},{"book",std::move(book)},{"escape",escape_},{"inactive",in_.system.Frame().inactive!=0}};
        if(spec_.loadout){
            director::addInventory(wallet_,continuation_,in_.database,in_.data,in_.inventory);
            director::addAi(continuation_,in_.database);
            in_.log<<"battle.director catalogue goods="<<continuation_.at("goods").size()
                   <<" stunts="<<continuation_.at("classic").size()<<" ai="<<continuation_.at("patterns").size()<<'\n';
        }
        if(spec_.loadout || spec_.affinity)
            director::require(continuation_.dump().size()<=47000,"battle catalogue exceeds service budget");
        if(spec_.presentation){
            battleLook_.owner=&in_.camera;
            battleLook_.playback=&in_.effects;
            battleLook_.style=[this](const portable::EffectDialog& dialog){
                for(const auto& cue:styledCues_)
                    if(in_.effects.Dialog(cue.handle)==&dialog)return cue.style;
                return portable::ParticleStyle{};
            };
            portable::battleLook=&battleLook_;
        }
        ready_=true;
        in_.log<<"battle.director open owner="<<source_.package<<" allies="<<split<<" enemies="<<enemies_<<'\n';
    }
    void directCue(const Doc& cue){
        const auto name=cue.at("name").get<std::string>();
        director::require(spec_.cues.contains(name),"undeclared director effect");
        const auto i=director::integer(cue.at("target"),0,int(tokens_.size())-1);
        const auto actor=tokens_[i];
        portable::ParticleStyle style;
        if(cue.contains("style")){
            const auto& s=cue.at("style");
            director::require(spec_.presentation && s.is_array() && s.size()==2,"invalid cue style");
            style={unsigned(director::integer(s[0],1,100)),unsigned(director::integer(s[1],1,100))};
        }
        if(!actor)return;
        try {
            std::erase_if(ownedCues_,[&](const auto& h){return !in_.effects.Contains(h);});
            if(ownedCues_.size()>=12)return;
            const auto issue=in_.effects.SupportIssue(name);
            if(!issue.empty()){in_.log<<"battle.director missing effect "<<name<<" "<<issue<<'\n';return;}
            const auto h=in_.actor_effects.CreateNamedForRegistered(actor,name,"hook_ef_pos");
            ownedCues_.push_back({h.id,h.owner});
            if(!style.native()){
                std::erase_if(styledCues_,[&](const auto& c){return !in_.effects.Contains(c.handle);});
                styledCues_.push_back({ownedCues_.back(),style});
                in_.log<<"battle.director particles "<<name<<" density="<<style.density<<" opacity="<<style.opacity<<'\n';
            }
            in_.log<<"battle.director effect "<<name<<" actor="<<actor<<" id="<<h.id<<'\n';
        }catch(const std::exception& e){
            in_.log<<"battle.director effect rejected "<<name<<" "<<e.what()<<'\n';
        }
    }
    void storeDirector(const Doc& book) {
        const auto text=book.dump();
        director::require(book.is_object() && text.size()<=8192,"invalid director book");
        const auto bytes=std::as_bytes(std::span(text));
        portable::records::Put(in_.saveLayers,writers_,bookKey_,{source_.package,source_.author,"battle.1",1,{},
            std::vector<std::byte>(bytes.begin(),bytes.end())});
        in_.saveLayers.lock=source_.lock;
    }
    std::optional<BattleOutcome> direct(float dt) {
        using namespace director;
        if(spec_.presentation)battleLook_.camera.advance(dt);
        animateDirector(dt);
        auto key=std::exchange(pending_,std::nullopt);
        if(!key && waiting_)return {};
        timer_+=dt;
        if(!key && timer_<.08f && !labels_.empty())return {};
        Doc value={{"state",std::move(continuation_)},{"dt",int(std::clamp(timer_*1000.f,0.f,250.f))},
                   {"key",key?int(*key):-1}};
        // Shortcuts wake a waiting service. Preserve the elapsed slice on
        // control-only calls; a high input rate must not stall an active clock.
        if(!key || int(*key)<8)timer_=0;
        Doc request={{"op","service.json"},{"api","battle.director"},{"owner",source_.package},
            {"version","^1.0.0"},{"handler","step"},{"value",std::move(value)}};
        auto reply=Doc::parse(DevRequest(request.dump()));
        if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
        require(reply.at("generation")==source_.generation && reply.at("provider")==source_.package,"stale director response");
        const auto& frame=reply.at("result");
        if(frame.contains("notice")){
            const auto event=frame.at("notice").get<std::string>();
            require(event.size()<=320 && event.find_first_of("\r\n")==event.npos,"bad director event");
            in_.log<<"battle.director event "<<event<<'\n';
        }
        if(frame.contains("motion"))motionDirector(frame.at("motion"));
        if(frame.contains("charge")){
            require(spec_.loadout,"no loadout permission");
            wallet_.checkOrder(frame.at("charge"));
            in_.log<<"battle.director reserve "<<frame.at("charge").dump()<<'\n';
        }
        if(frame.contains("camera")){
            require(spec_.presentation,"camera not enabled");
            const auto p=director::pulse(frame.at("camera"));
            battleLook_.camera={0.f,p.ms*.001f,p.yaw*.1f,float(p.back),p.shake*.01f};
            in_.log<<"battle.director pulse ms="<<p.ms<<" yaw10="<<p.yaw<<" back="<<p.back<<" shake="<<p.shake<<'\n';
        }
        if(frame.contains("cue"))directCue(frame.at("cue"));
        if(frame.contains("cues")){
            const auto& list=frame.at("cues");
            require(spec_.presentation && list.is_array() && list.size()<=8,"invalid cue batch");
            for(const auto& cue:list)directCue(cue);
        }
        if(!frame.contains("finish")){
            continuation_=frame.at("state");
            require(continuation_.is_object() && continuation_.dump().size()<=49152,"invalid director continuation");
            labels_=director::labels(frame.at("labels"));
            waiting_=frame.at("waiting").get<bool>();
            return {};
        }
        const auto& end=frame.at("finish");
        const auto result=integer(end.at("outcome"),1,3);
        rating_=integer(end.at("rating"),0,5);rounds_=integer(end.at("turns"),1,8192);
        const auto vitals=receipt(end.at("values"),maxima_,staged_.size()-enemies_,result,escape_);
        for(std::size_t i=0;i<vitals.size();++i){staged_[i].hp=vitals[i].hp;staged_[i].mp=vitals[i].mp;}
        const auto outcome=static_cast<BattleOutcome>(result);
        if(outcome==BattleOutcome::Escape){restore();return outcome;}
        std::optional<portable::InventorySaveState> stock;
        if(wallet_.changed()){
            require(in_.inventory!=nullptr,"inventory unavailable");
            stock=in_.inventory->CaptureSaveState();
        }
        auto prior=in_.saveLayers;
        auto setQi=[&](std::size_t i,int qi){
            auto& p=in_.start.Registry().Player(players_[i]);
            if(p.CurrentStat(8u)!=qi && p.SetCurrentStat(8u,qi)!=qi)throw std::runtime_error("battle Qi write rejected");
        };
        try{
            if(outcome==BattleOutcome::Victory)storeDirector(end.at("book"));
            for(std::size_t i=0;i<players_.size();++i)setQi(i,vitals[i].qi);
            if(stock)wallet_.commit(*in_.inventory,outcome==BattleOutcome::Victory);
            settle(outcome,staged_);
            if(stock)in_.log<<"battle.director paid coins="<<wallet_.paid<<" items="<<wallet_.spent.size()
                            <<" stolen="<<(outcome==BattleOutcome::Victory?wallet_.taken.size():0)<<'\n';
        }catch(...){
            if(stock)in_.inventory->RestoreSaveState(*stock);
            in_.saveLayers=std::move(prior);
            for(std::size_t i=0;i<players_.size();++i)setQi(i,oldQi_[i]);
            throw;
        }
        return outcome;
    }
