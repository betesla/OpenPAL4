#pragma once
#include "core/extensions/locomotion/motion.h"
#include <nlohmann/json.hpp>
#include <map>
#include <array>
#include <set>
#include <vector>
#include <string>
#include <string_view>
#include <optional>
#include <stdexcept>

namespace pal4::mods::locomotion {
using Json=nlohmann::json;
using namespace pal4::locomotor;
inline constexpr auto key="rules/locomotion/plan";
inline void require(bool ok){if(!ok)throw std::invalid_argument("invalid locomotion contract");}
inline int integer(const Json& j,int lo,int hi){
    require(j.is_number_integer() && j>=lo && j<=hi);return j.get<int>();
}
inline float number(const Json& j,float lo,float hi){
    const float f=j.get<float>();require(j.is_number() && f>=lo && f<=hi);return f;
}
inline const Json& list(const Json& j,unsigned n){require(j.is_array() && j.size()==n);return j;}
inline Vec vector(const Json& j,float edge=128.f){
    list(j,3);return {number(j[0],-edge,edge),number(j[1],-edge,edge),number(j[2],-edge,edge)};
}
struct Setup {
    Vec soles[2][2]{},alternate[2][2]{};
    int count{},feet[2]{};
    std::vector<std::pair<int,int>> ids,geometry;
    std::vector<Attachment> links;
    using Shapes=std::vector<std::pair<int,int>>;
    std::vector<Shapes> geometryVariants;
    bool matchesGeometry(const std::set<std::pair<int,int>>& shapes)const{
        auto complete=[&](const Shapes& group){
            for(auto shape:group)if(!shapes.contains(shape))return false;
            return !group.empty();
        };
        if(complete(geometry))return true;
        for(const auto& group:geometryVariants)if(complete(group))return true;
        return false;
    }
};
struct Plan {
    Options options;
    float pace{},distance{},minLeg{},maxLeg{};
    bool stairs{},trace{};
    int pelvis{},waist{},spine{},legs[2][4]{};
    std::vector<std::string> clips,suffixes;
    std::map<std::string,Setup,std::less<>> models;
    const Setup* find(std::string_view model)const{
        auto it=models.find(model);
        if(it!=models.end())return &it->second;
        const Setup* best=nullptr;
        std::size_t size=0;
        for(auto& [prefix,config]:models)if(prefix.size()>size && model.starts_with(prefix))
            for(auto& s:suffixes)if(model.substr(prefix.size()).starts_with(s)){
                size=prefix.size();best=&config;
            }
        return best;
    }
};
inline Plan parse(const Json& j,const Json& settings){
    Plan p;
    require(integer(j.at("format"),1,1)==1);
    const auto option=[&](const char* name,int high){
        const auto field=j.at("controls").at(name).get<std::string>();
        return integer(settings.at(field),0,high);
    };
    p.options.blendTime=.001f*option("blend_ms",2000);
    p.options.turnTime=.001f*option("turn_ms",2000);
    p.options.body=.01f*option("body",200);
    p.options.ik=.01f*option("grounding",100);
    p.stairs=option("walk_stairs",1)!=0;
    p.trace=option("diagnostics",1)!=0;
    const auto& durations=list(j.at("blend"),3);
    p.options.start=number(durations[0],0,4);
    p.options.change=number(durations[1],0,4);
    p.options.stop=number(durations[2],0,4);
    p.pace=number(j.at("pace"),1,500);
    p.distance=number(j.at("maxStep"),.05f,50);
    const auto& lengths=list(j.at("legRange"),2);
    p.minLeg=number(lengths[0],1,512);p.maxLeg=number(lengths[1],p.minLeg+.01f,512);
    for(const auto& c:list(j.at("clips"),3)){
        auto text=c.get<std::string>();require(!text.empty() && text.size()<=64);
        p.clips.push_back(text);
    }
    const auto& suffix=j.at("suffixes");require(suffix.is_array() && suffix.size()<=16);
    for(const auto& s:suffix){require(s.is_string() && !s.get_ref<const std::string&>().empty());p.suffixes.push_back(s.get<std::string>());}
    auto id=[](const Json& x){return integer(x,0,0x7fffffff);};
    p.pelvis=id(j.at("root"));p.waist=id(j.at("waist"));p.spine=id(j.at("chest"));
    std::set<int> used{p.pelvis,p.waist,p.spine};
    for(int i=0;i<2;i++){
        const auto& v=list(list(j.at("legs"),2)[i],4);
        for(int k=0;k<4;k++)used.insert(p.legs[i][k]=id(v[k]));
    }
    require(used.size()==11);
    auto contacts=[](const Json& c,Vec (&out)[2][2]){
        for(int side=0;side<2;side++){
            const auto& pair=list(list(c,2)[side],2);
            for(int row=0;row<2;row++)out[side][row]=vector(pair[row]);
            require((out[side][0]-out[side][1]).length()>.1f);
        }
    };
    const auto& models=j.at("models");require(models.is_object() && !models.empty() && models.size()<=128);
    for(auto& [name,model]:models.items()){
        require(!name.empty() && name.size()<=64);
        auto& s=p.models[name];contacts(model.at("soles"),s.soles);
        if(!model.contains("alternate"))continue;
        const auto& alt=model.at("alternate");contacts(alt.at("soles"),s.alternate);
        s.count=integer(alt.at("joints"),11,capacity);
        auto slot=[&](const Json& x){return integer(x,0,s.count-1);};
        for(int i=0;i<2;i++)s.feet[i]=slot(list(alt.at("feet"),2)[i]);
        for(auto& row:alt.at("check")){list(row,2);s.ids.emplace_back(slot(row[0]),id(row[1]));}
        for(auto& row:alt.at("geometry")){list(row,2);s.geometry.emplace_back(integer(row[0],1,10000000),integer(row[1],1,10000000));}
        require(!s.ids.empty() && s.ids.size()<=capacity && !s.geometry.empty() && s.geometry.size()<=32);
        // Additional complete topology signatures for the same skeleton,
        // contacts and accessory links. Never pool matches across variants.
        if(alt.contains("geometryVariants")){
            const auto& variants=alt.at("geometryVariants");
            require(variants.is_array() && !variants.empty() && variants.size()<=16);
            for(const auto& group:variants){
                require(group.is_array() && !group.empty() && group.size()<=32);
                auto& shapes=s.geometryVariants.emplace_back();
                std::set<std::pair<int,int>> unique;
                for(const auto& row:group){
                    list(row,2);
                    auto shape=std::pair{integer(row[0],1,10000000),integer(row[1],1,10000000)};
                    require(unique.insert(shape).second);
                    shapes.push_back(shape);
                }
            }
        }
        std::set<int> targets;
        for(auto& row:alt.at("attachments")){
            Attachment a;
            a.slot=slot(row.at("slot"));a.owner=slot(row.at("parent"));
            require(targets.insert(a.slot).second);
            if(row.contains("tread")){
                const auto& m=list(row.at("tread"),4);a.onStep=true;
                a.rest.right=vector(m[0],1.01f);a.rest.up=vector(m[1],1.01f);
                a.rest.at=vector(m[2],1.01f);a.rest.pos=vector(m[3]);
                require((a.rest.right.cross(a.rest.up)-a.rest.at).length()<.025f &&
                        std::abs(a.rest.right.length()-1)<.01f && std::abs(a.rest.up.length()-1)<.01f);
            }
            s.links.push_back(a);
        }
        for(const auto& a:s.links)require(!targets.contains(a.owner));
    }
    return p;
}
}
namespace pal4::mods {
inline void CheckLocomotion(const nlohmann::json& plan,const nlohmann::json& settings){
    (void)locomotion::parse(plan,settings);
}
}
