#pragma once
#include "core/session/game_session.h"
#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include <algorithm>
#include <map>
namespace pal4::mods::mounts {
// Selection refers to a definition; the inventory is re-enumerated at
// take-off. No old inventory instance or arena pointer escapes the menu.
struct Vehicle {unsigned id{};std::string name,model,texture;};
inline thread_local std::map<std::pair<std::string,unsigned>,unsigned> choice;
inline std::vector<Vehicle> available(const portable::ChapterHost& h,unsigned type){
    std::map<unsigned,Vehicle> seen;
    if(h.player_equipment)for(const auto& item:h.player_equipment->Instances()){
        if(item.snapshot.type!=type || seen.contains(item.definition))continue;
        Vehicle v;v.id=item.definition;
        for(const auto& f:item.snapshot.fields){
            if(f.name=="EA_NAME")v.name=std::get<std::string>(f.value);
            if(f.name=="EA_MODEL")v.model=std::get<std::string>(f.value);
            if(f.name=="EA_TEXTURE")v.texture=std::get<std::string>(f.value);
        }
        auto safe=[](const std::string& s){return s.size()<=64 && s.find_first_not_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;};
        if(!v.name.empty() && !v.model.empty() && safe(v.model) && safe(v.texture))seen.emplace(v.id,std::move(v));
    }
    std::vector<Vehicle> result;
    for(auto& [id,v]:seen)result.push_back(std::move(v));
    return result;
}
inline Vehicle resolve(const portable::ChapterHost& h,unsigned slot,unsigned type,const std::string& owner){
    auto options=available(h,type);
    auto pref=choice.find({owner,slot});
    if(pref!=choice.end())for(auto& v:options)if(v.id==pref->second)return v;
    if(h.player_equipment)for(const auto& item:h.player_equipment->Instances())
        if(item.sequence==h.players.Slots().at(slot).equipment[0])for(auto& v:options)if(v.id==item.definition)return v;
    return options.empty()?Vehicle{}:options.front();
}
}
