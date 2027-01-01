#include "core/mods/reward_rules.h"
#include <iostream>

using namespace pal4::mods::awards;
template<class F> void rejects(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::logic_error("accepted invalid reward");
}
int main(){
    Doc input={{"xp",{{"1001",30}}},{"money",20}};
    Doc a={{"base",input},{"change",{{"experience",32}}}};
    Doc b={{"base",input},{"change",{{"experiencePct",160},{"moneyPct",160}}}};
    Books s;
    need(append(s["a"],"battle-1",a),"record");
    need(!append(s["a"],"battle-1",a),"duplicate");
    rejects([&]{append(s["a"],"battle-1",b);});
    auto check=[](const Books& books,int xp,int money){
        auto p=project(books);
        need(p.xp[1001]+120==xp && p.money+80==money,"incorrect projection");
    };
    check(s,152,80);append(s["b"],"battle-1",b);
    check(s,189,92);
    auto saved=Doc::parse(Doc(s).dump()).get<Books>();
    check({{"b",saved.at("b")}},138,92); check({},120,80);check(saved,189,92);
    s["a"]["battle-1"]["base"]["money"]=30;
    rejects([&]{(void)project(s);});
    rejects([]{parse({{"items",{{"item",100}}}});});
    rejects([]{parse({{"money",-1}});});
    rejects([]{parse(Doc::parse(R"({"experience":18446744073709551615})"));});
    rejects([]{validate({{"schema",1},{"grant",Doc::object()},{"handler","override"}});});
    rejects([]{parse({{"baseWrite",1}});});
    Doc rule={{"schema",1},{"grant",{{"experience",4}}},{"mode","managed"},{"enemy",123},
              {"minRating",2},{"maxTurns",6}};
    validate(rule);
    Doc ctx={{"mode","managed"},{"rating",3},{"turns",4},{"rank",4},{"enemies",{123,124}}};
    need(matchesRule(rule,ctx),"eligible");
    ctx["turns"]=7;need(!matchesRule(rule,ctx),"expired");
    std::cout<<"rewards: scope, composition, detach/restore, duplicate and malformed ok\n";
}
