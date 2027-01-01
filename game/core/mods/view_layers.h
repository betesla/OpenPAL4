#pragma once
#include <nlohmann/json.hpp>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace pal4::mods {
struct ViewLayer {
    using V=std::array<float,3>;
    struct Key {float t;V position;};
    struct Triangle {V a,b,c,color;};
    std::string key,hook;
    int order{},joint{-1},atomic{-1},slot{-1};
    float seconds{},weight{},speed{1};
    bool collision{};
    std::vector<Key> keys;
    std::vector<Key> attitude,framing;
    std::string model;
    int frame{-1},frames{},role{};
    bool tangent{};
    std::vector<Triangle> mesh;
    V sample(float t)const{return sample(keys,t);}
    static V sample(const std::vector<Key>& keys,float t){
        if(t<=keys.front().t)return keys.front().position;
        for(std::size_t i=1;i<keys.size();++i)if(t<=keys[i].t){
            auto& a=keys[i-1];auto& b=keys[i];
            V out{};float f=(t-a.t)/(b.t-a.t);
            f=f*f*(3-2*f);
            for(unsigned j=0;j<3;++j)out[j]=std::lerp(a.position[j],b.position[j],f);
            return out;
        }
        return keys.back().position;
    }
};
inline ViewLayer ReadViewLayer(std::string_view key,std::string_view text){
    using J=nlohmann::json;
    auto check=[&](bool ok){if(!ok)throw std::invalid_argument(std::string(key)+": invalid presentation track");};
    check(text.size()<=512*1024);
    auto doc=J::parse(text);
    auto num=[&](const J& n,float lo,float hi){
        check(n.is_number());float x=n.get<float>();check(std::isfinite(x)&&x>=lo&&x<=hi);return x;
    };
    auto integer=[&](const char* name,int lo,int hi){
        const auto& n=doc.at(name);check(n.is_number_integer());return int(num(n,float(lo),float(hi)));
    };
    auto vec=[&](const J& p,float lo,float hi){
        check(p.is_array() && p.size()==3);
        return ViewLayer::V{num(p[0],lo,hi),num(p[1],lo,hi),num(p[2],lo,hi)};
    };
    check(doc.is_object());
    const int schema=integer("schema",1,2);
    ViewLayer layer;layer.key=key;
    const bool pose=key.starts_with("pose/layer/"),slot=key.starts_with("outfit/slot/");
    const bool travel=key=="travel/presentation";
    bool camera=key.starts_with("camera/layer/"), outfit=key.starts_with("outfit/layer/");
    if(slot || pose){
        check(key.size()>(pose?11u:12u) && schema==1 && doc.size()==(slot?9u:8u));
        layer.model=doc.at("model").get<std::string>();
        check(layer.model.size()<=48 && layer.model.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-0123456789")==layer.model.npos);
        layer.role=integer("role",0,65535);
        layer.frames=integer("frames",1,4096);
        layer.frame=integer("frame",0,layer.frames-1);
        layer.order=integer("order",-999,999);
        layer.seconds=num(doc.at("seconds"),.03f,3600);
    }else if(camera || outfit){
        check(schema==1);
        check(key.size()>13);
        layer.order=integer("order",-999,999);
        layer.seconds=num(doc.at("seconds"),.03f,3600);
        layer.joint=integer("joint",-1,65535);
        if(camera){
            check(doc.size()==6);
            layer.collision=doc.at("collision").get<bool>();
        }else{
            check(doc.size()==9);
            layer.atomic=integer("atomic",-1,65535);
            layer.slot=integer("material",-1,65535);
            layer.hook=doc.at("hook").get<std::string>();
            layer.weight=num(doc.at("weight"),.001f,1);
            check(layer.hook.size()<=64 && (layer.joint>=0 || layer.atomic>=0 || !layer.hook.empty()));
        }
    }else{
        check(travel && doc.size()==(schema==2?7u:4u));
        layer.speed=num(doc.at("speed"),.1f,4);
        if(schema==2)layer.tangent=doc.at("tangent").get<bool>();
    }
    if(travel || slot){
        const auto& triangles=doc.at("mesh");
        check(triangles.is_array() && !triangles.empty() && triangles.size()<=1024);
        for(auto& t:triangles){
            check(t.is_array() && t.size()==4);
            layer.mesh.push_back({vec(t[0],-400,400),vec(t[1],-400,400),vec(t[2],-400,400),vec(t[3],0,1)});
        }
    }
    const auto& keys=doc.at("keys");
    check(keys.is_array() && keys.size()>=2 && keys.size()<=256);
    for(const auto& k:keys){
        check(k.is_array() && k.size()==2);
        float t=num(k[0],0,1);
        check(layer.keys.empty()?t==0:t>layer.keys.back().t);
        auto p=outfit?vec(k[1],0,1):vec(k[1],-320,320);
        if(travel)check(p[1]>=0 && p[2]==0 && ((t>0 && t<1) || p[0]==0));
        if(schema==2){
            auto i=layer.keys.size();
            const auto& a=doc.at("attitude");const auto& f=doc.at("framing");
            check(a.is_array() && a.size()==keys.size() && f.is_array() && f.size()==keys.size());
            auto angles=vec(a.at(i),-180,180);
            auto cameraPose=vec(f.at(i),-360,900);
            check(std::abs(angles[0])<=60 && std::abs(angles[2])<=85 && cameraPose[0]>=50 && cameraPose[1]>=8);
            layer.attitude.push_back({t,angles});layer.framing.push_back({t,cameraPose});
        }
        layer.keys.push_back({t,p});
    }
    check(layer.keys.back().t==1);
    return layer;
}
inline void ValidateViewLayer(std::string_view key,std::string_view text){(void)ReadViewLayer(key,text);}
}
