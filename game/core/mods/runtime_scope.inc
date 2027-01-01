// Generation-owned callbacks. ObjectGuard rolls back guest objects, commands,
// ticket completion and the event counter together, including pinned actions.
std::map<std::string,std::vector<std::pair<std::string,std::string>>> listeners;
Json inspect_scopes()const{
    Json rows=Json::array();
    if(objects)for(const auto& [id,s]:objects->scopes)
        rows.push_back({{"id",id},{"sequence",s.sequence},{"tickets",s.pending.size()}});
    return {{"generation",serial},{"listeners",listeners},{"active",rows}};
}
Json emit(const Json& req){
    const auto event=req.at("event").get<std::string>();
    const auto scope=req.at("scope").get<std::string>();
    const auto target=req.value("owner",std::string{});
    if(!object_name(scope) || !req.at("snapshot").is_object() || req.dump().size()>24576 ||
       (req.contains("generation") && req.at("generation")!=serial))
        fail("scope.invalid",target,event,"Invalid or stale operation");
    Json results=Json::object();
    if(auto it=listeners.find(event);it!=listeners.end())
    for(const auto& [owner,fn]:it->second){
        if(!target.empty() && owner!=target)continue;
        try{
            ObjectGuard guard(*this);
            const auto id=owner+":"+scope;
            ObjectBank::Scope state;
            if(objects && objects->scopes.contains(id))state=objects->scopes.at(id);
            else if(objects && objects->scopes.size()>=256)fail("scope.budget",owner,event,"Too many scopes");
            Json complete=Json::array();
            ++state.sequence;
            for(auto t=state.pending.begin();t!=state.pending.end();){
                if(t->second<=state.sequence){complete.push_back(t->first);t=state.pending.erase(t);}
                else ++t;
            }
            const Json input={{"event",event},{"scope",scope},{"generation",serial},
                {"sequence",state.sequence},{"state",state.data},{"completed",complete},{"snapshot",req.at("snapshot")}};
            trace.clear();
            auto reply=guest(owner).structured(fn,&input);
            auto invalid=[&]{fail("scope.commands",owner,event,"Invalid command batch from "+fn);};
            if(!reply.is_object())invalid();
            if(reply.contains("state")){
                state.data=reply.at("state");
                if(!component_value(state.data) || state.data.dump().size()>8192)invalid();
            }
            const auto cmds=reply.value("commands",Json::array());
            if(!cmds.is_array() || cmds.size()>64)invalid();
            Json result=Json::object();
            for(const auto& c:cmds){
                const auto op=c.at("op").get<std::string>();
                if(op=="story.cancel"){
                    if(event!="story.await" || target!=owner || !result.empty())invalid();
                    result["cancelled"]=true;
                }else if(op=="story.resume"){
                    if(event!="story.await" || target!=owner || !result.empty() ||
                       !c.at("branch").is_boolean())invalid();
                    result["branch"]=c.at("branch");
                }else{
                    const auto ticket=c.at("id").get<std::string>();
                    if(!object_name(ticket))invalid();
                    if(op=="cancel")state.pending.erase(ticket);
                    else if(op=="after"){
                        const auto& n=c.at("events");
                        if(!n.is_number_integer() || n<1 || n>65535 || state.pending.size()>=64 ||
                           !state.pending.emplace(ticket,state.sequence+n.get<unsigned>()).second)invalid();
                    }else invalid();
                }
            }
            result["completed"]=complete;
            result["sequence"]=state.sequence;
            write_objects().scopes[id]=std::move(state);
            record_activity(owner,"event",event,scope);
            if(reply.contains("state"))record_activity(owner,"scope.write",event,scope);
            results[owner]=std::move(result);
        }catch(const ModError& e){results[owner]={{"error",e.diagnostic}};}
         catch(const std::exception& e){results[owner]={{"error",{{"code","scope.invalid"},{"message",e.what()}}}};}
    }
    if(req.value("close",false) && objects)
        std::erase_if(write_objects().scopes,[&](const auto& row){
            return target.empty()?row.first.ends_with(":"+scope):row.first==target+":"+scope;
        });
    return {{"generation",serial},{"results",results}};
}
