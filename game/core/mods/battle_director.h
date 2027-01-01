#pragma once
#include "core/mods/battle_port.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <set>

namespace pal4::mods::director {
using Json=nlohmann::json;
inline void require(bool test,const char* why){ if(!test)throw std::invalid_argument(why); }
inline int integer(const Json& v,int lo,int hi){
    require(v.is_number_integer() && v>=lo && v<=hi,"director number outside limits");
    return v.get<int>();
}
struct Spec {
    bool loadout{},presentation{},affinity{};
    std::string enabledBy,gamepadBy;
    BattleBindings bindings;
    std::set<unsigned> spells;
    std::set<std::string> cues;
};
inline Spec parse(const Json& data) {
    Spec spec;
    require(data.is_object() && integer(data.at("schema"),1,1)==1,"invalid director configuration");
    for(const auto& [key,_]:data.items())
        require(key=="schema" || key=="effects" || key=="learnable" || key=="loadout" ||
                key=="affinity" || key=="presentation" || key=="enabledBy" || key=="gamepadBy" || key=="bindings","unknown director field");
    for(const auto* name:{"enabledBy","gamepadBy"}){
        if(!data.contains(name))continue;
        auto key=data.at(name).get<std::string>();
        require(!key.empty() && key.size()<=64 && key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==key.npos,"invalid director setting");
        (std::string_view(name)=="enabledBy"?spec.enabledBy:spec.gamepadBy)=std::move(key);
    }
    if(data.contains("bindings")){
        const auto& keys=data.at("bindings");
        require(keys.is_object() && keys.size()<=48,"invalid director input budget");
        for(const auto& [key,v]:keys.items()){
            const auto value=integer(v,0,63);
            const bool named=key=="Shift" || (key.size()==1 && key[0]>='A' && key[0]<='Z');
            const bool pad=key.starts_with("Pad.") && key.size()>4 && key.size()<=36 &&
                key.find_first_not_of("abcdefghijklmnopqrstuvwxyz+",4)==key.npos;
            require((named || pad) && value!=int(BattleInput::Cancel),"invalid director shortcut");
            spec.bindings.commands.emplace(key,static_cast<BattleInput>(value));
        }
    }
    if(data.contains("presentation"))spec.presentation=data.at("presentation").get<bool>();
    if(data.contains("loadout"))spec.loadout=data.at("loadout").get<bool>();
    if(data.contains("affinity"))spec.affinity=data.at("affinity").get<bool>();
    const auto& spells=data.at("learnable");
    const auto& cues=data.at("effects");
    require(spells.is_array() && spells.size()<=128 && cues.is_array() && cues.size()<=256,"invalid director budget");
    for(const auto& id:spells)
        require(spec.spells.insert(static_cast<unsigned>(integer(id,1,2147483647))).second,"duplicate learning key");
    for(const auto& cue:cues){
        const auto& name=cue.get_ref<const std::string&>();
        require(name.size()<=48 && !name.empty() && name.find_first_not_of(
            "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")==name.npos && spec.cues.insert(name).second,
            "invalid or duplicate director effect");
    }
    return spec;
}
// Finite presentation-only envelopes. No asset paths or camera tokens.
struct Pulse {
    int ms{},yaw{},back{},shake{};
};
inline Pulse pulse(const Json& x){
    require(x.is_array() && x.size()==4,"invalid camera pulse");
    return {integer(x[0],0,4000),integer(x[1],-120,120),integer(x[2],0,40),integer(x[3],0,100)};
}
inline bool configure(Spec& spec,const Json& settings){
    if(!spec.gamepadBy.empty())spec.bindings.gamepad=settings.at(spec.gamepadBy).get<bool>();
    return spec.enabledBy.empty() || settings.at(spec.enabledBy).get<bool>();
}
inline std::vector<BattleLabel> labels(const Json& rows) {
    std::vector<BattleLabel> out;
    require(rows.is_array() && !rows.empty() && rows.size()<=64,"invalid director labels");
    bool exit=false;
    for(const auto& r:rows) {
        require(r.is_array() && r.size()==6,"invalid director row");
        auto str=r[0].get<std::string>();
        require(!str.empty() && str.size()<=240 && str.find('\0')==str.npos,"invalid director text");
        const int x=integer(r[1],0,799),y=integer(r[2],0,599);
        const int w=integer(r[3],1,800-x),h=integer(r[4],1,600-y);
        const int key=integer(r[5],-1,63);
        if(key>=0){
            require(w>=32 && h>=24,"director button too small");
            for(const auto& b:out)if(b.button)require(b.x>=x+w || x>=b.x+b.width || b.y>=y+h || y>=b.y+b.height,
                "director buttons overlap");
            exit|=key==static_cast<int>(BattleInput::Cancel);
        }
        out.push_back({std::move(str),x,y,w,h,static_cast<BattleInput>(key<0?0:key),key>=0});
    }
    require(exit,"director needs a native return control");
    return out;
}
struct Vitals {int hp,mp,qi;};
inline std::vector<Vitals> receipt(const Json& values,const std::vector<Vitals>& maxima,
                                   std::size_t allies,int result,bool escape) {
    require(values.is_array() && values.size()==maxima.size() && allies && allies<maxima.size(),"invalid actor receipt count");
    bool friendly=false,hostile=false;
    std::vector<Vitals> out;
    for(std::size_t i=0;i<values.size();++i){
        const auto& r=values[i];
        require(r.is_array() && r.size()==3,"invalid actor receipt");
        const auto& limit=maxima[i];
        out.push_back({integer(r[0],0,limit.hp),integer(r[1],0,limit.mp),integer(r[2],0,limit.qi)});
        if(out.back().hp)(i<allies?friendly:hostile)=true;
    }
    require((result==1 && friendly && !hostile) || (result==2 && !friendly && hostile) ||
            (result==3 && escape && friendly && hostile),"director outcome disagrees with roster");
    return out;
}
} // namespace pal4::mods::director
