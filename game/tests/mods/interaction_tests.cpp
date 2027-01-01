#include "core/mods/interaction_contract.h"
#include "core/saves/vital_projection.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::mods;
namespace i=pal4::interaction;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("interaction assertion");}
template<class F>void reject(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("accepted invalid command");
}
void projectionTest(){
    using namespace pal4::portable;
    VitalProjection p;
    p.owner={"example","trusted"};
    VitalProjection::Party native{};
    native[0]={1,100,90,10,2,90}; // only HP belongs to the intervention
    native[1]={2,60,30,60,0,1};   // only MP
    native[2]={3,20,20,10,1,5};   // not in the current roster
    auto live=native;
    p.reserve(native,3);
    live[0].health=100;live[0].condition=0;live[1].mana=30;
    check(p.base(live)==native);
    SaveLayers head=AdvanceSaveLayers({},"a");
    SaveLayer unknown{"offline","x","future",42,{}, {std::byte{9}}};
    head.layers.push_back(unknown);
    SaveLayer sibling{"example","trusted","wallet/2",4,{}, {std::byte{17}}};
    head.layers.push_back(records::Pack({{records::wallet,sibling}}));
    p.stage(head,live);
    const std::vector<std::byte> raw{std::byte{7},std::byte{5}};
    const auto bytes=EncodeLayerArchive(head,raw);
    const auto read=DecodeLayerArchive(bytes);
    check(read.state==head && std::equal(read.base.begin(),read.base.end(),raw.begin(),raw.end()));
    check(head.layers[0]==unknown && records::Open(head.layers[1]).at(records::wallet)==sibling);
    const auto first=head;
    p.settle(live,3); // same unconditional refill as vanilla map leave
    check(!p.active() && p.base(live)==live);
    VitalProjection resumed;resumed.owner=p.owner;
    auto actual=native;
    check(resumed.restore(read.state,actual) && actual==live);
    actual[0].health=45;actual[0].mana=64;actual[1].health=51;actual[1].mana=22;
    auto separate=resumed.base(actual);
    check(separate[0].health==10 && separate[0].condition==2 && separate[0].mana==64);
    check(separate[1].health==51 && separate[1].mana==1 && separate[2]==native[2]);
    head=AdvanceSaveLayers(head,"b");resumed.stage(head,actual);
    VitalProjection reopened;reopened.owner=p.owner;
    auto reloaded=separate;
    check(reopened.restore(head,reloaded) && reloaded==actual && reopened.base(reloaded)==separate);
    // No inferred damage/healing delta; membership changes never discharge a claim.
    reopened.settle(reloaded,0);check(reopened.active());
    auto wrong=reloaded;wrong[0].role=9;
    reject([&]{(void)reopened.base(wrong);});
    auto shrunk=reloaded;shrunk[0].healthMax=shrunk[0].health=6;
    check(reopened.base(shrunk)[0].health==6);
    VitalProjection stale;stale.owner=p.owner;
    auto wrongBase=native;wrongBase[1].mana++;
    auto pristine=wrongBase;
    reject([&]{stale.restore(first,wrongBase);});
    check(pristine==wrongBase && !stale.active());
    auto foreign=stale;foreign.owner.signer="other";
    reject([&]{foreign.restore(first,native);});
    auto future=first;
    auto dir=records::Open(future.layers[1]);
    dir[VitalProjection::key()].schema=2;
    future.layers[1]=records::Pack(dir);
    reject([&]{stale.restore(future,native);});
    dir[VitalProjection::key()].schema=1;
    dir[VitalProjection::key()].payload.push_back(std::byte{0});
    future.layers[1]=records::Pack(dir);
    reject([&]{stale.restore(future,native);});
    // Disabled ordinary save advances the native head; never resurrect a
    // stale replacement solely because current vital numbers happen to match.
    const auto off=AdvanceSaveLayers(first,"off");
    check(!stale.restore(off,native) && off.layers==first.layers);
    check(stale.restore(first,native) && native==live);
}
void test(){
    projectionTest();
    i::Rules r;
    ReadInteraction(r,interactionKeys[0],Json{{"schema",1},{"refill","beforeOpen"}});
    int hp=1,mp=1,replayed=0;
    auto refill=[&]{hp=100;mp=90;++replayed;};
    i::Rest action;
    action.begin(r.refillFirst,refill);check(hp==100 && mp==90 && replayed==1);
    hp=2;action.finish(refill);check(hp==2 && replayed==1);
    action.begin(false,refill);check(hp==2);action.finish(refill);check(hp==100 && replayed==2);
    hp=3;mp=4;
    action.begin(r.refillFirst,refill);
    const auto encoded=std::pair{hp,mp};
    action.finish(refill);
    check(encoded.first==100 && encoded.second==90 && replayed==3);
    auto change=Json::parse(R"json({"schema":1,"worlds":["A1"],"rotate":true,"order":true,
        "carry":true,"standIns":true,"storyLeader":2,"button":"Next","stories":{"A1":["void cue()"]},
        "plotAnchors":[{"world":"A1","area":"A2","npc":"N1","point":[1,2,3],"slot":1,
        "radius":10,"angle":270,"entry":"void side()"}]})json");
    ReadInteraction(r,interactionKeys[1],change);
    check(!i::allow("A1",&i::Rules::carry));
    const i::LeaderReturn lease{14,5,1,2};
    check(lease.survives(&r,5,"A1",false,true));
    check(!lease.survives(&r,5,"A1",true,true));   // saved game
    check(!lease.survives(&r,5,"A1",false,false)); // caller disappeared
    check(!lease.survives(&r,5,"B2",false,true)); // outside the configured towns
    check(!lease.survives(&r,6,"A1",false,true)); // replacement policy
    check(!lease.survives(nullptr,5,"A1",false,true));
    check(lease.mayRestore(&r,5,"a1",2,true));
    check(!lease.mayRestore(&r,5,"A1",2,false));  // party member left
    check(!lease.mayRestore(&r,5,"A1",0,true));   // story selected a different leader
    r.carry=false;check(!lease.survives(&r,5,"A1",false,true));r.carry=true;
    i::current=&r;
    check(i::allow("a1",&i::Rules::carry) && !i::allow("A11",&i::Rules::order));
    {i::ChoiceScope manual(true);check(i::choosingLeader);}
    check(!i::choosingLeader);
    i::current=nullptr;
    change["storyLeader"]=4;
    reject([&]{i::Rules bad;ReadInteraction(bad,interactionKeys[1],change);});
    auto command=Json::parse(R"({"schema":1,"action":"victory","rank":4,"when":["opening","acting","commands"],
        "prompt":"Finish?","binding":"Escape","button":"Finish"})");
    ReadInteraction(r,interactionKeys[2],command);
    check(i::Situation{1}.allowed(r) && i::Situation{3}.allowed(r) && i::Situation{4}.allowed(r));
    check(!i::Situation{4,true}.allowed(r) && !i::Situation{5,false,true}.allowed(r) &&
          !i::Situation{6}.allowed(r) && !i::Situation{2,false,false,true}.allowed(r));
    unsigned phase=1,count=0;
    {
        i::Fight fight;
        fight.bind(&phase,[&]{check(i::Fight::grade(&phase)==4u);++count;},[&]{return phase;});
        check(!i::Fight::grade(&phase)); // Cancel does not post a request.
        check(fight.request(4) && !fight.request(1));
        fight.pump();check(count==0);
        phase=3;fight.pump();fight.pump();check(count==1 && !i::Fight::grade(&count));
        fight.close();check(i::Fight::grade(&phase)==4u);
    }
    check(!i::Fight::active && !i::Fight::grade(&phase));
    {
        i::Fight fight;fight.bind(&phase,[]{throw std::runtime_error("dispatched");},[&]{return phase;});
        check(fight.request(1));reject([&]{fight.pump();});check(!i::Fight::grade(&phase));
    }
    Library files;auto& p=files["example"];
    p.manifest["requires"]["capabilities"]=Json::array({"vk.interaction@1"});
    p.manifest["resources"][interactionKeys[2]]="content/policy.json";
    p.manifest["digest"]="digest";p.verified_signer="trusted";
    p.files["content/policy.json"]=command.dump();
    Json lock={{"resources",{{interactionKeys[2],"example"}}},{"packages",{{"example",{{"digest","digest"}}}}}};
    ValidateInteractions(lock,files);
    command["rank"]=5;p.files["content/policy.json"]=command.dump();
    reject([&]{ValidateInteractions(lock,files);});
    command["rank"]=4;command["address"]=1;p.files["content/policy.json"]=command.dump();
    reject([&]{ValidateInteractions(lock,files);});
    p.verified_signer.clear();reject([&]{ValidateInteractions(lock,files);});
    p.verified_signer="trusted";
    p.manifest["resources"]={{interactionKeys[0],"content/rest.json"}};
    p.files["content/rest.json"]=R"json({"schema":1,"refill":"beforeOpen"})json";
    lock["resources"]={{interactionKeys[0],"example"}};
    reject([&]{ValidateInteractions(lock,files);});
    lock["saveBranch"]=std::string(64,'a');
    reject([&]{ValidateInteractions(lock,files);}); // someone else's writer
    p.manifest["requires"]["capabilities"].push_back("vk.save.branch@1");
    ValidateInteractions(lock,files);
    lock.erase("saveBranch");
    reject([&]{ValidateInteractions(lock,files);});
    p.files["content/rest.json"]=R"json({"schema":1,"refill":"beforeOpen","persistence":"vitals/1"})json";
    reject([&]{ValidateInteractions(lock,files);});
    p.manifest["requires"]["capabilities"]=Json::array({"vk.interaction@1","vk.layer.namespaces@1"});
    ValidateInteractions(lock,files);
    p.files["content/rest.json"]=R"json({"schema":1,"refill":"afterClose","persistence":"vitals/1"})json";
    reject([&]{ValidateInteractions(lock,files);});
    p.files["content/rest.json"]=R"json({"schema":1,"refill":"afterClose"})json";
    ValidateInteractions(lock,files);
}
}
int main()try{test();std::cout<<"PASS early rest, restricted leaders, combat timing and rank isolation\n";}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
