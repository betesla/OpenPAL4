#pragma once
#include "view_layers.h"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
namespace pal4::mods {
// A scene load can block the main thread longer than the entire previous
// wall-clock timeout. Count opportunities to sample the handoff, not time
// spent blocked in a loader, driver, or suspended application. Keep real
// elapsed time separately: that is the clock exposed to the presentation.
class TravelHandoffClock {
    std::uint32_t start_{}, previous_{}, idle_{};
    bool reached_{};
public:
    void start(std::uint32_t now) noexcept {
        start_=previous_=now;
        idle_=0;
        reached_=false;
    }
    std::uint32_t elapsed(std::uint32_t now)const noexcept {return now-start_;}
    bool stalled(std::uint32_t now,bool atDestination) noexcept {
        const auto interval=now-previous_;
        previous_=now;
        if(!reached_ && atDestination){
            reached_=true;
            idle_=0; // The first destination frame need not be playable yet.
        }else{
            idle_+=std::min<std::uint32_t>(interval,250);
        }
        return idle_>8000;
    }
};
// The centreline is parameterised by authoritative world-map distance. A
// presentation changes neither endpoints nor time ownership.
struct TravelOutput {
    using V=ViewLayer::V;
    struct Group {
        int count{},owner{};
        V offset{};
    };
    struct Rider {
        float phase{},sink{},lean{},twist{},sway{};
        int wrist{-1};
    };
    std::vector<Group> groups;
    std::vector<Rider> poses;
    struct Placement {V offset{},angles{};};
    std::vector<Placement> carriers;
    std::array<float,5> flyby{};
    bool roadside{};
    V path{},attitude{},camera{};
    float speed{},intensity{},wind{},pan{},aim{},fov{};
    static TravelOutput parse(const nlohmann::json& data,unsigned riders,bool open){
        TravelOutput out;
        auto check=[](bool x){if(!x)throw std::invalid_argument("invalid travel.sample result");};
        auto number=[&](const auto& n,float lo,float hi){
            check(n.is_number());
            auto v=n.template get<float>();check(std::isfinite(v)&&v>=lo&&v<=hi);return v;
        };
        auto vec=[&](const auto& a,float range){
            check(a.is_array() && a.size()==3);
            return V{number(a[0],-range,range),number(a[1],-range,range),number(a[2],-range,range)};
        };
        check(riders>=1 && riders<=4);
        if(open){
            auto& groups=data.at("groups");check(groups.is_array()&&!groups.empty()&&groups.size()<=riders);
            unsigned total=0;
            for(auto& g:groups){
                check(g.at("count").is_number_integer() && g.at("owner").is_number_integer());
                auto count=int(number(g.at("count"),1,float(riders)));
                auto owner=int(number(g.at("owner"),-1,float(riders-1)));
                out.groups.push_back({count,owner,vec(g.at("offset"),450)});
                total+=unsigned(count);
            }
            check(total==riders);
        }
        if(data.contains("carriers")){
            const auto& carriers=data.at("carriers");
            check(carriers.is_array() && !carriers.empty() && carriers.size()<=riders);
            if(open)check(carriers.size()==out.groups.size());
            for(auto& c:carriers)out.carriers.push_back({vec(c.at("offset"),450),vec(c.at("angles"),45)});
        }
        if(data.contains("flyby")){
            const auto& f=data.at("flyby");
            check(f.is_array() && f.size()==5);
            out.flyby={number(f.at(0),-320,320),number(f.at(1),-2400,2400),number(f.at(2),-900,900),
                       number(f.at(3),-100,380),number(f.at(4),-2400,2400)};
            check(std::abs(out.flyby[2])>=50);out.roadside=true;
        }
        out.path=vec(data.at("path"),640);
        check(out.path[1]>=0 && out.path[2]==0 && std::abs(out.path[0])<=320);
        out.attitude=vec(data.at("attitude"),180);
        check(std::abs(out.attitude[0])<=60 && std::abs(out.attitude[2])<=85);
        out.camera=vec(data.at("camera"),1000);
        check(out.camera[0]>=50 && out.camera[1]>=8);
        out.speed=number(data.at("speed"),.03f,20);
        out.wind=number(data.at("wind"),0,1);out.pan=number(data.at("pan"),-1,1);
        out.intensity=number(data.at("intensity"),0,1);
        out.aim=number(data.at("aim"),-100,150);out.fov=number(data.at("fov"),30,130);
        auto& poses=data.at("poses");
        check(poses.is_array() && poses.size()==riders);
        for(auto& p:poses){
            check(p.at("wrist").is_number_integer());
            out.poses.push_back({number(p.at("phase"),-1e7f,1e7f),number(p.at("sink"),-25,25),
                number(p.at("lean"),-2,2),number(p.at("twist"),-2,2),number(p.at("sway"),-1,1),
                int(number(p.at("wrist"),-1,1))});
        }
        return out;
    }
};
inline float TrackHeading(const ViewLayer& layer,float progress,float length){
    if(!layer.tangent || length<1)return 0;
    const float a=std::max(0.f,progress-.001f),b=std::min(1.f,progress+.001f);
    return std::atan2(layer.sample(b)[0]-layer.sample(a)[0],length*(b-a));
}
}
