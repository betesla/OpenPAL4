#pragma once
#include "story_actions.h"
#include <nlohmann/json.hpp>
namespace pal4::mods {
inline portable::CombatLineup ReadFormation(const nlohmann::json& doc){
    using Json=nlohmann::json;
    auto number=[](const Json& v,const char* field){
        if(!v.is_number_integer() || v<0 || v>65535)throw std::invalid_argument(field);
        return v.get<unsigned>();
    };
    if(!doc.is_object())throw std::invalid_argument("formation: expected object");
    for(const auto& [k,v]:doc.items())
        if(k!="limit" && k!="temporary_roles" && k!="enemy_hud" && k!="guests" && k!="schema")
            throw std::invalid_argument("unknown field "+k);
    if(doc.contains("schema") && number(doc.at("schema"),"schema")!=1)throw std::invalid_argument("schema");
    portable::CombatLineup rules;
    rules.limit=number(doc.at("limit"),"limit");
    if(doc.contains("temporary_roles")){
        const auto& ids=doc.at("temporary_roles");
        if(!ids.is_array() || ids.size()>4)throw std::invalid_argument("temporary_roles: expected at most four base IDs");
        for(const auto& id:ids)rules.temporary_roles.push_back(number(id,"temporary_roles"));
    }
    rules.guests=doc.value("guests",std::vector<std::string>{});
    rules.enemy_hud=doc.value("enemy_hud",false);
    rules.Validate();
    return rules;
}
}
