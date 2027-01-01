#pragma once
#include "story_patch.h"
#if __has_include("core/combat/formation_rules.h")
#include "core/combat/formation_rules.h"
#else
#include "../combat/formation_rules.h"
#endif
#include <optional>

namespace pal4::story {
// A live chapter owns a single operation at a time. Events are delivered only
// to that instance; neither client tokens nor callbacks survive chapter changes.
enum class Operation {wait,dialogue,battle};
enum class Result : int {error=-2,cancelled=-1,lost=0,done=1,escaped=2};
struct Step {
    Operation kind{};
    double seconds{};
    std::string text,voice,world;
    int monster{};
    std::vector<std::uint32_t> party;
    std::string script()const {
        // Accepted text is always a single UTF-8 literal (no control bytes).
        if(kind==Operation::wait)return "void step(){giWait("+Json(seconds).dump()+");} void stop(){}";
        Require(kind==Operation::dialogue,"not a script operation");
        return "void step(){giTalk("+Json(text).dump()+","+Json(voice).dump()+");}";
    }
};
struct Action {
    std::string owner,key,start,cancel,receipt;
    std::vector<Step> steps;
};
class Actions {
    std::set<std::pair<std::string,std::string>> handlers;
public:
    std::vector<Action> entries;
    const Action& add(std::string owner,std::string key,const Json& doc) {
        Fields(doc,{"format","start","cancel","receipt","steps"});
        const auto& steps=doc.at("steps");
        Require(Integer(doc.at("format"))==1 && steps.is_array() && !steps.empty() &&
                steps.size()<=32 && entries.size()<32,"invalid action format or budget");
        Action a{owner,key,Name(doc.at("start")),Name(doc.at("cancel")),Name(doc.at("receipt")),{}};
        Require(handlers.emplace(owner,a.start).second && handlers.emplace(owner,a.cancel).second,
                "ambiguous UI action binding");
        for(const auto& item:steps){
            auto& step=a.steps.emplace_back();
            const auto& op=item.at("op");
            if(op=="wait"){
                Fields(item,{"op","seconds"});
                const auto& duration=item.at("seconds");
                Require(duration.is_number() && duration.get<double>()>=0.001 &&
                        duration.get<double>()<=3600.0,"invalid wait duration");
                step.seconds=duration.get<double>();
            }else if(op=="dialogue"){
                Fields(item,{"op","text","voice"});
                step.kind=Operation::dialogue;
                step.text=item.at("text").get<std::string>();
                if(item.contains("voice"))step.voice=Name(item.at("voice"));
                Require(!step.text.empty() && step.text.size()<=2048 &&
                        std::none_of(step.text.begin(),step.text.end(),[](unsigned char c){return c<32;}),
                        "invalid dialogue");
            }else if(op=="battle"){
                Fields(item,{"op","world","monster","party"});
                step.kind=Operation::battle;
                step.world=Name(item.at("world"));
                step.monster=Integer(item.at("monster"));
                Require(step.world.size()<=16 && step.monster>0,"invalid combat request");
                if(item.contains("party")){
                    const auto& party=item.at("party");
                    Require(party.is_array() && party.size()<=4,"invalid formation");
                    for(const auto& id:party)step.party.push_back(Integer(id));
                    portable::CombatFormationRules{std::uint32_t(step.party.size()),step.party}.Validate();
                }
            }else throw std::invalid_argument("unknown story action");
        }
        return entries.emplace_back(std::move(a));
    }
};

class Run {
    const Action* current_{};
    std::size_t index_{};
    std::uint64_t sequence_{},pending_{};
    bool cancelling_{};
public:
    const Action* current()const{return current_;}
    const Step& step()const{return current_->steps.at(index_);}
    std::uint64_t pending()const{return pending_;}
    bool cancelling()const{return cancelling_;}
    bool signal(const Actions& catalog,std::string_view owner,std::string_view handler,int value) {
        if(!value)return false; // policy veto
        if(current_) {
            if(current_->owner!=owner || current_->cancel!=handler)return false;
            cancelling_=true;
            return true;
        }
        for(const auto& a:catalog.entries)if(a.owner==owner && a.start==handler){
            current_=&a;index_=0;cancelling_=false;
            return true;
        }
        return false;
    }
    std::uint64_t dispatch() {
        Require(current_ && !pending_ && !cancelling_,"invalid action dispatch");
        return pending_=++sequence_;
    }
    // A null result means the sequence can continue, never that the step
    // should be reissued. An outstanding combat or dialogue is drained first.
    std::optional<Result> complete(std::uint64_t ticket,Result result) {
        Require(current_ && ticket==pending_ && (ticket || cancelling_ || result==Result::error),
                "stale action receipt");
        pending_=0;
        if(cancelling_)result=Result::cancelled;
        if(result==Result::done && ++index_<current_->steps.size())return {};
        current_=nullptr;cancelling_=false;
        return result;
    }
};

struct ActionSink {
    const Actions& catalog;
    Run& run;
    std::uint64_t revision;
};
inline thread_local ActionSink* sink{};
inline void Signal(std::uint64_t revision,std::string_view owner,std::string_view handler,int result) {
    if(sink && sink->revision==revision)sink->run.signal(sink->catalog,owner,handler,result);
}
}
