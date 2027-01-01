#include "../../core/combat/combat_rate.h"
#include <iostream>
using namespace pal4::mods;

namespace {
void check(bool value){if(!value)throw std::runtime_error("combat clock invariant failed");}
void rejected(auto operation){
    try{operation();}catch(const std::exception&){return;}
    throw std::runtime_error("accepted invalid rate policy");
}
}
int main()try{
    const auto doc=Json::parse(R"({
        "format":1,"domain":"combat","title":"Speed",
        "levels":[{"value":"1x","permille":1000},{"value":"1.5x","permille":1500},
                  {"value":"2x","permille":2000},{"value":"3x","permille":3000}],
        "next":["F8","Pad.RB"],"previous":["Pad.LB"],
        "settings":{"level":"initial","gamepad":"pad","hints":"notify"}})");
    auto settings=Json::parse(R"({"initial":"1x","pad":true,"notify":true})");
    rate::Bank bank;
    unsigned steps=1;float seconds=.016f;
    bank.adjust(steps,seconds);check(steps==1 && seconds==.016f);
    bank.add("combat/rate/first","owner",doc,settings);
    auto& t=bank.tracks[0];
    check(t.binding("Pad.LB")==-1 && t.binding("F8")==1 && t.binding("Pad.RB")==1 && !t.binding("F7"));
    t.cycle(-1);check(t.current().value=="3x");t.cycle(1);check(t.current().value=="1x");
    t.cycle(1);bank.adjust(steps,seconds);
    check(steps==2 && std::abs(steps*seconds-.024f)<1e-6f);
    t.gamepad=false;check(!t.binding("Pad.LB") && t.binding("F8")==1);
    rejected([&]{bank.add("combat/rate/another","b",doc,settings);});
    auto scale=Json::parse(R"({"format":1,"title":"slow","domain":"combat","panel":false,
        "levels":[{"value":"half","permille":500}]})");
    bank.add("combat/rate/slow","b",scale,{});
    check(bank.multiplier()==.75);
    steps=3;seconds=.05f;bank.adjust(steps,seconds);check(steps==3 && std::abs(steps*seconds-.1125f)<1e-6f);
    steps=0;seconds=0;bank.adjust(steps,seconds);check(!steps && !seconds);
    scale["levels"][0]["permille"]=10000;
    bank.add("combat/rate/third","c",scale,{});
    steps=10;seconds=.01f;bank.adjust(steps,seconds);check(steps==30 && std::abs(seconds-.01f)<1e-6f);
    for(int bad:{-1,0,99,10001}){
        scale["levels"][0]["permille"]=bad;
        rejected([&]{bank.add("combat/rate/bad","d",scale,{});});
    }
    auto invalid=doc;invalid["next"]={"F8","F8"};
    rejected([&]{rate::Bank{}.add("combat/rate/bad","d",invalid,settings);});
    invalid=doc;invalid["domain"]="menu";
    rejected([&]{rate::Bank{}.add("combat/rate/bad","d",invalid,settings);});
    Library library;
    auto& pkg=library["owner"];
    pkg.verified_signer="pin";
    pkg.manifest={{"digest","123"},{"resources",{{"combat/rate/base","content/clock.json"}}}};
    pkg.files["content/clock.json"]=doc.dump();
    Json lock={{"resources",{{"combat/rate/base","owner"}}},{"packages",{{"owner",{{"digest","123"}}}}},
               {"settings",{{"owner",settings}}}};
    ValidateCombatRates(lock,library);
    lock["settings"]["owner"]["initial"]="4x";
    rejected([&]{ValidateCombatRates(lock,library);});
    lock["settings"]["owner"]["initial"]="2x";
    lock["settings"]["owner"]["pad"]=false;
    ValidateCombatRates(lock,library);
    auto persisted=doc;persisted["persist"]=true;
    pkg.files["content/clock.json"]=persisted.dump();
    pkg.manifest["settings"]["initial"]={{"type","string"},{"default","1x"},{"live",true}};
    lock["capabilities"]=Json::array();
    rejected([&]{ValidateCombatRates(lock,library);});
    lock["capabilities"].push_back("vk.combat.rate.persist@1");
    ValidateCombatRates(lock,library);
    pkg.manifest["settings"]["initial"]["live"]=false;
    rejected([&]{ValidateCombatRates(lock,library);});
    pkg.manifest["settings"]["initial"]["live"]=true;
    rate::Bank persistent;persisted["settings"].erase("level");
    rejected([&]{persistent.add("combat/rate/persist","owner",persisted,settings);});
    pkg.verified_signer.clear();
    rejected([&]{ValidateCombatRates(lock,library);});
    std::cout<<"PASS combat.rate: levels, key ownership, timing, composition and lock validation\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
