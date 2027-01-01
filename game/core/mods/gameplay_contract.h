#pragma once
#include "party.h"
#include "mods.h"
#include "reward_rules.h"
#include "world_spawns.h"

namespace pal4::mods {
inline void ValidateGameplay(const Json& lock,const Library& library,const Party& party){
    std::set<std::pair<std::string,std::string>> spawns;
    std::set<std::string> policies;
    for(const auto& [key,id]:lock.at("resources").items()){
        const bool world=key.starts_with("rules/world/");
        if(!world && !key.starts_with("rules/rewards/"))continue;
        auto owner=id.get<std::string>();
        try{
            const auto& file=library.at(owner);
            const auto& m=file.manifest;
            awards::need(!file.verified_signer.empty() && m.at("digest")==lock.at("packages").at(owner).at("digest"),
                         "expected locked signed gameplay file");
            const auto& caps=m.at("requires").at("capabilities");
            const auto required=world?"vk.world.spawns@1":"vk.battle.rewards@1";
            awards::need(caps.is_array() && std::find(caps.begin(),caps.end(),required)!=caps.end(),required);
            const auto& text=file.files.at(m.at("resources").at(key).get<std::string>());
            if(world){
                for(const auto& spawn:ParseWorldSpawns(text)){
                    awards::need(spawns.size()<512 && spawns.emplace(owner,spawn.id).second,"duplicate or excessive spawn");
                }
                continue;
            }
            awards::need(!key.ends_with("/") && text.size()<=16384 && policies.size()<64 &&
                         policies.insert(owner).second,"one bounded reward policy per owner");
            auto spec=parse_json(text,key);
            awards::validate(spec);
            if(spec.contains("handler")){
                const auto& api=m.at("provides").at("battle.rewards");
                const auto& method=api.at("structured").at(spec.at("handler").get<std::string>());
                const auto& providers=lock.at("providers").at("battle.rewards");
                awards::need(std::find(providers.begin(),providers.end(),owner)!=providers.end() &&
                    matches(api.at("version").get<std::string>(),"^1.0.0") &&
                    method.at("input")=="json" && method.at("output")=="json","expected own battle.rewards provider");
            }else for(const auto& [item,amount]:awards::parse(spec.at("grant")).items)
                awards::need(party.persistent().contains(owner) && party.hasItem(owner,item),"undefined private reward item");
        }catch(const std::exception& e){fail(world?"world.invalid":"rewards.invalid",owner,key,e.what());}
    }
}
}
