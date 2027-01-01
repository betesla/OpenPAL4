// Included in Runtime::Generation. A generation owns both the resolved providers
// and the interception chain. An old generation never points at a new guest.
static std::string service_key(const std::string& api,const std::string& method) {
    return "@service/"+api+"::"+method+"(i32)->i32";
}

void check_batch_handlers() {
    auto& registered=keys["@service"];
    for (const auto& [api,providers]:lock.at("providers").items()) {
        for (const auto& provider:providers) {
            const auto id=provider.get<std::string>();
            const auto& offer=files->at(id).manifest.at("provides").at(api);
            if (offer.contains("structured")) check_structured(id,api,offer);
            if (!offer.contains("methods")) continue;
            for (const auto& name:offer.at("methods")) {
                const auto method=name.get<std::string>();
                const auto key=service_key(api,method);
                registered.insert(key);
                const bool batch=offer.contains("batches") && offer.at("batches").contains(method);
                if (batch || lock.at("hooks").contains(key)) guest(id).check_i32_handler(method);
                if (batch) guest(id).batch(offer.at("batches").at(method).get<std::string>(),{});
            }
        }
    }
}

static int32_t service_arg(const Json& n) {
    if (!n.is_number_integer() || (n.is_number_unsigned() ? n.get<uint64_t>()>INT32_MAX :
        (n.get<int64_t>()<INT32_MIN || n.get<int64_t>()>INT32_MAX)))
        fail("request.invalid","","value","Expected i32");
    return n.get<int32_t>();
}

Json services_dispatch(const std::string& caller,const Json& request) {
    ObjectGuard guard(*this);
    const bool host=caller.empty();
    if (host) trace.clear();
    const auto op=request.at("op").get<std::string>();
    if (op=="service.next" || op=="service.state.get" || op=="service.state.set")
        return service_context(caller,op,request);
    if (op!="service.call" && op!="service.batch" && op!="service.describe" && op!="service.json")
        fail("request.invalid",caller,"op","Unknown service operation");
    const auto api=request.at("api").get<std::string>();
    const auto method=request.at("handler").get<std::string>();
    auto id=request.value("owner",std::string{});
    const auto& providers=lock.at("providers");
    const auto binding=services.find({caller,api});
    if (!ready || !providers.contains(api) || (!host && binding==services.end()))
        fail("service.unavailable",caller,api,"No bound interface");
    const auto& selected=providers.at(api);
    if (id.empty()) {
        if (!host && binding->second.size()==1) id=*binding->second.begin();
        else if (host && selected.size()==1) id=selected.front().get<std::string>();
    }
    if (id.empty() || std::find(selected.begin(),selected.end(),id)==selected.end() ||
        (!host && !binding->second.contains(id)))
        fail("service.unavailable",caller,api,"Specify one compatible selected provider",{{"owner",id}});
    const auto& offer=files->at(id).manifest.at("provides").at(api);
    const auto version=request.value("version",std::string{});
    if (request.contains("version") && (!valid_range(version) || !matches(offer.at("version").get<std::string>(),version)))
        fail("service.unavailable",caller,api,"Incompatible provider version");
    const bool structured=offer.contains("structured") && offer.at("structured").contains(method);
    if (op=="service.json" || (op=="service.describe" && structured)) {
        if (!structured)fail("service.method",id,api,"No such structured method",{{"method",method}});
        auto response=structured_dispatch(id,api,method,offer,request);
        record_activity(id,"service",api,method);
        if (host) response["trace"]=trace;
        return response;
    }
    if (!offer.contains("methods") || (host && !request.contains("version") &&
        !matches(offer.at("version").get<std::string>(),"^1.0.0")) ||
        std::find(offer.at("methods").begin(),offer.at("methods").end(),method)==offer.at("methods").end())
        fail("service.method",id,api,"No such exported method",{{"method",method}});
    const auto key=service_key(api,method);
    const bool hooked=lock.at("hooks").contains(key);
    Json reply={{"generation",serial},{"provider",id}};
    if (op=="service.describe") {
        reply["offer"]=offer;
        reply["target"]=key;
        reply["fingerprint"]=sha256("pal4.service.v1:"+key);
        reply["hooks"]=hooked?lock.at("hooks").at(key):Json::object();
        return reply;
    }
    if (host || op=="service.batch") guest(id).check_i32_handler(method);
    const Next body=[&](int32_t x){return invoke(id,method,x);};
    auto scalar=[&](int32_t x){
        return hooked ? intercept("@service",key,x,body) : body(x);
    };
    Json row={{"interface",api},{"provider",id},{"method",method}};
    if (op=="service.call") {
        const auto value=service_arg(request.at("value"));
        const auto result=scalar(value);
        row["input"]=value;
        row["result"]=result;
        reply["result"]=result;
    } else {
        const auto& input=request.at("values");
        const auto mode=request.value("mode","batch");
        if (!input.is_array() || input.empty() || input.size()>4096 ||
            (mode!="batch" && mode!="scalar"))
            fail("request.invalid",caller,"values","Expected 1..4096 i32 slots and batch or scalar mode");
        std::vector<int32_t> values;
        values.reserve(input.size());
        for (const auto& n:input) values.push_back(service_arg(n));
        // Never skip public decorators or the provider's private instrumentation.
        bool fast=mode=="batch" && !hooked &&
                  offer.contains("batches") && offer.at("batches").contains(method);
        if (fast) for (const auto& [target,chain]:lock.at("hooks").items())
            if (target.starts_with(id+"/")) {fast=false; break;}
        using Clock=std::chrono::steady_clock;
        const auto start=Clock::now();
        if (fast) {
            if (depth>=24 || trace.size()>=4096)
                fail("call.budget",id,method,"Batch exceeded the synchronous budget");
            struct Scope { unsigned& n; ~Scope(){--n;} } scope{depth};
            ++depth;
            guest(id).batch(offer.at("batches").at(method).get<std::string>(),values);
        } else {
            // Trace the batch as a single event, not thousands of per-item chains.
            const auto base=trace.size();
            for (auto& value:values) {
                value=scalar(value);
                if (trace.size()>base) trace.erase(trace.begin()+base,trace.end());
            }
        }
        const auto elapsed=Clock::now()-start;
        row["mode"]=fast?"batch":"scalar";
        row["calls"]=fast?1:values.size();
        row["count"]=values.size();
        reply["mode"]=row.at("mode");
        reply["calls"]=row.at("calls");
        reply["elapsedNs"]=std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
        reply["result"]=values;
    }
    if (trace.size()>=4096) fail("call.budget",id,method,"Excessive service callbacks");
    trace.push_back(std::move(row));
    if (host) reply["trace"]=trace;
    return reply;
}

int32_t service(const std::string& caller,const std::string& api,const std::string& method,
                int32_t value,const std::string& selected) {
    return services_dispatch(caller,{{"op","service.call"},{"api",api},{"owner",selected},
        {"handler",method},{"value",value}}).at("result").get<int32_t>();
}
