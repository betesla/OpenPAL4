// Included alongside the private Generation definition. No stack address or
// continuation leaves the host. Each handler receives a fresh, expiring token.
bool Runtime::engine_frame(const std::string& key,const std::function<Json(const Json&)>& access) {
    if(!active_ || !active_->native_sites.contains(key) ||
       !active_->lock.at("hooks").contains(key) || active_->failed_sites.contains(key))return false;
    auto& g=*active_;
    const auto& site=g.native_sites.at(key);
    if(site.at("channel")!="frame")return false;
    const auto& phases=g.lock.at("hooks").at(key);
    static const auto empty=Json::array();
    auto chain=[&](const char* phase)->const Json&{return phases.contains(phase)?phases.at(phase):empty;};
    const bool required=site.at("mode")==5;
    const bool presence=site.at("mode")==6;
    bool original=false;
    auto body=[&](){
        if(std::exchange(original,true))fail("frame.original","",key,"Original already called");
        access({{"op","original"}});
    };
    try {
        Generation::ObjectGuard objects(g);
        auto run=[&](const Json& registered,std::string_view phase,const std::function<void()>& next){
            if(g.depth>=24)fail("frame.depth","",key,"Nested frame limit exceeded");
            const auto& full=registered.get_ref<const std::string&>();
            const auto slash=full.find('/');
            const auto owner=full.substr(0,slash);
            bool observer=false;
            if(phase=="after" && site.contains("observerFingerprints")){
                for(const auto& spec:g.files->at(owner).manifest.at("hooks")){
                    if(spec.at("target")==key && spec.at("phase")=="after" &&
                       spec.at("handler")==full.substr(slash+1)){
                        observer=spec.at("fingerprint")!=site.at("fingerprint");
                        break;
                    }
                }
            }
            auto& guest=g.guest(owner);
            struct Scoped {
                Guest& guest;
                decltype(Guest::frame) previous;
                unsigned& depth;
                ~Scoped(){guest.frame=std::move(previous);--depth;}
            } scoped{guest,std::move(guest.frame),g.depth};
            ++g.depth;
            static thread_local uint32_t sequence=0;
            if(sequence>=INT32_MAX)fail("frame.exhausted",owner,key,"Token space exhausted");
            const int32_t token=static_cast<int32_t>(++sequence);
            // Both SDK generations (frame.next and modNext/pal4_next) must
            // consume one and the same continuation. A caught failure is not
            // a successful resume, even when guest code returns its token.
            bool used=false,completed=false,invalid=false;
            unsigned budget=256;
            auto consume=[&](int32_t candidate){
                if(invalid || candidate!=token || !budget)
                    fail("frame.expired",owner,key,"Invalid frame token or command budget");
                --budget;
            };
            auto advance=[&](bool onward){
                invalid=true;
                if((onward && !next) || (phase!="around" && phase!="replace") || std::exchange(used,true))
                    fail("frame.next",owner,key,"Continuation unavailable or already consumed");
                if(onward)next();else body();
                completed=true;
                invalid=false;
            };
            guest.frame=[&](int32_t candidate,const Json& command)->Json{
                consume(candidate);
                const auto op=command.at("op").get<std::string>();
                if(op=="next" || op=="original"){
                    advance(op=="next");
                    return access({{"op","result"}});
                }
                if(op=="return" && (required || (presence &&
                        (!command.contains("value") || !command.at("value").is_boolean() || command.at("value")!=false)))){
                    invalid=true;
                    fail("frame.result",owner,key,"This result may not be synthesized");
                }
                if((op=="return" && (phase=="before" || observer)) || (op=="set" && (phase=="after" || used)))
                    fail("frame.phase",owner,key,"Command outside its phase");
                return access(command);
            };
            Next resume;
            if(next)resume=[&](int32_t candidate){
                consume(candidate);
                advance(true);
                return token;
            };
            if(guest.transform(full.substr(slash+1),token,false,resume)!=token)
                fail("frame.token",owner,key,"Return the current frame token");
            if(invalid || (required && phase=="around" && !completed))
                fail("frame.continuation",owner,key,"Invalid or missing native continuation");
        };
        for(auto& name:chain("before"))run(name,"before",{});
        const auto& around=chain("around");
        std::function<void(std::size_t)> descend=[&](std::size_t index){
            if(index<around.size())run(around[index],"around",[&]{descend(index+1);});
            else if(!chain("replace").empty())run(chain("replace").front(),"replace",{});
            else body();
        };
        if(required && !chain("replace").empty())fail("frame.phase","",key,"Result requires original");
        descend(0);
        if(required && !original)fail("frame.original","",key,"Original result required");
        for(auto& name:chain("after"))run(name,"after",{});
        access({{"op","complete"}}); // check without serializing large original results
        auto& hit=g.site_hits[key];
        if(hit.is_null())hit={{"count",std::uint64_t{0}},{"original",false}};
        ++hit.at("count").get_ref<std::uint64_t&>();
        hit["original"]=original;
        return true;
    }catch(const ModError& e){g.failed_sites[key]=e.diagnostic;}
    catch(const std::exception& e){g.failed_sites[key]={{"code","frame.failure"},{"field",key},{"message",e.what()}};}
    return false;
}
