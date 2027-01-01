#pragma once
#include "node_program.h"
#include "story_actions.h"
#include "story_dialogue.h"
#include "story_transactions.h"
#include "core/mods/dialogue_observation.h"
namespace pal4::story {
inline Condition Predicate(const Json& value){
    Fields(value,{"global","local","cmp","value"});
    Require(value.contains("global")!=value.contains("local"),"one condition operand required");
    Condition c;
    if(value.contains("global")){
        c.global=Integer(value.at("global"));
        Require(c.global>=0 && c.global<48,"invalid global");
    }else{
        c.local=Integer(value.at("local"));
        Require(c.local>0 && c.local<=65535,"invalid local");
    }
    c.cmp=Name(value.at("cmp"));c.value=Integer(value.at("value"));
    Require(c.cmp=="eq" || c.cmp=="ne" || c.cmp=="lt" || c.cmp=="ge","unknown comparison");
    return c;
}
inline Edit Selector(const Json& s,const Node& node){
    Fields(s,{"op","occurrence","count","expected","match"});
    auto name=Name(s.at("op"));
    auto sig=Describe(name,true);
    const bool symbolic=s.contains("match");
    Require(!symbolic || (s.at("match")=="unique" && !s.contains("occurrence") && !s.contains("count")),
            "unique literal selector cannot also specify an ordinal");
    int occurrence=symbolic?-1:Integer(s.at("occurrence")),count=symbolic?-1:Integer(s.at("count"));
    const auto& args=s.at("expected");
    Require((symbolic || (occurrence>=0 && occurrence<count && count<=65536)) && args.is_array() &&
            args.size()==sig.args.size(),"bad trigger anchor");
    for(std::size_t i=0;i<args.size();++i)(void)Equal(sig.args[i],args[i],args[i]);
    return {node.owner+":"+node.key,node.entry,name,sig,occurrence,count,args,args,{}};
}
struct Nodes : NodeProgram {
    std::map<std::string,std::size_t> targets;
    const Node& add(const std::string& owner,const std::string& key,const Json& doc){
        Fields(doc,{"format","module","entry","anchor","resumeAt","when","steps","mode","skipAnchor","afterNode",
                    "checkpointSchema","migrations"});
        Node n;
        n.owner=owner;n.key=key;
        n.module=Module(Name(doc.at("module")));n.entry=Name(doc.at("entry"));
        n.anchor=Selector(doc.at("anchor"),n);
        const auto mode=doc.value("mode",std::string("exclusive"));
        Require(mode=="chain" || mode=="before" || mode=="after" || mode=="around" || mode=="exclusive",
                "invalid story composition");
        n.chain=mode=="chain" || mode=="before" || mode=="after";
        if(n.chain)n.phase=mode=="after"?Node::Phase::after:Node::Phase::before;
        n.skipAnchor=doc.value("skipAnchor",false);
        Require(!n.skipAnchor || (!n.chain && !doc.contains("resumeAt")),"ambiguous skip");
        if(doc.contains("afterNode"))n.afterNode="story/nodes/"+Name(doc.at("afterNode"));
        Require(!n.chain || !doc.contains("resumeAt"),"append nodes cannot own a continuation");
        for(const auto& prior:entries)if(SameAnchor(n,prior))
            Require(n.chain || prior.chain,"exclusive story trigger "+n.module+"/"+n.entry+"/"+n.anchor.name+
                    ": "+prior.owner+"/"+prior.key+" vs "+owner+"/"+key+
                    "; disable one provider, select the same resource key, or use before/after");
        const auto target=n.module+"/"+n.entry+"/"+n.anchor.name+"#"+(n.anchor.occurrence<0?n.anchor.expected.dump():std::to_string(n.anchor.occurrence));
        auto [it,added]=targets.emplace(target,entries.size());
        if(!added){
            const auto& prior=entries.at(it->second);
            Require(n.anchor.count==prior.anchor.count &&
                    n.anchor.expected==prior.anchor.expected,
                    "exclusive or mismatched story trigger "+target+" "+prior.owner+" vs "+owner);
        }
        if(doc.contains("resumeAt"))n.resume=Selector(doc.at("resumeAt"),n);
        if(doc.contains("when")){
            const auto& when=doc.at("when");
            Require(when.is_array() && when.size()<=16,"bad condition list");
            for(const auto& c:when)n.conditions.push_back(Predicate(c));
        }
        const auto& steps=doc.at("steps");
        Require(entries.size()<64 && Integer(doc.at("format"))==1 && steps.is_array() &&
                !steps.empty() && steps.size()<=512,"invalid program budget");
        for(const auto& s:steps){
            const auto op=Name(s.at("op"));
            if(op=="dialogue" || op=="wait"){
                const bool talk=op=="dialogue";
                if(talk){
                    Fields(s,{"op","text","voice","portrait","left","speaker"});
                    if(s.contains("speaker"))(void)pal4::mods::dialogue::Parse(s.at("speaker"));
                    if(s.contains("portrait")){
                        auto key=Name(s.at("portrait"));
                        Require(key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")==key.npos,"invalid portrait key");
                        (void)s.at("left").get<bool>();
                    }else Require(!s.contains("left"),"missing portrait");
                    const auto text=s.at("text").get<std::string>();
                    Require(!text.empty() && text.size()<=2048 && text.find('\0')==text.npos,"invalid dialogue");
                    if(s.contains("voice"))Name(s.at("voice"));
                }else{
                    Fields(s,{"op","seconds"});
                    const auto& seconds=s.at("seconds");
                    Require(seconds.is_number() && seconds>=0.001 && seconds<=3600.,"invalid wait");
                }
            }else if(op=="choice"){
                ValidateChoice(s);
            }else if(op=="call"){
                Fields(s,{"op","name","args"});
                const auto fn=Name(s.at("name"));
                const auto sig=Describe(fn,true);
                // Only drive presentation, scoped party restoration and
                // transitions. No save/load, inventory or arbitrary writes.
                switch(sig.id){
                case 65:case 114:case 115:case 118:case 123:case 127:case 128:
                case 245:case 246:case 288:case 291:case 292:case 293:case 294:break;
                default:throw std::invalid_argument("not a presentation service "+fn);
                }
                const auto& args=s.at("args");
                Require(args.is_array() && args.size()==sig.args.size(),"bad call arguments");
                for(std::size_t i=0;i<args.size();++i){
                    if(sig.args[i]=='s' && !args[i].get_ref<const std::string&>().empty())Name(args[i]);
                    (void)Equal(sig.args[i],args[i],args[i]);
                }
            }else if(op=="camera"){
                Fields(s,{"op","shot","wait"});Name(s.at("shot"));(void)s.value("wait",true);
            }else if(op=="actor"){
                Fields(s,{"op","id","position","yaw","visible","clip","seconds","loop","opacity","wait"});
                Name(s.at("id"));
                if(s.contains("clip"))Name(s.at("clip"));
                if(s.value("wait",false))Require(s.contains("clip") && !s.value("loop",false) &&
                    s.value("seconds",0.)==0 && s.value("visible",true),"unbounded animation wait");
                if(s.contains("position")){
                    const auto& p=s.at("position");
                    Require(p.is_array() && p.size()==3,"bad actor position");
                    for(auto& v:p)Require(v.is_number() && std::abs(v.get<double>())<=1e7,"bad position");
                }
                Require(std::abs(s.value("yaw",0.))<=360 && s.value("seconds",0.)>=0 &&
                        s.value("seconds",0.)<=60 && s.value("opacity",1.)>=0 &&
                        s.value("opacity",1.)<=1,"bad actor cue");
                (void)s.value("loop",false);(void)s.value("visible",true);
            }else if(op=="room"){
                Fields(s,{"op","key"});Name(s.at("key"));
            }else if(op=="jump"){
                Fields(s,{"op","to"});Name(s.at("to"));
            }else if(op=="leave" || op=="resume" || op=="original"){
                Fields(s,{"op"});
            }else if(op=="battle"){
                Fields(s,{"op","key","world","party","participants","initialVitals","settlement",
                          "win","loss","escape","gameOver","bgm","camera","groundCamera","recoverWin"});
                ValidateEncounter(s);
                for(auto f:{"bgm","camera","groundCamera"})if(s.contains(f))Name(s.at(f));
                (void)s.value("gameOver",false);
                Name(s.at("key"));Require(Name(s.at("world")).size()<=16,"invalid world");
                (void)EncounterFormation(s);
                for(auto k:{"win","loss","escape"})Name(s.at(k));
            }else if(op=="await"){
                Fields(s,{"op","name","yes","no","limit","source","target","cancel"});
                ValidateAwait(s);
                Name(s.at("name"));Name(s.at("yes"));Name(s.at("no"));
                const auto ticks=Integer(s.at("limit"));
                Require(ticks>0 && ticks<=3600,"invalid await budget");
            }else if(op=="branch"){
                Fields(s,{"op","if","yes","no"});Predicate(s.at("if"));Name(s.at("yes"));Name(s.at("no"));
            }else if(op=="label" || op=="checkpoint"){
                Fields(s,{"op","name"});
                Require(n.labels.emplace(Name(s.at("name")),n.program.size()).second,"duplicate label");
            }else throw std::invalid_argument("unknown story operation "+op);
            n.program.push_back(s);
        }
        Require(steps.back().at("op")=="resume" || steps.back().at("op")=="original","missing terminal");
        for(std::size_t i=0;i<n.program.size();++i){
            const auto& s=n.program[i];
            if(s.at("op")=="choice")for(auto& item:s.at("options")){
                const auto j=n.labels.find(Name(item.at("to")));
                Require(j!=n.labels.end() && j->second>i,"missing or backward choice");
            }
            for(auto k:{"win","loss","escape","yes","no","to","cancel"})if(s.contains(k) &&
                (std::string_view(k)!="cancel" || s.at("op")=="await")){
                const auto j=n.labels.find(Name(s.at(k)));
                Require(j!=n.labels.end() && j->second>i,"missing or backward branch");
            }
        }
        ValidateWinRecovery(n);
        ValidateMigrations(n,doc);
        return entries.emplace_back(std::move(n));
    }
    void validateLinks()const{
        std::set<std::pair<std::string,std::string>> grants;
        for(const auto& entry:entries){
            for(const auto& step:entry.program)if(step.contains("settlement")){
                auto id=Name(step.at("settlement").at("ticket"));
                Require(grants.emplace(entry.owner,id).second,"duplicate settlement ticket "+entry.owner+"/"+id);
            }
            auto current=&entry;
            std::set<std::string> seen;
            while(!current->afterNode.empty()){
                Require(seen.insert(current->key).second,"cyclic afterNode "+entry.owner+"/"+entry.key);
                auto it=std::find_if(entries.begin(),entries.end(),[&](const auto& candidate){
                    return candidate.owner==entry.owner && candidate.key==current->afterNode &&
                        candidate.module==entry.module && candidate.entry==entry.entry;
                });
                Require(it!=entries.end(),"missing owner-local afterNode "+entry.owner+"/"+current->afterNode);
                Require(!SameAnchor(*it,*current) || it->phase<current->phase,
                        "afterNode must follow an earlier phase at a shared anchor");
                current=&*it;
            }
        }
    }
    bool targetsEntry(const std::string& m,const std::string& f)const{
        for(auto& n:entries)if(n.module==Module(m) && n.entry==f)return true;
        return false;
    }
};
}
