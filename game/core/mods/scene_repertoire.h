#pragma once
#include "core/mods/scene_timeline.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <random>
#include <set>

namespace pal4::mods::venue {
// Only running chapter-local state. No actor roster, random state or
// reservation escapes into save data; the wallet records committed debits.
struct Repertoire {
    std::string key;
    int seat{-1},guest{-1},song{-1},tips{},paid{},nearest{-1};
    bool invited{},pledged{},full{true},audience{true},nearNpc{},closing{};
    std::array<int,6> line{-1,-1,-1,-1,-1,-1};
    unsigned picks{};
    std::vector<int> bag;
    std::mt19937 rng{static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count())};
    const Json& member(const Json& j,int i)const{return j.at("roster").at(line.at(i));}
    int price(const Json& j)const{
        int cost=0;
        for(int i=0;i<6;++i)if(picks&(1u<<i))cost+=member(j,i).at("price").get<int>();
        return cost;
    }
    void draw(const Json& j){
        const auto& pool=j.at("roster");
        std::string guestName;
        if(guest>=0)guestName=j.at("guests").at(guest).at("name").get<std::string>();
        std::set<std::string> held;
        for(int i=0;i<6;++i)if(picks&(1u<<i))held.insert(member(j,i).at("family").get<std::string>());
        for(int i=0;i<6;++i)if(!(picks&(1u<<i))){
            for(;;){
                if(bag.empty()){
                    std::map<std::string,int> families;
                    for(int n=0;n<int(pool.size());++n){
                        const auto family=pool[n].at("family").get<std::string>();
                        if(!families.contains(family) || (rng()&1))families[family]=n;
                    }
                    for(const auto& [family,n]:families)bag.push_back(n);
                    std::shuffle(bag.begin(),bag.end(),rng);
                }
                auto id=bag.back();bag.pop_back();
                const auto family=pool[id].at("family").get<std::string>();
                if(!guestName.empty() && family==guestName){
                    if(!pledged)continue;
                    const auto& match=j.at("guests").at(guest).at("id");
                    for(int n=0;n<int(pool.size());++n)if(pool[n].at("id")==match){id=n;break;}
                }
                if(held.insert(family).second){line[i]=id;break;}
            }
        }
    }
    bool away(const Json& j,bool show)const{
        if(guest<0 || song<0)return false;
        for(int i=0;i<6;++i)if(!show || (picks&(1u<<i)))
            if(j.at("guests").at(guest).at("id")==member(j,i).at("id"))return true;
        return false;
    }
    SceneSpec instantiate(const SceneSpec& s,bool show)const{
        const auto& j=s.interaction;
        const auto& seats=j.at("seats");
        const auto centre=j.at("stage").get<std::array<double,3>>();
        const auto mat=seats.at(seat).get<std::array<double,4>>();
        const auto side=mat[2]>centre[2]?1.:-1.;
        SceneSpec out=s;
        out.actors.clear();out.hidePlayers=true;
        out.interaction=nullptr;
        const auto role=[&](const Json& id,int position)->SceneActor&{
            const auto found=std::find_if(s.actors.begin(),s.actors.end(),[&](const auto& a){return id==a.id;});
            if(found==s.actors.end())throw std::invalid_argument("Unbound role");
            auto& a=out.actors.emplace_back(*found);
            const auto m=seats.at(position).get<std::array<double,4>>();
            a.path={{0,m[0],m[1],m[2],m[3]}};
            // Further action slots are manual gestures, never scheduled cues.
            for(std::size_t i=1;i<a.clips.size();++i)a.clips[i].at=out.duration+double(i);
            return a;
        };
        if(show){
            const auto& t=j.at("songs").at(song);
            out.audio=t.at("audio").get<std::string>();
            out.duration=t.at("duration").get<double>();
            out.camera=t.at("camera").get<decltype(out.camera)>();
            const auto width=1.+.19*(std::popcount(picks)-1);
            for(auto& key:out.camera){
                for(int i=1;i<=3;++i)key[i]=key[i+3]+width*(key[i]-key[i+3]);
                for(int i:{1,3,4,6})key[i]=centre[(i-1)%3]+side*(key[i]-centre[(i-1)%3]);
            }
        }else{
            out.duration=3600;
            for(auto& key:out.camera)for(int i:{1,3,4,6})key[i]=centre[(i-1)%3]+side*(key[i]-centre[(i-1)%3]);
        }
        role(j.at("host"),seat);
        if(guest>=0 && !away(j,show))role(j.at("guests").at(guest).at("id"),seat^1);
        auto& server=role(j.at("server"),seat);
        server.path[0][2]-=10000;
        if(song<0)return out;
        int order=0;
        for(int i=0;i<6;++i){
            if(show && !(picks&(1u<<i)))continue;
            auto& a=out.actors.emplace_back();
            a.id="slot"+std::to_string(i);
            a.model="asset:"+member(j,i).at("id").get<std::string>();
            const double col=show?order++-(std::popcount(picks)-1)*.5:i-2.5;
            const double x=centre[0]+side*col*(show?j.at("gap").get<int>():36);
            const double z=centre[2]+side*(show?(std::popcount(picks)-1)*4-std::abs(col)*17:0.);
            const double angle=side>0?0:180;
            if(!show && !(picks&(1u<<i))){
                a.path={{0,centre[0]+side*140,centre[1],centre[2]-side*40,angle+90},
                        {.45+.12*i,x,centre[1],z,angle+90},{.68+.12*i,x,centre[1],z,angle}};
            }else a.path={{0,x,centre[1],z,angle}};
            auto& cue=a.clips.emplace_back();
            cue.clip=show?j.at("songs").at(song).at("clip").get<std::string>():"idle";
            cue.loop=!show;
        }
        return out;
    }
};
}
