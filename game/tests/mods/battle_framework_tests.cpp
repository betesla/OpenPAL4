#include "battle_framework.h"
#include "battle_contract.h"
#include <iostream>
#include <stdexcept>

using namespace pal4::mods;
namespace {
using Cmd=BattleCommand;
using End=BattleOutcome;
constexpr auto rules=R"({"format":1,"schedule":"round","escape":true,"skills":[
    {"id":"fire","name":"Fire","target":"enemy","cost":5,"power":150,"status":"poison","duration":2},
    {"id":"mend","name":"Mend","target":"ally","cost":4,"power":100},
    {"id":"ice","name":"Ice","target":"enemy","cost":3,"power":50,"status":"stun"}]})";
std::vector<BattleUnit> actors(){
    return {{"hero","P",false,80,100,10,10,20,2,20,{}},{"foe","M",true,100,100,0,0,11,0,10,{}}};
}
int identity(std::string_view,int n){return n;}
void expect(bool result,const char* hint){if(!result)throw std::logic_error(hint);}
void reject(auto run){
    try{run();}catch(const std::exception&){return;}
    throw std::logic_error("expected rejection");
}
void extended(){
    constexpr auto config=R"({"format":1,"schedule":"round","positions":[120,70,100],
        "rating":[2,6,10],"skills":[
        {"id":"arc","name":"Arc","target":"enemy","cost":3,"link":{"skill":"wave","window":0,"cost":4}},
        {"id":"wave","name":"Wave","target":"enemy"},
        {"id":"up","name":"Up","target":"down"}]})";
    auto team=actors();
    auto ally=team.front();
    ally.id="guest";ally.speed=15;ally.skills={"wave"};
    team.push_back(ally);
    auto fallen=ally;fallen.id="last";fallen.hp=0;team.push_back(fallen);
    BattleFramework b(config,team,identity);
    expect(b.targets(Cmd::Skill,2)==std::vector<std::size_t>{3},"down target filtering");
    b.act({Cmd::Skill,1,0});
    expect(b.units()[0].mp==7 && b.units()[2].mp==6 && b.units()[1].hp==52 &&
           b.due(2)==1 && b.actor()==1,"linked synchronized cost and delay");
    b.act({Cmd::Attack,0});
    b.act({Cmd::Swap,2});
    expect(b.position(0)==1 && b.position(2)==0 && b.units()[0].id=="hero","swap changed identity");
    BattleFramework revive(config,team,identity);
    revive.act({Cmd::Skill,3,2});
    expect(revive.units()[3].hp>0 && revive.targets(Cmd::Skill,2).empty(),"revive");
    team[2].mp=0;
    BattleFramework denied(config,team,identity);
    reject([&]{denied.act({Cmd::Skill,1,0});});
    expect(denied.units()[0].mp==10 && denied.turn()==1,"invalid link leaked MP");
    team[2].mp=10;
    BattleFramework bad(config,team,[](auto op,int n){return op=="impact"?-1:n;});
    reject([&]{bad.act({Cmd::Skill,1,0});});
    expect(bad.units()[2].mp==10 && bad.due(2)==0 && bad.events().size()==1,"failed link advanced partner");
    team[1].hp=1;
    BattleFramework win(config,team,identity);
    win.act({Cmd::Skill,1,0});
    expect(win.rating()==4 && win.outcome()==End::Victory,"result strategy");
    reject([]{ParseBattleFramework(R"({"format":1,"skills":[],"rating":[2,1]})");});
}
void gameplay(){
    BattleFramework game(rules,actors(),identity);
    reject([&]{game.commit([](auto,const auto&){});});
    reject([&]{game.act({Cmd::Attack,0});});
    reject([&]{game.act({Cmd::Skill,0,0});});
    expect(game.turn()==1 && game.actor()==0 && game.events().size()==1,"bad command mutated combat");
    game.act({Cmd::Skill,1,0});
    expect(game.units()[1].hp==60 && game.units()[1].poison==1 && game.units()[0].mp==5,"poison or cost");
    game.auto_turn();
    expect(game.units()[0].hp==70,"enemy command");
    game.act({Cmd::Guard,0});
    game.auto_turn();
    expect(game.units()[0].hp==65 && !game.units()[0].guarding && game.units()[1].hp==50,"guard expiry");
    game.act({Cmd::Skill,0,1});
    expect(game.units()[0].hp==85,"healing");
    game.auto_turn();
    reject([&]{game.act({Cmd::Skill,1,0});});
    while(game.outcome()==End::Playing)game.auto_turn();
    expect(game.outcome()==End::Victory && game.units()[1].hp==0,"victory");
    int count=0;
    game.commit([&](auto result,const auto& units){expect(result==End::Victory && units[0].mp==1,"settlement");++count;});
    reject([&]{game.commit([&](auto,const auto&){++count;});});
    reject([&]{game.auto_turn();});
    expect(count==1 && game.committed(),"repeated settlement");
    BattleFramework retreat(rules,actors(),identity);
    retreat.act({Cmd::Escape,0});
    expect(retreat.outcome()==End::Escape,"escape");
    BattleFramework stun(rules,actors(),identity);
    stun.act({Cmd::Skill,1,2});
    expect(stun.actor()==0 && stun.turn()==3 && stun.units()[1].stun==0,"stun skip");
    auto party=actors();
    party.push_back({"extra:role","Extra",false,25,25,20,20,10,1,50,{"mend"}});
    BattleFramework dynamic(rules,party,identity);
    expect(dynamic.actor()==2 && dynamic.targets(Cmd::Skill,0).empty() &&
           dynamic.targets(Cmd::Skill,1).size()==2,"extra party or learned skill filter");
}
void policy(){
    auto roster=actors();
    BattleFramework ai(rules,roster,[](std::string_view method,int value){
        if(method=="initiative")return 100-value;
        if(method=="impact")return 999;
        return value;
    });
    ai.auto_turn();
    expect(ai.outcome()==End::Defeat && !ai.units()[0].hp,"provider initiative and damage");
    BattleFramework denied(rules,roster,[](std::string_view k,int n){return k=="settle"?0:n;});
    denied.act({Cmd::Escape,0});
    int writes=0;
    reject([&]{denied.commit([&](auto,const auto&){++writes;});});
    expect(!writes && !denied.committed(),"veto changed world");
    BattleFramework failing(rules,roster,[](std::string_view k,int n){return k=="impact"?-1:n;});
    reject([&]{failing.act({Cmd::Skill,1,0});});
    expect(failing.turn()==1 && failing.units()[0].mp==10 && failing.events().size()==1,"command rollback");
    BattleFramework bounded(R"({"format":1,"maxTurns":1,"skills":[]})",roster,identity);
    reject([&]{bounded.auto_turn();});
    expect(bounded.turn()==1 && bounded.units()[1].hp==100,"budget rollback");
    BattleFramework timeline(R"({"format":1,"skills":[]})",roster,identity);
    timeline.auto_turn();
    expect(timeline.actor()==0,"timeline ordering");
    reject([&]{timeline.act({Cmd::Escape,0});});
    BattleFramework pick(rules,roster,[](std::string_view k,int n){return k=="choose"?1:n;});
    pick.auto_turn();
    expect(pick.units()[0].mp==5,"AI skill selection");
    auto options=Json::parse(rules);
    options["tactical"]=true;
    roster.push_back({"second","M2",true,120,120,0,0,10,0,5,{}});
    BattleFramework tactical(options.dump(),roster,[](std::string_view k,int n){
        if(k!="choose")return n;
        if(n&(1<<14))return -1;
        expect((n&127)==80 && (n>>22)==2,"AI context");
        return (3<<8)|1;
    });
    tactical.auto_turn();
    expect(tactical.units()[2].hp==90 && tactical.units()[1].hp==100,"AI explicit target");
    tactical.auto_turn();
    expect(tactical.units()[1].guarding,"AI guard");
}
constexpr auto enhanced=R"({"format":1,"schedule":"round","ai":"decide","escape":true,
  "effects":[
    {"id":"bleed","hp":-3,"attack":-2,"maxStacks":2,"duration":2},
    {"id":"ward","defense":2,"reflect":50,"dispellable":false},
    {"id":"root","skip":true},
    {"id":"riposte","trigger":"hurt","hp":-1000,"duration":2},
    {"id":"drain","trigger":"end","mp":-2}],
  "skills":[
    {"id":"cut","name":"Cut","target":"enemy","effectOnly":true,"apply":["bleed"]},
    {"id":"clean","name":"Clean","target":"self","effectOnly":true,"dispel":["ward","bleed"]},
    {"id":"shield","name":"Shield","target":"self","effectOnly":true,"apply":["ward","drain"]},
    {"id":"lock","name":"Lock","target":"enemy","effectOnly":true,"apply":["root"]},
    {"id":"risk","name":"Risk","target":"enemy","effectOnly":true,"apply":["riposte"]}]})";
void statuses(){
    BattleFramework b(enhanced,actors(),identity);
    const auto has=[&](std::string_view kind){
        for(const auto& e:b.events())if(e.kind==kind)return true;
        return false;
    };
    b.act({Cmd::Skill,1,0});
    auto snapshot=Json::parse(b.snapshot());
    expect(snapshot["units"][1]["attack"]==9 && b.units()[1].hp==97,"start tick or modifier");
    b.act({Cmd::Guard,1});
    b.act({Cmd::Skill,1,0});
    const auto& e=b.units()[1].effects.at(0);
    expect(e.remaining==2 && e.stacks==2 && e.source==0 && b.units()[1].hp==91 && has("stack.bleed"),"stack refresh");
    b.act({Cmd::Skill,1,1});
    expect(has("dispel.bleed") && b.units()[1].effects.empty(),"cleanse");
    b.act({Cmd::Skill,0,2});
    expect(b.units()[0].mp==8,"end trigger");
    b.act({Cmd::Attack,0});
    expect(b.units()[0].hp==71 && b.units()[1].hp==87 && has("reflect.ward"),"defense / reflection");
    b.act({Cmd::Skill,0,1});
    expect(has("resist.ward") && has("expire.ward") && b.units()[0].effects.empty(),"resist then expire");
    b.act({Cmd::Guard,1});
    b.act({Cmd::Skill,1,3});
    expect(b.actor()==0 && has("skip.root") && has("expire.root"),"forced pass");
    b.act({Cmd::Skill,1,4});b.act({Cmd::Guard,1});b.act({Cmd::Attack,1});
    expect(has("clear.riposte") && b.outcome()==End::Victory,"death cleared effects");

    auto invalid=Json::parse(enhanced);
    invalid["effects"][0]["maxStacks"]=0;
    reject([&]{ParseBattleFramework(invalid.dump());});
    invalid=Json::parse(enhanced);
    invalid["skills"][0]["apply"]={"absent"};
    reject([&]{ParseBattleFramework(invalid.dump());});
    auto bounded=Json::parse(enhanced);bounded["maxTurns"]=1;
    BattleFramework rollback(bounded.dump(),actors(),identity);
    const auto before=rollback.snapshot();
    reject([&]{rollback.act({Cmd::Skill,1,0});});
    expect(rollback.snapshot()==before,"rolled back command mutated state");
}
void snapshot_ai(){
    BattleFramework b(enhanced,actors(),identity);
    reject([&]{b.auto_turn();});
    auto invalid=[&](std::string result){
        b.set_decision([&](auto,auto){return result;},false);
        const auto before=b.snapshot();
        reject([&]{b.auto_turn();});
        expect(before==b.snapshot(),"invalid AI mutated battle");
    };
    invalid(R"({"turn":2,"actor":0,"target":1,"command":"attack"})");
    invalid(R"({"turn":1,"actor":1,"target":1,"command":"attack"})");
    invalid(R"({"turn":1,"actor":0,"target":0,"command":"escape"})");
    invalid(R"({"turn":1,"actor":0,"target":0,"command":"attack"})");
    invalid(R"({"turn":1,"actor":0,"target":1,"command":"skill","skill":"absent"})");
    invalid(R"({"turn":1,"actor":0,"target":1,"command":"attack","hp":5})");
    b.set_decision([](std::string_view handler,std::string_view bytes){
        const auto snap=Json::parse(bytes);
        expect(handler=="decide" && snap.at("units").size()==2 && snap.at("actor")==0 &&
               snap.at("skills").at(0).at("targets")==Json::array({1}) && snap.at("escape")==false,"bad AI snapshot");
        return R"({"turn":1,"actor":0,"command":"skill","target":1,"skill":"cut"})";
    },false);
    b.auto_turn();
    expect(b.actor()==1 && b.units()[1].hp==97,"AI action not applied");
}
void contract(){
    reject([]{ParseBattleFramework(R"({"format":1,"format":1,"skills":[]})");});
    reject([]{ParseBattleFramework(R"({"format":1,"skills":[],"pointer":56})");});
    reject([]{ParseBattleFramework(R"({"format":1,"skills":[{"id":"x","target":"raw","name":"x"}]})");});
    Library files;
    auto& package=files["rules"];
    package.verified_signer="signed";
    package.manifest["digest"]="digest";
    package.manifest["provides"]["battle.framework"]={{"version","1.0.0"},{"methods",{"initiative","choose","impact","settle"}}};
    package.manifest["resources"]["battle/framework"]="content/rules.json";
    package.files["content/rules.json"]=rules;
    Json lock={{"providers",Json::object()},{"resources",Json::object()}};
    ValidateBattleFramework(lock,files);
    lock["providers"]["battle.framework"]={"rules"};
    reject([&]{ValidateBattleFramework(lock,files);});
    lock["packages"]["rules"]["digest"]="digest";
    lock["resources"]["battle/framework"]="rules";
    ValidateBattleFramework(lock,files);
    package.files["content/rules.json"]=enhanced;
    reject([&]{ValidateBattleFramework(lock,files);});
    package.manifest["provides"]["battle.framework"]["structured"]["decide"]={{"input","json"},{"output","json"}};
    ValidateBattleFramework(lock,files);
    lock["resources"]["battle/framework"]="other";
    reject([&]{ValidateBattleFramework(lock,files);});
    lock["resources"]["battle/framework"]="rules";
    package.verified_signer.clear();
    reject([&]{ValidateBattleFramework(lock,files);});
    package.verified_signer="signed";
    package.manifest["provides"]["battle.framework"]["methods"]={"impact"};
    reject([&]{ValidateBattleFramework(lock,files);});
}
}
int main()try{
    gameplay();policy();contract();extended();statuses();snapshot_ai();
    std::cout<<"battle framework contracts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
