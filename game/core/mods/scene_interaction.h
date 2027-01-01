#pragma once
// Include after scene_timeline.h from the caller's SDK or host include tree.
#include <algorithm>
#include <bit>
#include <set>

namespace pal4::mods::venue {
inline void check(bool ok,const char* message) {if(!ok)throw std::invalid_argument(message);}
inline int range(const Json& n,int lo,int hi){
    check(n.is_number_integer() && n>=lo && n<=hi,"Interaction range");
    return n.get<int>();
}
inline void validate(const SceneSpec& s){
    const auto& j=s.interaction;
    if(j.is_null())return;
    check(!s.map.empty() && !s.autoStart && j.is_object() && j.size()==6 && !s.controls.contains("play"),
          "Expected map-scoped interactive template");
    for(const auto* op:{"npc","seat","cast","prop","reserve","confirm","cancel","tip","stop"})
        check(s.controls.contains(op),"Missing venue command");
    std::set<std::string> assigned;
    const auto bind=[&](const Json& v){
        const auto id=v.get<std::string>();
        check(assigned.insert(id).second && std::any_of(s.actors.begin(),s.actors.end(),
              [&](const auto& a){return id==a.id;}),"Missing or repeated actor binding");
    };
    bind(j.at("npc"));bind(j.at("prop"));
    const auto& seats=j.at("seats");
    check(seats.is_array() && !seats.empty() && seats.size()<=8,"Seat limit");
    for(const auto& seat:seats)bind(seat);
    const auto& pool=j.at("cast");
    check(pool.is_array() && !pool.empty() && pool.size()<=24,"Cast limit");
    for(const auto& c:pool){
        check(c.is_object() && c.size()==2,"Invalid cast member");
        bind(c.at("id"));range(c.at("price"),1,100000);
    }
    range(j.at("tip"),1,100000);range(j.at("gap"),1,10000);
}
struct Selection {
    std::string key;
    unsigned seat{},mask{};
    bool prop{},reserved{},playing{};
    int tips{};
    void choose(const SceneSpec& s,std::string_view op,int value){
        const auto& j=s.interaction;
        if(op=="npc"){
            check(!reserved&&!playing,"Finish current show first");
            *this=Selection{s.key};return;
        }
        check(key==s.key && !playing && !reserved,"Not editing this selection");
        if(op=="seat"){
            check(value>0 && unsigned(value)<=j.at("seats").size(),"Unknown seat");
            seat=unsigned(value);
        }else if(op=="cast"){
            check(value>0 && unsigned(value)<(1u<<j.at("cast").size()) &&
                  std::popcount(unsigned(value))<=5,"Invalid cast mask");
            mask=unsigned(value);
        }else if(op=="prop")prop=value!=0;
        else throw std::invalid_argument("Unknown venue selection");
    }
    int quote(const SceneSpec& s) const {
        check(key==s.key && mask && seat,"Select a seat and performers first");
        int cost=0;unsigned bit=1;
        for(const auto& c:s.interaction.at("cast")){
            if(mask&bit)cost+=c.at("price").get<int>();
            bit<<=1;
        }
        return cost;
    }
    SceneSpec instantiate(const SceneSpec& s,bool perform) const {
        check(key==s.key,"Selection belongs to another template");
        auto result=s;
        result.actors.clear();
        const auto& j=s.interaction;
        const auto append=[&](const Json& id)->SceneActor&{
            const auto it=std::find_if(s.actors.begin(),s.actors.end(),[&](const auto& a){return id==a.id;});
            check(it!=s.actors.end(),"Missing bound actor");
            return result.actors.emplace_back(*it);
        };
        append(j.at("npc"));
        if(seat)append(j.at("seats").at(seat-1));
        if(prop)append(j.at("prop"));
        if(perform){
            (void)quote(s);
            const double gap=j.at("gap").get<int>();
            int order=0;
            for(unsigned i=0;i<j.at("cast").size();++i)if(mask&(1u<<i)){
                auto& a=append(j.at("cast").at(i).at("id"));
                const double column=order++-(std::popcount(mask)-1)*.5;
                for(auto& p:a.path)p[1]+=column*gap;
            }
        }
        return result;
    }
};
}
