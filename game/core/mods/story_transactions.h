#pragma once
#include "node_program.h"
#include "story_actions.h"
#include "../../../launcher/core/integrity/data_sha256.h"
#include <tuple>

namespace pal4::story {
inline const Json& Participants(const Json& s){
    Require(s.contains("party")!=s.contains("participants"),"expected one encounter participant list");
    return s.at(s.contains("party")?"party":"participants");
}
inline portable::CombatLineup EncounterFormation(const Json& s){
    const auto& party=Participants(s);
    Require(party.is_array() && !party.empty() && party.size()<=6,"bad battle party");
    portable::CombatLineup result;
    result.limit=static_cast<std::uint32_t>(party.size());
    for(const auto& role:party){
        if(role.is_string())result.guests.push_back(role.get<std::string>());
        else {
            Require(result.guests.empty(),"base seats must precede guests");
            result.temporary_roles.push_back(Integer(role));
        }
    }
    result.Validate();
    return result;
}
inline void ValidateEncounter(const Json& s){
    if(s.contains("initialVitals")){
        const auto& v=s.at("initialVitals");Fields(v,{"hp","mp"});
        for(auto& mode:v)Require(mode=="full" || mode=="inherit","initial vitals must be full or inherit");
    }
    if(!s.contains("settlement"))return;
    const auto& grant=s.at("settlement");
    Fields(grant,{"ticket","experience","items","achievement"});
    Name(grant.at("ticket"));
    Require(grant.size()>=2,"empty encounter settlement");
    if(grant.contains("experience"))Require(Integer(grant.at("experience"))>0,"invalid encounter experience");
    if(grant.contains("achievement"))Name(grant.at("achievement"));
    if(grant.contains("items")){
        const auto& items=grant.at("items");
        Require(items.is_object() && !items.empty() && items.size()<=64,"bad encounter items");
        for(auto& [key,value]:items.items()){
            Require(!key.empty() && key.size()<=9 && key[0]!='0' &&
                    key.find_first_not_of("0123456789")==key.npos && Integer(value)>0 &&
                    Integer(value)<=9999,"invalid encounter item");
        }
    }
}
// The journal, not guest state, is authoritative. A replay with modified
// effects is not the same purchase/award and must not overwrite its receipt.
inline bool Settle(Json& journal,const Json& step,std::string_view node,std::string_view result){
    if(result!="win" || !step.contains("settlement"))return false;
    const auto& effects=step.at("settlement");
    const auto ticket=Name(effects.at("ticket"));
    Json receipt={{"node",node},{"participants",Participants(step)},{"effects",effects}};
    Require(journal.is_object(),"invalid encounter journal");
    if(auto it=journal.find(ticket);it!=journal.end()){
        Require(*it==receipt,"encounter ticket reused with different effects");return false;
    }
    Require(journal.size()<1024,"encounter receipt limit");
    journal[ticket]=std::move(receipt);
    return true;
}

// A cold node can rebuild its victory tableau without persisting a scene,
// actor handle, script PC or a second copy of the settlement. The authority
// remains the original atomic (checkpoint + owner journal) save archive.
inline void ValidateWinRecovery(const Node& n){
    if(std::none_of(n.program.begin(),n.program.end(),[](const auto& s){return s.contains("recoverWin");}))return;
    std::set<std::string> used;
    std::map<std::string,std::size_t> tickets;
    for(const auto& s:n.program)
        if(s.contains("settlement"))++tickets[Name(s.at("settlement").at("ticket"))];
    for(std::size_t i=0;i<n.program.size();++i){
        const auto& step=n.program[i];
        if(!step.contains("recoverWin"))continue;
        Require(step.at("op")=="battle" && step.contains("settlement"),"recovery requires encounter settlement");
        Require(tickets.at(Name(step.at("settlement").at("ticket")))==1,"ambiguous victory ticket");
        const auto& jump=step.at("recoverWin");
        Fields(jump,{"from","to"});
        for(auto key:{"from","to"}){
            const auto label=Name(jump.at(key));
            const auto it=n.labels.find(label);
            Require(it!=n.labels.end() && n.program.at(it->second).at("op")=="checkpoint" &&
                    (std::string_view(key)=="from" ? it->second<i : it->second>i) && used.insert(label).second,
                    "ambiguous or unsafe victory checkpoint");
        }
    }
}

inline std::string RecoverWin(const Node& n,const std::string& label,const Json& journal){
    Require(journal.is_object(),"invalid encounter journal");
    for(const auto& step:n.program){
        if(!step.contains("recoverWin"))continue;
        const auto& jump=step.at("recoverWin");
        if(jump.at("from")!=label && jump.at("to")!=label)continue;
        auto expected=Json::object();
        (void)Settle(expected,step,n.key,"win");
        const auto ticket=Name(step.at("settlement").at("ticket"));
        auto found=journal.find(ticket);
        if(found==journal.end()){
            Require(jump.at("from")==label,"victory checkpoint without receipt");
            return label;
        }
        Require(*found==expected.at(ticket),"incompatible encounter receipt");
        return Name(jump.at("to"));
    }
    return label;
}

inline void ValidateAwait(const Json& s){
    const auto type=s.value("source","event");
    const auto target=s.value("target","");
    Require(type=="event" || type=="battle" || type=="map" || type=="resource" || type=="dialogue",
            "unknown story wait source");
    Require(target.size()<=192 && target.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")==target.npos &&
        target.find("..")==target.npos,"invalid story wait target");
    if(type=="resource" || type=="map")Require(!target.empty(),"missing wait target");
    if(type=="map")Require(std::count(target.begin(),target.end(),'/')==1 &&
                 target.front()!='/' && target.back()!='/',"expected map/room");
    if(type=="battle")Require(target=="win" || target=="loss" || target=="escape","expected battle outcome");
    if(type=="dialogue" || type=="event")Require(target.empty(),"unexpected wait target");
}
inline bool Fingerprint(const std::string& s){
    return s.size()==64 && s.find_first_not_of("0123456789abcdef")==s.npos;
}
inline std::string FlowHash(Json doc){
    // Executable selection, dependency references, branch targets and their
    // order matter. Presentation edits and publisher metadata do not.
    doc.erase("migrations");
    for(auto& step:doc.at("steps")){
        const auto& op=step.at("op");
        if(op=="dialogue"){for(auto key:{"text","voice","portrait","left","speaker"})step.erase(key);}
        if(op=="wait")step.erase("seconds");
        if(op=="choice"){
            step.erase("question");
            for(auto& option:step.at("options"))option.erase("text");
        }
    }
    auto bytes=doc.dump();
    launcher::DataSha256 hash;
    hash.Update(bytes.data(),bytes.size());return hash.Finish();
}
inline void ValidateMigrations(Node& n,const Json& doc){
    const int version=doc.contains("checkpointSchema")?Integer(doc.at("checkpointSchema")):1;
    Require(version>0,"invalid checkpoint schema");
    n.checkpointSchema=unsigned(version);
    n.fingerprint=FlowHash(doc);
    if(!doc.contains("migrations"))return;
    n.migrations=doc.at("migrations");
    Require(n.migrations.is_array() && n.migrations.size()<=32,"invalid checkpoint migrations");
    std::set<std::string> keys;
    for(const auto& rule:n.migrations){
        Fields(rule,{"from","labels"});
        const auto hash=rule.at("from").get<std::string>();
        Require(Fingerprint(hash) && keys.insert(hash).second,"ambiguous migration source");
        const auto& labels=rule.at("labels");
        Require(labels.is_object() && !labels.empty() && labels.size()<=64,"invalid migration labels");
        for(const auto& [from,to]:labels.items()){
            Name(from);
            auto found=n.labels.find(Name(to));
            Require(found!=n.labels.end() && n.program.at(found->second).at("op")=="checkpoint",
                    "migration must target a safe checkpoint");
        }
    }
}
inline std::string MatchCheckpoint(const Node& n,const Json& row,const std::string& digest,int start){
    Fields(row,{"story","label","digest","flow","schema","dependency","wait"});
    if(Integer(row.at("story"))!=start)return {};
    auto label=Name(row.at("label"));
    const auto prior=row.at("digest").get<std::string>();
    const auto hash=row.value("flow",prior);
    Require(Fingerprint(prior) && Fingerprint(hash),"invalid checkpoint identity");
    const auto version=row.contains("schema")?Integer(row.at("schema")):1;
    if((row.contains("flow")?n.fingerprint==hash:prior==digest) && version==int(n.checkpointSchema))return label;
    for(const auto& m:n.migrations)if(m.at("from")==hash && m.at("labels").contains(label))
        return Name(m.at("labels").at(label));
    return {};
}

// Invocation identity is scoped to one loaded chapter, never a native
// pointer. A second unrelated node cannot overwrite an earlier receipt.
struct Completions {
    using Key=std::tuple<std::uint64_t,std::string,std::string>;
    std::map<Key,std::uint64_t> ready;
    void finish(std::uint64_t context,const Node& n,std::uint64_t invocation,bool success){
        Key key{context,n.owner,n.key};
        if(success)ready[key]=invocation;
        else ready.erase(key);
    }
    bool consume(std::uint64_t context,const Node& n){
        return n.afterNode.empty() || ready.erase(Key{context,n.owner,n.afterNode})!=0;
    }
    template<class Live>void prune(Live alive){
        std::erase_if(ready,[&](const auto& entry){return !alive(std::get<0>(entry.first));});
    }
};
}
