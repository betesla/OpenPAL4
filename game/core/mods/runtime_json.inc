// Structured public ABI. All mutable, portable state is held in the same
// checkpoint as object/component writes, not in a JS realm or Wasm pointer.
using JsonNext=std::function<Json(const Json&)>;
struct ServiceFrame {
    const std::string& owner;
    const std::string& slot;
    const Json* state;
    unsigned level;
    JsonNext next;
    bool used=false;
};
ServiceFrame* service_frame=nullptr;

void check_structured(const std::string& id,const std::string& api,const Json& offer) {
    for(const auto& [name,spec]:offer.at("structured").items()) {
        guest(id).structured(name,nullptr);
        if(!spec.contains("state"))continue;
        const auto& state=spec.at("state");
        const auto& version=offer.at("version").get_ref<const std::string&>();
        // Private data belongs to a signer/provider/method, not to the alias.
        // A new initial value is not a migration; changing the codec is.
        const auto abi=Json::array({version.substr(0,version.find('.')),spec.at("input"),spec.at("output"),
                                    state.at("version"),state.at("schema")}).dump();
        state_contracts[id+"/"+api+"::"+name]={id,sha256(abi)};
    }
}

Json service_context(const std::string& caller,const std::string& op,const Json& req) {
    auto* frame=service_frame;
    if(!ready || !frame || frame->level!=depth || caller.empty() || frame->owner!=caller)
        fail("service.context",caller,op,"Not in this method's active call");
    if(op=="service.next") {
        if(!frame->next || std::exchange(frame->used,true))
            fail("service.next",caller,op,"Only an around hook can continue once");
        return {{"result",frame->next(req.at("value"))}};
    }
    if(!frame->state)fail("service.state",caller,op,"Only a stateful provider owns state");
    if(op=="service.state.set") {
        const auto& value=req.at("value");
        if(!wire::accepts(frame->state->at("schema"),value) || value.dump().size()>16384)
            fail("service.state",caller,op,"Invalid state value");
        auto& bank=write_objects().service_state;
        if(!bank.contains(frame->slot) && bank.size()>=512)
            fail("service.state",caller,op,"State table full");
        bank[frame->slot]=value;
        record_activity(caller,"service.write",frame->slot);
    }
    if(objects && objects->service_state.contains(frame->slot))
        return {{"result",objects->service_state.at(frame->slot)}};
    return {{"result",frame->state->at("initial")}};
}

Json structured_dispatch(const std::string& id,const std::string& api,const std::string& name,
                         const Json& offer,const Json& request) {
    const auto& spec=offer.at("structured").at(name);
    const auto& in=spec.at("input");
    const auto& out=spec.at("output");
    const auto key="@service/"+api+"::"+name+"(json)->json";
    const auto slot=id+"/"+api+"::"+name;
    const auto& hooks=lock.at("hooks");
    const bool decorated=hooks.contains(key);
    Json reply={{"generation",serial},{"provider",id},{"version",offer.at("version")}};
    if(request.at("op")=="service.describe") {
        reply["target"]=key;
        reply["fingerprint"]=wire::fingerprint(key,spec);
        reply["contract"]=spec;
        reply["hooks"]=decorated?hooks.at(key):Json::object();
        return reply;
    }
    if(!request.contains("version") || !request.contains("value") ||
       (request.contains("fallback") && !request.at("fallback").is_boolean()))
        fail("request.invalid",id,key,"Expected version, value and optional boolean fallback");
    if(request.contains("fingerprint") && request.at("fingerprint")!=wire::fingerprint(key,spec))
        fail("service.schema",id,key,"Requested ABI does not match this provider");
    const auto& value=request.at("value");
    if(!wire::accepts(in,value)) fail("service.input",id,key,"Invalid request type or size");
    const auto& all=decorated?hooks.at(key):Json::object();
    static const Json empty=Json::array();
    auto chain=[&](const char* phase)->const Json& {return all.contains(phase)?all.at(phase):empty;};
    auto run=[&](const std::string& owner,const std::string& fn,const std::string& phase,
                 const Json& arg,const Json& resultType,JsonNext next)->Json {
        if(depth>=24 || trace.size()>=4096)
            fail("call.budget",owner,key,"Excessive service nesting");
        struct Scope {
            Generation& g;
            ServiceFrame* prior;
            ~Scope(){g.service_frame=prior;--g.depth;}
        } scope{*this,service_frame};
        ++depth;
        ServiceFrame frame{owner,slot,phase=="original" && spec.contains("state")?&spec.at("state"):nullptr,
                           depth,std::move(next)};
        service_frame=&frame;
        trace.push_back({{"target",key},{"phase",phase},{"handler",owner+"/"+fn}});
        auto result=guest(owner).structured(fn,&arg);
        if(!wire::accepts(resultType,result))
            fail("service.output",owner,key,"Result does not match the wire schema",{{"phase",phase}});
        return result;
    };
    bool provider_entered=false,clean_entry=false;
    const auto baseline=objects;
    std::shared_ptr<ObjectBank> committed;
    std::optional<Json> completed;
    auto original=[&](const Json& arg) {
        if(std::exchange(provider_entered,true))
            fail("service.next",id,key,"The provider may only run once");
        clean_entry=objects==baseline;
        auto result=run(id,name,"original",arg,out,{});
        // A subsequent hook can throw after the provider has performed
        // external work. Preserve this exact result and checkpoint, never retry.
        if(decorated && request.value("fallback",false)) {
            committed=objects;
            completed=result;
        }
        return result;
    };
    auto hook=[&](const Json& label,const char* phase,const Json& arg,const Json& type,JsonNext next) {
        const auto& full=label.get_ref<const std::string&>();
        const auto slash=full.find('/');
        return run(full.substr(0,slash),full.substr(slash+1),phase,arg,type,std::move(next));
    };
    std::function<Json(size_t,const Json&)> around=[&](size_t i,const Json& arg)->Json {
        if(!wire::accepts(in,arg)) fail("service.input",id,key,"Invalid continuation payload");
        const auto& list=chain("around");
        if(i<list.size())
            return hook(list.at(i),"around",arg,out,[&,i](const Json& x){return around(i+1,x);});
        const auto& replacements=chain("replace");
        return replacements.empty()?original(arg):hook(replacements.front(),"replace",arg,out,{});
    };
    const auto cursor=trace.size();
    reply["fallback"]=false;
    try {
        ObjectGuard attempt(*this);
        Json x=value;
        for(const auto& h:chain("before"))x=hook(h,"before",x,in,{});
        auto result=around(0,x);
        for(const auto& h:chain("after"))result=hook(h,"after",result,out,{});
        reply["result"]=std::move(result);
    } catch(const ModError& error) {
        if(!decorated || !request.value("fallback",false))throw;
        // If the provider failed, or saw mutations by a failing decorator,
        // there is no independent, valid provider commit to recover.
        if(provider_entered && (!completed || !clean_entry))throw;
        trace.erase(trace.begin()+cursor,trace.end());
        reply["fallback"]=true;
        reply["reason"]=error.diagnostic.at("code");
        if(completed) {
            objects=std::move(committed);
            reply["result"]=std::move(*completed);
            reply["fallbackStage"]="retained";
            trace.push_back({{"target",key},{"phase","retained"},{"handler",id+"/"+name}});
        } else {
            reply["result"]=original(value);
            reply["fallbackStage"]="direct";
        }
    }
    return reply;
}
