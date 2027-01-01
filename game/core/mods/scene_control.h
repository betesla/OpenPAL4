#pragma once
#include <nlohmann/json.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods {
inline nlohmann::json ReadSceneControl(std::string_view text){
    using J=nlohmann::json;
    auto require=[](bool ok){if(!ok)throw std::invalid_argument("invalid control/scene");};
    require(text.size()<=65536);
    auto d=J::parse(text);
    require(d.is_object() && d.at("schema").is_number_integer() && d.at("schema")==1 &&
            d.at("director")=="director" && d.at("pointer").is_boolean() && d.at("flight").is_boolean());
    const auto& bindings=d.at("bindings");
    require(bindings.is_array() && bindings.size()<=32 && d.size()==5+unsigned(d.contains("carrier")));
    if(d.contains("carrier")){
        auto& c=d.at("carrier");
        require(d.at("flight")==true && c.is_object() && c.size()==7);
        auto number=[&](const J& n,int lo,int hi){require(n.is_number_integer() && n>=lo && n<=hi);};
        auto token=[&](const J& v){
            const auto& s=v.get_ref<const std::string&>();
            require(!s.empty() && s.size()<=48 && s.find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==s.npos);
        };
        number(c.at("type"),0,6);number(c.at("fps"),1,120);number(c.at("length"),50,250);
        for(auto field:{"title","confirm"}){
            auto& s=c.at(field).get_ref<const std::string&>();require(!s.empty() && s.size()<=42);
        }
        auto& list=c.at("fallback");require(list.is_array() && list.size()==2);
        for(auto& v:list)token(v);
        auto& poses=c.at("poses");require(poses.is_object() && poses.size()<=128);
        for(auto& [model,posture]:poses.items()){
            token(model);require(posture.is_array() && posture.size()==2);
            token(posture[0]);number(posture[1],0,5000);
        }
    }
    std::set<std::string> ids;
    for(auto& b:bindings){
        require(b.is_object() && (b.contains("key") || b.contains("touch") || b.contains("setting")));
        for(auto& [k,v]:b.items())require(k=="id" || k=="key" || k=="touch" || k=="label" || k=="shift" || (d.contains("carrier") && (k=="air" || k=="setting")));
        auto id=b.at("id").get<std::string>();
        require(ids.insert(id).second && !id.empty() && id.size()<=40 &&
                id.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.-")==id.npos);
        if(b.contains("key"))require(b.at("key").is_string() && !b.at("key").get_ref<const std::string&>().empty() &&
                                    b.at("key").get_ref<const std::string&>().size()<=48);
        if(b.contains("setting"))require(!b.contains("key") && b.at("setting")==id);
        if(b.contains("air"))require(b.at("air").is_boolean());
        if(b.contains("shift"))require(b.at("shift").is_boolean() && b.contains("key"));
        if(b.contains("touch")){
            const auto& r=b.at("touch");require(r.is_array() && r.size()==4);
            for(auto& n:r)require(n.is_number() && n>=0 && n<=1);
            require(r[2]>0 && r[3]>0 && r[0].get<double>()+r[2].get<double>()<=1.000001 &&
                    r[1].get<double>()+r[3].get<double>()<=1.000001);
        }
        if(b.contains("label"))require(b.contains("touch") && b.at("label").get_ref<const std::string&>().size()<=48);
    }
    return d;
}

namespace steering {
using V=std::array<float,3>;
inline V ray(V forward,V right,V up,std::array<float,2> window,float u,float v){
    V dir{};
    for(int i=0;i<3;i++)dir[i]=forward[i]+right[i]*(1-2*u)*window[0]+up[i]*(1-2*v)*window[1];
    auto len=std::hypot(dir[0],dir[1],dir[2]);
    if(!std::isfinite(len) || len<.0001f)throw std::invalid_argument("invalid camera ray");
    for(auto& a:dir)a/=len;
    return dir;
}
inline float horizontal(V a,V b){return std::hypot(a[0]-b[0],a[2]-b[2]);}
// Each traversed edge must have continuous support, including the exact end.
// The engine supplies a floor-and-capsule sweep, never a JS walkability bit.
template<class Check>
std::vector<V> plan(V from,V goal,float cell,Check check,unsigned budget=640){
    using Index=std::array<int,2>;
    struct Node {V point;Index parent;float g;};
    struct Candidate {float estimate,cost;Index index;};
    auto compare=[](const Candidate& a,const Candidate& b){
        return a.estimate==b.estimate?a.index>b.index:a.estimate>b.estimate;
    };
    if(!(cell>=4 && cell<=80) || !(horizontal(from,goal)<=2400))return {};
    if(auto direct=check(from,goal);direct && std::abs((*direct)[1]-goal[1])<3)return {goal};
    std::priority_queue<Candidate,std::vector<Candidate>,decltype(compare)> queue(compare);
    std::map<Index,Node> seen;
    const Index root{};
    seen.emplace(root,Node{from,root,0});queue.push({horizontal(from,goal),0,root});
    while(!queue.empty() && budget){
        auto item=queue.top();queue.pop();
        auto current=seen.at(item.index);
        if(current.g!=item.cost)continue;
        --budget;
        if(horizontal(current.point,goal)<=cell*1.6f){
            auto last=check(current.point,goal);
            if(last && std::abs((*last)[1]-goal[1])<3){
                std::vector<V> path{goal};
                for(auto i=item.index;i!=root;i=seen.at(i).parent)
                    if(horizontal(path.back(),seen.at(i).point)>.01f)path.push_back(seen.at(i).point);
                std::reverse(path.begin(),path.end());
                return path;
            }
        }
        for(int x=-1;x<=1;x++)for(int z=-1;z<=1;z++){
            if(!x && !z)continue;
            Index key{item.index[0]+x,item.index[1]+z};
            float g=current.g+(x && z?1.41421356f:1.f)*cell;
            if(auto old=seen.find(key);old!=seen.end() && old->second.g<=g)continue;
            V desired{from[0]+key[0]*cell,current.point[1],from[2]+key[1]*cell};
            auto step=check(current.point,desired);
            if(!step)continue;
            seen[key]={*step,item.index,g};queue.push({g+horizontal(*step,goal),g,key});
        }
    }
    return {};
}
}
}
