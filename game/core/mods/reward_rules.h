#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::mods::awards {
using Doc=nlohmann::json;
inline void need(bool pass,const char* why){if(!pass)throw std::invalid_argument(why);}
inline int integer(const Doc& v,int lo,int hi){
    need(v.is_number_integer() && (!v.is_number_unsigned() || v.get<std::uint64_t>()<=std::uint64_t(hi)),
         "reward integer expected");
    auto n=v.get<std::int64_t>();
    need(n>=lo && n<=hi,"reward value out of range");return int(n);
}
inline void fields(const Doc& v,std::initializer_list<std::string_view> names){
    need(v.is_object(),"reward object expected");
    for(const auto& [k,value]:v.items())
        need(std::find(names.begin(),names.end(),k)!=names.end(),"unknown reward field");
}
inline int num(const Doc& d,const char* k,int fallback,int lo,int hi){
    return d.contains(k)?integer(d.at(k),lo,hi):fallback;
}
struct Effect {
    int xp{},money{},xpPct{100},moneyPct{100};
    std::map<std::string,int> items;
};
inline Effect parse(const Doc& v){
    fields(v,{"experience","money","experiencePct","moneyPct","items"});
    Effect e{num(v,"experience",0,-10000000,10000000),num(v,"money",0,0,10000000),
             num(v,"experiencePct",100,0,1000),num(v,"moneyPct",100,100,1000),{}};
    if(v.contains("items")){
        const auto& items=v.at("items");
        need(items.is_object() && items.size()<=32,"reward items budget");
        for(const auto& [key,n]:items.items()){
            need(!key.empty() && key.size()<=128 && key.find('\0')==std::string::npos,"invalid award key");
            e.items.emplace(key,integer(n,1,99));
        }
    }
    return e;
}
inline void validate(const Doc& spec){
    fields(spec,{"schema","grant","handler","minRating","maxRank","mode","maxTurns","enemy","priority"});
    need(integer(spec.at("schema"),1,1)==1,"reward schema");
    need(spec.contains("grant")!=spec.contains("handler"),"choose one grant or handler");
    if(spec.contains("grant"))(void)parse(spec.at("grant"));
    else{
        auto name=spec.at("handler").get<std::string>();
        need(name.size() && name.size()<=64,"reward method required");
    }
    const auto mode=spec.value("mode","any");
    need(mode=="any" || mode=="native" || mode=="managed","invalid reward mode");
    num(spec,"minRating",0,0,4);num(spec,"maxRank",4,0,4);
    num(spec,"maxTurns",4096,1,4096);num(spec,"enemy",0,1,INT32_MAX);
    num(spec,"priority",0,-1000,1000);
}
inline bool matchesRule(const Doc& spec,const Doc& ctx){
    const auto mode=spec.value("mode","any");
    const auto& enemies=ctx.at("enemies");
    return (mode=="any" || mode==ctx.at("mode").get<std::string>()) &&
        (!spec.contains("enemy") || std::find(enemies.begin(),enemies.end(),spec.at("enemy"))!=enemies.end()) &&
        ctx.at("turns")<=spec.value("maxTurns",4096) && ctx.at("rating")>=spec.value("minRating",0) &&
        ctx.at("rank")<=spec.value("maxRank",4);
}

// Each participating owner stores its own transform and the same immutable
// input, never the already-composed result. Re-evaluation after unplug must
// not execute scripts, consume RNG, or guess inverse operations.
struct Totals {std::map<int,std::int64_t> xp;std::int64_t money{};};
using Books=std::map<std::string,Doc>;
inline Totals project(const Books& books){
    struct Step{int priority;std::string owner;Effect effect;};
    struct Event{Doc base;std::vector<Step> changes;};
    std::map<std::string,Event> events;
    std::size_t count=0;
    for(const auto& [owner,rows]:books){
        need(rows.is_object() && rows.size()<=16384,"reward receipt budget");
        for(const auto& [ticket,row]:rows.items()){
            need(++count<=65536 && ticket.size()<=80 && !ticket.empty(),"reward history limit");
            fields(row,{"base","change","priority"});
            auto& evt=events[ticket];const auto& b=row.at("base");
            fields(b,{"xp","money"});
            if(evt.changes.empty())evt.base=b;
            else need(evt.base==b,"inconsistent reward inputs");
            evt.changes.push_back({num(row,"priority",0,-1000,1000),owner,parse(row.at("change"))});
        }
    }
    Totals total;
    for(auto& [ticket,evt]:events){
        auto& seq=evt.changes;
        std::stable_sort(seq.begin(),seq.end(),[](const auto& a,const auto& b){return a.priority<b.priority;});
        auto diff=[&](const Doc& base,bool money){
            auto initial=integer(base,0,INT32_MAX);
            std::int64_t v=initial;
            for(const auto& x:seq)v+=money?x.effect.money:x.effect.xp;
            v=std::max<std::int64_t>(0,v);
            for(const auto& x:seq){
                v=v*(money?x.effect.moneyPct:x.effect.xpPct)/100;
                need(v<=INT32_MAX,"reward amount overflow");
            }
            return v-initial;
        };
        total.money+=diff(evt.base.at("money"),true);
        need(total.money<=INT32_MAX,"reward money overflow");
        const auto& roles=evt.base.at("xp");
        need(roles.is_object() && roles.size()<=4,"invalid reward roster");
        for(const auto& [role,value]:roles.items()){
            need(role.size()==4 && role>="1001" && role<="1004","invalid reward role");
            auto& sum=total.xp[std::stoi(role)];
            sum+=diff(value,false);
            need(sum>=-INT32_MAX && sum<=INT32_MAX,"reward XP overflow");
        }
    }
    return total;
}
inline bool append(Doc& book,const std::string& ticket,const Doc& row){
    if(book.contains(ticket)){need(book.at(ticket)==row,"reward ticket collision");return false;}
    book[ticket]=row;return true;
}
} // namespace pal4::mods::awards
