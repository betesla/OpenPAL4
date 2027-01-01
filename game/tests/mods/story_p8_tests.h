#pragma once
#include "core/combat/encounter_vitals.h"
#include "core/mods/story_cue.h"
#include "core/mods/story_nodes.h"
#include <array>

inline void test_story_p8(){
    using namespace pal4;
    using namespace pal4::story;
    auto bad=[](auto&& f){try{f();}catch(const std::exception&){return;}throw std::logic_error("P8 invalid case accepted");};
    struct Stat {int hp{},mp{};bool dead{};};
    struct Actor {std::array<std::uint32_t,84> current{};};
    std::array<Stat,4> original{{{11,7},{14,5},{9,6},{0,0,true}}};
    portable::EncounterVitals binding;
    for(auto outcome:{"loss","escape","error","cancel","reload","disable","win"}){
        binding.bind(original,std::array{1001u},true,true);
        for(unsigned i=0;i<3;i++){
            auto detached=original[i];
            Actor snapshot{};
            auto& w=snapshot.current;w[1]=99;w[3]=50;w[58]=detached.hp;w[60]=detached.mp;
            binding.initialize(&original[i],snapshot,detached);
            Require(detached.hp==(i?original[i].hp:99) && detached.mp==(i?original[i].mp:50) &&
                    w[58]==unsigned(detached.hp) && w[60]==unsigned(detached.mp),"encounter affected a bystander");
            detached.hp=1;
        }
        Require(original[0].hp==11 && original[1].mp==5 && original[2].hp==9,"mutated base vitals");
        binding={};
        auto untouched=original[0];Actor raw{};
        binding.initialize(&original[0],raw,untouched);
        Require(untouched.hp==11 && untouched.mp==7,"escaped encounter binding");
        auto grant=Json::parse(R"({"participants":[1001],"initialVitals":{"hp":"full","mp":"full"},
            "settlement":{"ticket":"guard","experience":72,"items":{"3012":1},"achievement":"cleared"}})");
        ValidateEncounter(grant);
        Json journal=Json::object();
        Require(Settle(journal,grant,"trial",outcome)==(std::string_view(outcome)=="win"),"wrong settlement result");
        if(!journal.empty()){
            auto copy=journal;
            Require(!Settle(journal,grant,"trial",outcome),"duplicate reward");
            grant["settlement"]["experience"]=42;
            bad([&]{Settle(journal,grant,"trial",outcome);});
            Require(copy==journal,"changed committed reward");
        }
        grant["initialVitals"]["hp"]="overwrite";
        bad([&]{ValidateEncounter(grant);});
        grant["party"]={1002};bad([&]{(void)Participants(grant);});
    }
    auto doc=Json::parse(R"({"format":1,"entry":"func2001","module":"M19",
        "anchor":{"op":"giAddCombatMonster","expected":[2573,1],"match":"unique"},"mode":"around",
        "steps":[{"op":"checkpoint","name":"door"},{"op":"dialogue","text":"first"},{"op":"resume"}]})");
    {
        auto recovery=doc;
        recovery["steps"]=Json::parse(R"([
          {"op":"checkpoint","name":"door"},
          {"op":"battle","key":"warden","world":"M04","participants":[1001],
           "settlement":{"ticket":"gate","experience":72},"recoverWin":{"from":"door","to":"after"},
           "win":"won","loss":"lost","escape":"lost"},
          {"op":"label","name":"lost"},{"op":"original"},
          {"op":"checkpoint","name":"after"},{"op":"label","name":"won"},{"op":"resume"}])");
        const auto n=Nodes{}.add("demo","story/nodes/room",recovery);
        auto j=Json::object();
        Require(RecoverWin(n,"door",j)=="door","checkpoint bypass without victory");
        bad([&]{(void)RecoverWin(n,"after",j);});
        for(auto status:{"loss","escape","cancel"}){
            (void)Settle(j,n.program[1],n.key,status);
            Require(RecoverWin(n,"door",j)=="door","failure skipped encounter");
        }
        Require(Settle(j,n.program[1],n.key,"win"),"missing victory");
        const auto once=j;
        Require(RecoverWin(n,"door",j)=="after" && RecoverWin(n,"after",j)=="after" &&
                j==once && !Settle(j,n.program[1],n.key,"win"),"victory replay");
        for(auto key:{"participants","node","effects"}){
            auto wrong=j;wrong["gate"][key]=nullptr;
            bad([&]{(void)RecoverWin(n,"door",wrong);});
        }
        for(auto name:{"door","won","missing"}){
            auto invalid=recovery;
            invalid["steps"][1]["recoverWin"]["to"]=name;
            bad([&]{Nodes{}.add("demo","story/nodes/room",invalid);});
        }
        auto duplicate=recovery;
        auto extra=duplicate.at("steps").at(1);extra.erase("recoverWin");
        duplicate["steps"].insert(duplicate["steps"].begin()+1,extra);
        bad([&]{Nodes{}.add("demo","story/nodes/room",duplicate);});
        recovery["steps"][1].erase("settlement");
        bad([&]{Nodes{}.add("demo","story/nodes/room",recovery);});
    }
    Nodes nodes;
    auto main=nodes.add("first","story/nodes/trial",doc);
    bad([&]{nodes.add("other","story/nodes/conflict",doc);});
    doc["mode"]="before";nodes.add("third","story/nodes/before",doc);
    doc["mode"]="after";auto after=nodes.add("second","story/nodes/after",doc);
    auto follow=after;follow.owner=main.owner;follow.afterNode=main.key;
    Completions receipts;
    receipts.finish(1,main,1,true);receipts.finish(1,after,2,true);
    Require(!receipts.consume(2,follow) && receipts.consume(1,follow) && !receipts.consume(1,follow),"receipt ownership");
    receipts.finish(1,main,3,true);receipts.finish(1,main,4,false);
    Require(!receipts.consume(1,follow),"failed replacement retained success");
    receipts.finish(1,main,5,true);receipts.prune([](auto){return false;});
    Require(receipts.ready.empty(),"retired context retained");
    doc["afterNode"]="missing";nodes.add("other","story/nodes/missing",doc);
    bad([&]{nodes.validateLinks();});doc.erase("afterNode");
    doc["mode"]="around";doc["steps"][1]["text"]="changed";
    Require(FlowHash(doc)==main.fingerprint,"dialogue edit broke checkpoint");
    std::string old(64,'a'),now(64,'b');
    Json row={{"label","door"},{"digest",old},{"story",61002},{"flow",main.fingerprint},{"schema",1}};
    Require(MatchCheckpoint(main,row,now,61002)=="door","lost compatible save");
    doc["checkpointSchema"]=2;
    auto next=Nodes{}.add("first","story/nodes/trial",doc);
    Require(MatchCheckpoint(next,row,now,61002).empty(),"silently migrated incompatible schema");
    doc["migrations"]=Json::array({{{"from",main.fingerprint},{"labels",{{"door","door"}}}}});
    next=Nodes{}.add("first","story/nodes/trial",doc);
    Require(MatchCheckpoint(next,row,now,61002)=="door" && MatchCheckpoint(next,row,now,61003).empty(),
            "wrong migration");
    doc["migrations"][0]["labels"]["door"]="unsafe";
    bad([&]{Nodes{}.add("first","story/nodes/trial",doc);});
    for(auto src:{"dialogue","event","battle","map","resource"}){
        Json s={{"source",src}};
        if(s.at("source")=="map")s["target"]="M10/10";
        if(s.at("source")=="battle")s["target"]="win";
        if(s.at("source")=="resource")s["target"]="story/rules";
        ValidateAwait(s);s["target"]="../x";
        bad([&]{ValidateAwait(s);});
    }
    StoryFocus(false);Require(!storyHasFocus,"focus");
    StoryFocus(true);cancelableStoryTicket=7;
    Require(CancelStoryWait() && !CancelStoryWait() && cancelledStoryTicket==7,"cancel ticket");
    cancelledStoryTicket=0;
}
