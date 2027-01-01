#pragma once
#include <nlohmann/json.hpp>
#include "pose_spring.h"
#include <map>
#include <set>

namespace pal4::mods::secondary {
inline void check(bool valid) {
    if(!valid)throw std::invalid_argument("Invalid scene spring profile");
}
inline int index(const nlohmann::json& v,int lo,int hi){
    check(v.is_number_integer() && v>=lo && v<=hi);
    return v.get<int>();
}
struct Profiles {
    std::set<std::string> clips;
    std::vector<Rig> rigs;
    struct Binding {std::size_t rig{};std::array<float,8> radius{};};
    std::map<std::string,Binding> models;
    explicit Profiles(const nlohmann::json& declaration){
        if(!declaration.contains("poseProfiles"))return;
        const auto& bank=declaration.at("poseProfiles");
        const auto& entries=bank.at("rigs");
        const auto& actions=bank.at("clips");
        const auto& actors=bank.at("models");
        check(bank.size()==3 && entries.is_array() && !entries.empty() && entries.size()<=256 &&
              actions.is_array() && !actions.empty() && actions.size()<=64 &&
              actors.is_object() && !actors.empty() && actors.size()<=256);
        for(const auto& clip:actions)check(clips.insert(clip.get<std::string>()).second);
        for(const auto& j:entries){
            const auto& ids=j.at("ids");const auto& parents=j.at("parents");
            const auto& chains=j.at("chains");const auto& trunk=j.at("trunk");
            const auto& links=j.at("links");
            check(j.size()==5 && ids.is_array() && ids.size()>=3 && ids.size()<=256 &&
                  parents.is_array() && parents.size()==ids.size() && chains.is_array() &&
                  !chains.empty() && chains.size()<=ids.size() && trunk.is_array() &&
                  trunk.size()==2 && links.is_array() && links.size()==8);
            auto& r=rigs.emplace_back();
            const auto last=int(ids.size())-1;
            for(int k=0;k<=last;++k){
                r.ids.push_back(index(ids[k],-2147483647,2147483647));
                r.parents.push_back(index(parents[k],k?0:-1,k-1));
            }
            for(int k=0;k<2;++k)r.trunk[k]=index(trunk[k],0,last);
            for(int k=0;k<8;++k){
                check(links[k].is_array() && links[k].size()==2);
                for(int n=0;n<2;++n)r.links[k][n]=index(links[k][n],-1,last);
            }
            std::array<bool,256> used{};
            for(const auto& c:chains){
                check(c.is_array() && c.size()==3);
                int first=index(c[0],1,last-1),end=index(c[1],first+1,last);
                for(int i=first;i<end;++i){
                    check(!used[i] && r.parents[i+1]==i);used[i]=true;
                }
                r.chains.push_back({first,end,Kind(index(c[2],0,5))});
            }
        }
        for(const auto& [id,ref]:actors.items()){
            const auto& allowed=declaration.at("models").at(id);
            for(const auto& clip:clips)
                check(std::find(allowed.begin(),allowed.end(),clip)!=allowed.end());
            const auto& radius=ref.at("radius");
            check(ref.size()==2 && radius.is_array() && radius.size()==8);
            auto& b=models[id];
            b.rig=std::size_t(index(ref.at("rig"),0,int(rigs.size())-1));
            for(int k=0;k<8;++k){
                check(radius[k].is_number() && radius[k]>=.5 && radius[k]<=7);
                b.radius[k]=radius[k].get<float>();
            }
        }
    }
};

struct Instance {
    Rig rig;
    std::set<std::string> clips;
    int strength=100;
    Motion motion;
    std::string_view clip;
    float seconds{},drift{};
    Instance(const Profiles& profiles,const Profiles::Binding& b):rig(profiles.rigs.at(b.rig)),clips(profiles.clips){
        rig.radius=b.radius;
    }
    static void apply(void* object,std::span<Joint> value){
        auto& self=*static_cast<Instance*>(object);
        self.drift=self.motion.advance(value,self.rig,self.seconds,self.clip,self.strength);
    }
    template<class Seek> bool sample(const void* source,const std::string& name,float time,Seek seek){
        if(!clips.contains(name)){
            motion.active=false;seek();return false;
        }
        const auto before=motion.frames;
        seconds=time;clip=name;
        portable::LocalPoseScope scope(source,this,apply);
        seek();
        clip={};
        if(!scope.consumed)throw std::runtime_error("Missing local pose consumer");
        return motion.frames!=before && (motion.frames==1 || motion.frames==2 ||
                                         motion.frames==60 || motion.frames%1800==0);
    }
};
} // namespace pal4::mods::secondary
