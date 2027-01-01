    // Included in Generation. No native addresses, frame tokens, callbacks,
    // package buffers or serialization hooks survive here; only value state.
    struct ObjectBank {
        struct Scope {
            std::uint64_t sequence{};
            Json data=Json::object();
            std::map<std::string,std::uint64_t> pending;
        };
        std::map<std::string,Scope> scopes;
        // COW with the operation, so rejected hooks and abandoned candidates
        // cannot publish a successful write into the live debugger history.
        std::uint64_t cursor{};
        std::deque<std::shared_ptr<const Json>> recent;
        struct FactorySpec {
            std::string owner, lifetime;
            Json defaults;
        };
        struct Record {
            std::string owner, factory, lifetime, offer;
            std::set<std::string> readers;
            std::uint64_t nonce;
        };
        std::map<std::string,FactorySpec> factories;
        std::map<std::string,Record> registry;
        std::map<std::string,Json> components;
        // Same COW checkpoint as object writes and the pinned action.
        std::map<std::string,Json> service_state;
    };
    std::shared_ptr<ObjectBank> objects,object_checkpoint;
    std::uint64_t object_nonce{};
    struct ObjectGuard {
        Generation& g;
        std::shared_ptr<ObjectBank> previous;
        int depth=std::uncaught_exceptions();
        explicit ObjectGuard(Generation& current):g(current),previous(current.objects){}
        ~ObjectGuard(){
            if(std::uncaught_exceptions()>depth)g.objects.swap(previous);
        }
    };
    ObjectBank& write_objects(){
        if(!objects)objects=std::make_shared<ObjectBank>();
        else if(objects.use_count()!=1)objects=std::make_shared<ObjectBank>(*objects);
        return *objects;
    }
    void record_activity(const std::string& owner,const std::string& kind,const std::string& key,
                         const std::string& field={}){
        auto& bank=write_objects();
        if(bank.recent.size()>=64)bank.recent.pop_front();
        bank.recent.push_back(std::make_shared<const Json>(Json{{"sequence",++bank.cursor},
            {"owner",owner},{"kind",kind},{"key",key},{"field",field}}));
    }
    Json inspect_activity(const Json& req)const{
        auto rows=Json::array();
        const auto key=req.value("key",std::string{}),owner=req.value("owner",std::string{});
        const auto after=req.value("after",std::uint64_t{});
        if(req.contains("generation") && req.at("generation")!=serial)
            fail("trace.stale","","generation","Read generation changed");
        if(objects)for(const auto& ptr:objects->recent){
            const auto& r=*ptr;
            if((key.empty() || r.at("key")==key) && (owner.empty() || r.at("owner")==owner) &&
               r.at("sequence")>after)rows.push_back(r);
        }
        const auto cursor=objects?objects->cursor:0;
        return {{"generation",serial},{"cursor",cursor},{"lost",cursor>64 && after<cursor-64},
                {"records",std::move(rows)}};
    }
    Json object_stats()const{
        std::size_t links=0,components=0,offers=0;
        if(objects){
            for(const auto& [_,r]:objects->registry){links+=r.readers.size();offers+=!r.offer.empty();}
            for(const auto& [_,state]:objects->components)components+=state.size();
        }
        return {{"count",objects?objects->registry.size():0},{"factories",objects?objects->factories.size():0},
                {"borrows",links},{"offers",offers},{"components",components}};
    }
    // Move at actual publication, never at staging. In particular a pending
    // generation sees all writes from the last successful pinned action.
    void inherit_objects(Generation& prior)noexcept{
        objects=std::move(prior.objects);
        if(!objects)return;
        objects->scopes.clear();objects->recent.clear();objects->cursor=0;
        auto keep=[&](const std::string& id){
            if(!guests.contains(id))return false;
            const auto& signer=files->at(id).verified_signer;
            return !signer.empty() && signer==prior.files->at(id).verified_signer;
        };
        std::erase_if(objects->service_state,[&](const auto& entry){
            const auto old=prior.state_contracts.find(entry.first),current=state_contracts.find(entry.first);
            return old==prior.state_contracts.end() || current==state_contracts.end() ||
                   current->second!=old->second || !keep(current->second.first);
        });
        std::erase_if(objects->factories,[&](const auto& entry){
            return entry.second.lifetime=="generation" || !keep(entry.second.owner);
        });
        for(auto it=objects->registry.begin();it!=objects->registry.end();){
            auto& r=it->second;
            if(r.lifetime=="generation" || !keep(r.owner)){
                objects->components.erase(it->first);
                it=objects->registry.erase(it);
            }else{
                r.readers.clear();r.offer.clear();++it;
            }
        }
        object_nonce=prior.object_nonce;
    }
    static bool object_name(const std::string& id){
        return !id.empty() && id.size()<=96 && id.find("..")==id.npos &&
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==id.npos;
    }
    static bool component_value(const Json& value,unsigned depth=0){
        if(depth>8 || value.size()>64)return false;
        if(value.is_object()){
            for(const auto& [key,v]:value.items())
                if(!object_name(key) || !component_value(v,depth+1))return false;
        }else if(value.is_array()){
            for(const auto& v:value)if(!component_value(v,depth+1))return false;
        }else if(value.is_number()){
            const auto n=value.get<double>();
            if(!std::isfinite(n)||std::abs(n)>9007199254740991.)return false;
        }
        return true;
    }
    Json objects_dispatch(const std::string& caller,const Json& req){
        auto bad=[](const char* code)->Json{return {{"error",code}};};
        if(!ready || files->at(caller).verified_signer.empty())return bad("object.inactive");
        if(!req.is_object() || req.size()>8 || req.dump().size()>16384)return bad("object.request");
        auto str=[&](const char* name){
            return req.contains(name)&&req.at(name).is_string()?req.at(name).get<std::string>():std::string{};
        };
        const auto op=str("op"),local=str("id"),factory=caller+":"+str("factory");
        auto ref=[&](const std::string& id,const ObjectBank::Record& r)->Json{
            return {{"id",id},{"generation",serial},{"nonce",r.nonce}};
        };
        auto valid=[](const Json& value){
            return value.is_object() && value.size()<=32 && component_value(value) && value.dump().size()<=8192;
        };
        if(op=="factory"){
            const auto lifetime=req.contains("lifetime")?str("lifetime"):"session";
            if(!object_name(str("factory")) || (lifetime!="session" && lifetime!="generation") ||
               !req.contains("defaults") || !valid(req.at("defaults")))return bad("object.factory");
            auto& map=write_objects().factories;
            if(auto it=map.find(factory);it!=map.end()){
                if(it->second.lifetime!=lifetime || it->second.defaults!=req.at("defaults"))return bad("object.conflict");
            }else{
                if(map.size()>=128)return bad("object.limit");
                map.emplace(factory,ObjectBank::FactorySpec{caller,lifetime,req.at("defaults")});
            }
            return {{"factory",factory}};
        }
        if(!objects && op=="list")return Json::array();
        if(!objects && op=="create")return bad("object.factory");
        if(!objects)return bad(op=="lookup"?"object.missing":"object.stale");
        if(op=="unregister"){
            if(!objects->factories.contains(factory))return bad("object.factory");
            write_objects().factories.erase(factory);
            return {{"ok",true}};
        }
        if(op=="create"){
            if(!object_name(local) || !objects->factories.contains(factory))return bad("object.factory");
            const auto id=caller+":"+local;
            if(objects->registry.contains(id))return bad("object.conflict");
            if(objects->registry.size()>=512)return bad("object.limit");
            auto& bank=write_objects();
            const auto& spec=bank.factories.at(factory);
            auto& r=bank.registry.emplace(id,ObjectBank::Record{caller,factory,spec.lifetime,{},{},++object_nonce}).first->second;
            bank.components.emplace(id,spec.defaults);
            record_activity(caller,"object.create",id,factory);
            return ref(id,r);
        }
        if(op=="list"){
            Json result=Json::array();
            for(const auto& [id,r]:objects->registry){
                if(id>local && (r.owner==caller || r.readers.contains(caller) || r.offer==caller))
                    result.push_back(id);
                if(result.size()==32)break;
            }
            return result;
        }
        const bool lookup=op=="lookup";
        const auto handle=req.find("handle");
        if(!lookup && (handle==req.end() || !handle->is_object() || !handle->contains("id") ||
                       !handle->at("id").is_string()))return bad("object.stale");
        const auto id=lookup?local:handle->at("id").get<std::string>();
        const auto it=objects->registry.find(id);
        if(it==objects->registry.end())return bad(lookup?"object.missing":"object.stale");
        const auto& r=it->second;
        if(!lookup && *handle!=ref(id,r))return bad("object.stale");
        const bool owner=r.owner==caller,reader=r.readers.contains(caller);
        if(lookup)return owner||reader||r.offer==caller?ref(id,r):bad("object.missing");
        if(op=="accept" && r.offer==caller){
            auto& record=write_objects().registry.at(id);
            record.owner=caller;record.offer.clear();record.readers.clear();record.nonce=++object_nonce;
            return ref(id,record);
        }
        if(!owner && !reader)return bad("object.denied");
        const auto& state=objects->components.at(id);
        if(op=="describe")return {{"owner",r.owner},{"factory",r.factory},{"lifetime",r.lifetime},
                                  {"writable",owner},{"count",state.size()}};
        const auto component=str("component");
        if(op=="read"){
            if(!state.contains(component))return bad("object.component");
            return {{"value",state.at(component)}};
        }
        if(!owner)return bad("object.denied");
        if(op=="write" || op=="remove"){
            if(!object_name(component))return bad("object.component");
            Json next=state;
            if(op=="remove"){
                if(!next.erase(component))return bad("object.component");
            }else{
                if(!req.contains("value"))return bad("object.component");
                next[component]=req.at("value");
                if(!valid(next))return bad("object.limit");
            }
            write_objects().components.at(id)=std::move(next);
            record_activity(caller,"component.write",id,component);
        }else if(op=="release"){
            auto& bank=write_objects();
            bank.components.erase(id);bank.registry.erase(id);
            record_activity(caller,"object.release",id);
        }else if(op=="cancel"){
            auto& record=write_objects().registry.at(id);
            record.offer.clear();record.nonce=++object_nonce;
            return ref(id,record);
        }else if(op=="lend" || op=="revoke" || op=="offer"){
            const auto to=str("to");
            if(to==caller || !guests.contains(to) || files->at(to).verified_signer.empty())return bad("object.target");
            auto& record=write_objects().registry.at(id);
            if(op=="lend"){
                if(record.readers.size()>=32)return bad("object.limit");
                record.readers.insert(to);
            }else if(op=="revoke"){
                record.readers.erase(to);record.nonce=++object_nonce;
                return ref(id,record);
            }else{
                record.offer=to;record.nonce=++object_nonce;
                return ref(id,record);
            }
        }else return bad("object.op");
        return {{"ok",true}};
    }
