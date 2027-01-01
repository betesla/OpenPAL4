#pragma once
#include "core/mods/mods.h"
#include "core/session/interaction.h"
#include <algorithm>
#include <cmath>
namespace pal4::mods {
inline constexpr const char* interactionKeys[]{"interaction/save-point","interaction/leader","interaction/combat"};
inline void ReadInteraction(interaction::Rules& rules,std::string_view key,const Json& doc){
    auto check=[](bool ok){if(!ok)throw std::invalid_argument("invalid interaction policy");};
    auto fields=[&](const Json& row,std::initializer_list<std::string_view> names){
        check(row.is_object() && row.size()==names.size());
        for(auto name:names)check(row.contains(std::string(name)));
    };
    auto text=[&](const Json& value,unsigned limit){
        auto s=value.get<std::string>();
        check(!s.empty() && s.size()<=limit && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;}));
        return s;
    };
    auto id=[&](const Json& value){
        auto s=text(value,32);
        check(s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==s.npos);
        return s;
    };
    auto number=[&](const Json& value,int max){
        check(value.is_number_integer() && value>=0 && value<=max);
        return value.get<unsigned>();
    };
    check(number(doc.at("schema"),1)==1);
    if(key==interactionKeys[0]){
        rules.projectVitals=doc.contains("persistence");
        if(rules.projectVitals){
            fields(doc,{"schema","refill","persistence"});
            check(doc["persistence"]=="vitals/1" && doc["refill"]=="beforeOpen");
        }else fields(doc,{"schema","refill"});
        check(doc["refill"]=="beforeOpen" || doc["refill"]=="afterClose");
        rules.refillFirst=doc["refill"]=="beforeOpen";
    }else if(key==interactionKeys[1]){
        fields(doc,{"schema","worlds","carry","rotate","order","button","standIns","storyLeader","stories","plotAnchors"});
        rules.rotate=doc.at("rotate").get<bool>();rules.order=doc.at("order").get<bool>();
        rules.carry=doc.at("carry").get<bool>();rules.standIns=doc.at("standIns").get<bool>();
        rules.storyLeader=number(doc.at("storyLeader"),3);
        rules.leaderButton=text(doc.at("button"),24);
        check(doc["worlds"].is_array() && !doc["worlds"].empty() && doc["worlds"].size()<=64);
        for(const auto& row:doc["worlds"])check(rules.worlds.insert(id(row)).second);
        check(doc["stories"].is_object());
        for(const auto& [world,entries]:doc["stories"].items()){
            check(rules.worlds.contains(world) && entries.is_array() && entries.size()<=128);
            for(const auto& entry:entries){
                auto declaration=text(entry,96);
                check(declaration.starts_with("void ") && declaration.ends_with("()") &&
                      declaration.substr(5,declaration.size()-7).find_first_not_of(
                          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos);
                rules.stories[world].push_back(declaration);
            }
        }
        check(doc["plotAnchors"].is_array() && doc["plotAnchors"].size()<=32);
        for(const auto& a:doc["plotAnchors"]){
            fields(a,{"world","area","slot","point","radius","npc","angle","entry"});
            interaction::Anchor anchor;
            anchor.world=id(a.at("world"));anchor.area=id(a.at("area"));
            anchor.slot=number(a.at("slot"),3);
            check(rules.worlds.contains(anchor.world) && a["point"].is_array() && a["point"].size()==3);
            anchor.point=a.at("point").get<std::array<float,3>>();
            for(auto v:anchor.point)check(std::isfinite(v) && std::abs(v)<1000000);
            anchor.radius=a.at("radius").get<float>();check(anchor.radius>0 && anchor.radius<=500);
            anchor.npc=id(a.at("npc"));anchor.entry=text(a.at("entry"),96);
            check(anchor.entry.starts_with("void ") && anchor.entry.ends_with("()"));
            anchor.angle=a.at("angle").get<float>();
            check(std::isfinite(anchor.angle) && std::abs(anchor.angle)<=360);
            rules.anchors.push_back(anchor);
        }
    }else if(key==interactionKeys[2]){
        fields(doc,{"schema","action","rank","when","button","prompt","binding"});
        check(doc["action"]=="victory");
        rules.rank=number(doc.at("rank"),4);
        rules.command=text(doc.at("button"),24);
        rules.prompt=text(doc.at("prompt"),72);
        rules.binding=text(doc.at("binding"),12);
        check(rules.binding=="Escape" || rules.binding=="F9" || rules.binding=="F11");
        check(doc["when"].is_array() && !doc["when"].empty());
        for(const auto& v:doc["when"]){
            check(v=="opening" || v=="acting" || v=="commands");
            check(rules.phases.insert(v.get<std::string>()).second);
        }
    }else check(false);
}
inline void ValidateInteractions(const Json& lock,const Library& lib){
    interaction::Rules rules;
    for(auto key:interactionKeys){
        if(!lock.at("resources").contains(key))continue;
        auto owner=lock.at("resources").at(key).get<std::string>();
        try{
            const auto& p=lib.at(owner);
            const auto& data=p.files.at(p.manifest.at("resources").at(key).get<std::string>());
            const auto& caps=p.manifest.at("requires").at("capabilities");
            if(p.verified_signer.empty() || p.manifest.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               data.size()>32768 || std::find(caps.begin(),caps.end(),"vk.interaction@1")==caps.end())
                throw std::invalid_argument("expected signed locked interaction provider");
            ReadInteraction(rules,key,parse_json(data,key));
            if(std::string_view(key)==interactionKeys[0] && rules.refillFirst){
                if(rules.projectVitals){
                    if(!caps.is_array() || std::find(caps.begin(),caps.end(),"vk.layer.namespaces@1")==caps.end())
                        throw std::invalid_argument("vital projection requires a signed layer writer");
                    continue;
                }
                // Refill changes real vitals before the native DAT encoder runs.
                // A branch owned only by an unrelated writer is not sufficient.
                if(!caps.is_array() || std::find(caps.begin(),caps.end(),"vk.save.branch@1")==caps.end() ||
                   lock.value("saveBranch",std::string{}).size()!=64)
                    throw std::invalid_argument("early save-point refill requires its own private branch declaration");
            }
        }catch(const std::exception& e){fail("interaction.policy",owner,key,e.what());}
    }
}
}
