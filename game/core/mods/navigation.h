#pragma once
#include "core/mods/frame_controls.h"
#include <functional>

namespace pal4::mods::navigation {
using Point=std::array<float,3>;
inline bool sameRoom(std::string_view a,std::string_view b){
    auto upper=[](char c){return c>='a' && c<='z'?char(c-'a'+'A'):c;};
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),
        [&](char x,char y){return upper(x)==upper(y);});
}
struct Condition {
    int exact{},first{},last{999999},slot{},value{};
    bool match(const std::array<std::int32_t,48>& g) const {
        return (!exact || exact==g[0]) && g[0]>=first && g[0]<=last && (!slot || g.at(slot)==value);
    }
};
struct Block {
    Condition when;
    std::string world;
    bool via{};
};
struct Command {
    int item{},ensure{},minimum{},below{};
    bool clearTimer{};
    std::string function,hide;
};
struct Route {
    std::string world,room,label,event,notice,object,via,entryFunction,entryNotice;
    Condition when,entry;
    Point at{},spawn{};
    float yaw{};
    int leader{-1};
    bool active{},portal{},visible{},fly{},place{};
    Command command;
    const std::string& destination()const{return via.empty()?world:via;}
};
struct Transit {
    std::string source,world,room,event,function,through,then,intermediate;
    Condition when;
    Point spawn{};
    bool story{};
    std::string object,alternateRoom,alternateFunction;
    Point alternateSpawn{};
};
struct Scene {
    std::string world,room;
    std::array<std::int32_t,48> globals;
    int leader{};
    std::function<bool(const std::string&)> active,visible,unlocked;
    std::function<unsigned(int)> count;
    bool here(const Route& r)const{return sameRoom(r.world,world) && sameRoom(r.room,room);}
    bool eligible(const Route& r)const{
        return (r.leader<0 || r.leader==leader) && r.when.match(globals);
    }
    bool local(const Route& r)const{
        if(!here(r) || !eligible(r) || (r.active && !active(r.event)))return false;
        const auto& c=r.command;
        if((c.minimum && count(c.item)<unsigned(c.minimum)) || (c.below && count(c.item)>=unsigned(c.below)))return false;
        return r.object.empty() || visible(r.object)==r.visible;
    }
    bool entryStory(const Route& r)const{return !r.entryFunction.empty() && r.entry.match(globals);}
};
struct Click {
    bool enabled{},lock{},detour{};
    int radius{},slop{},tenths{},hold{},timeout{};
    std::optional<controls::Chord> toggle;
};
struct Options {
    std::vector<std::size_t> rows;
    bool portals{};
};
struct Policy {
    Click click;
    std::optional<controls::Chord> open;
    std::vector<Route> routes;
    std::vector<Transit> transits;
    std::vector<Block> blocks;
    const Transit* next(const Scene& s,const Route& r)const{
        if(r.portal || s.here(r) || r.event.empty() || !s.eligible(r))return nullptr;
        for(const auto& t:transits)
            if(t.source==s.world && t.world==r.world && t.room==r.room && t.event==r.event && t.when.match(s.globals))return &t;
        return nullptr;
    }
    bool flight(const Scene& s,const Route& r)const{
        if(!r.command.function.empty() || (!r.fly && r.notice.empty()) || s.here(r) ||
           (!r.notice.empty() && r.world==s.world) || !s.eligible(r))return false;
        for(const auto& b:blocks){
            if(!r.notice.empty() && (!b.via || r.via.empty()))continue;
            if((b.via?r.destination():r.world)==b.world && b.when.match(s.globals))return false;
        }
        return s.unlocked(r.destination());
    }
    Options menu(const Scene& s,bool portals=false)const{
        Options out;
        auto& rows=out.rows;
        auto matching=[&](const Route& r,bool warning=false){
            return std::any_of(rows.begin(),rows.end(),[&](auto i){
                const auto& other=routes[i];
                return (!warning || !other.notice.empty()) && r.when.slot==other.when.slot &&
                    (!r.when.slot || r.when.value==other.when.value);
            });
        };
        if(!portals)for(std::size_t i=0;i<routes.size();++i)
            if(next(s,routes[i]) && !matching(routes[i]))rows.push_back(i);
        for(std::size_t i=0;i<routes.size();++i){
            const auto& r=routes[i];
            if(!s.local(r))continue;
            out.portals|=r.portal;
            if(r.portal==portals && (portals || !r.command.function.empty() ||
               (!matching(r,true) && (!r.active || !matching(r)))))rows.push_back(i);
        }
        if(!portals){
            for(std::size_t i=0;i<routes.size();++i)
                if((routes[i].fly || !routes[i].notice.empty()) && !matching(routes[i]) && flight(s,routes[i]))rows.push_back(i);
            auto first=std::find_if(rows.begin(),rows.end(),[&](auto i){return !routes[i].when.slot;});
            if(first!=rows.end())std::rotate(rows.begin(),first,first+1);
        }
        return out;
    }
};
Policy Mounted();
}
