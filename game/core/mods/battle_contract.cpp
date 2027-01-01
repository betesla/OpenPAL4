#include "battle_contract.h"
#include "battle_framework.h"
#include "core/mods/battle_director.h"
#include <algorithm>

namespace pal4::mods {
void ValidateBattleFramework(const Json& lock,const Library& library) {
    constexpr auto key="battle/framework",api="battle.framework";
    const auto& providers=lock.at("providers");
    const auto& resources=lock.at("resources");
    if(resources.contains("battle/director") || providers.contains("battle.director")){
        constexpr auto path="battle/director",service="battle.director";
        std::string selected;
        try{
            director::require(!providers.contains(api) && !resources.contains(key),"choose one battle owner");
            selected=resources.at(path).get<std::string>();
            director::require(providers.at(service)==Json::array({selected}),"select one matching battle director");
            const auto& pkg=library.at(selected);
            const auto& manifest=pkg.manifest;
            director::require(!pkg.verified_signer.empty() && manifest.at("digest")==lock.at("packages").at(selected).at("digest"),
                              "unverified battle director");
            const auto& caps=manifest.at("requires").at("capabilities");
            for(auto cap:{"vk.battle.director@1","vk.save.branch@1"})
                director::require(lock.contains("saveBranch") && std::find(caps.begin(),caps.end(),cap)!=caps.end(),
                                  "battle director requires a private campaign");
            const auto& offer=manifest.at("provides").at(service);
            const auto& fn=offer.at("structured").at("step");
            director::require(!offer.value("multi",false) && matches(offer.at("version").get<std::string>(),"^1.0.0") &&
                fn.at("input")=="json" && fn.at("output")=="json" && !fn.contains("state"),"expected stateless step(json)");
            const auto& text=pkg.files.at(manifest.at("resources").at(path).get<std::string>());
            director::require(text.size()<=16384,"oversize battle director");
            auto spec=director::parse(parse_json(text,path));
            (void)director::configure(spec,lock.at("settings").value(selected,Json::object()));
        }catch(const std::exception& e){ fail("battle.director",selected,path,e.what()); }
        return;
    }
    if(!providers.contains(api) && !resources.contains(key))return;
    if(!providers.contains(api) || providers.at(api).size()!=1 || !resources.contains(key) ||
       providers.at(api).at(0)!=resources.at(key))
        fail("battle.owner","",key,"Select matching framework and rules from one owner");
    const auto owner=resources.at(key).get<std::string>();
    const auto& package=library.at(owner);
    if(package.verified_signer.empty() || package.manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
        fail("battle.trust",owner,key,"Unverified battle rules");
    const auto& offer=package.manifest.at("provides").at(api);
    if(offer.value("multi",false) || !matches(offer.at("version").get<std::string>(),"^1.0.0"))
        fail("battle.version",owner,api,"Expected one battle.framework@1");
    for(const auto* method:{"initiative","choose","impact","settle"}){
        if(!offer.contains("methods") ||
           std::find(offer.at("methods").begin(),offer.at("methods").end(),method)==offer.at("methods").end())
            fail("battle.method",owner,method,"Missing battle policy");
        if(package.manifest.contains("functions"))for(const auto& fn:package.manifest.at("functions"))
            if(fn.at("name")==method && !fn.at("key").get_ref<const std::string&>().ends_with("(i32)->i32"))
                fail("battle.method",owner,method,"Expected i32 policy");
    }
    const auto& bytes=package.files.at(package.manifest.at("resources").at(key).get<std::string>());
    try {
        const auto rules=ParseBattleFramework(bytes);
        if(!rules.ai.empty()){
            const auto& method=offer.at("structured").at(rules.ai);
            if(method.at("input")!="json" || method.at("output")!="json" || method.contains("state"))
                throw std::invalid_argument("Expected stateless battle AI (json)->json");
        }
    }
    catch(const std::exception& e){fail("battle.invalid",owner,key,e.what());}
}
}
