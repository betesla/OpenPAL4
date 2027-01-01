#pragma once
#include "../mods/mods.h"

namespace pal4::mods {
// Validate the signed value schemas before accepting a live generation.
// This header belongs to the MOD adapter; stock save I/O never links a VM.
inline void CheckLayerPolicies(const Json& resources,const Library& library) {
    // Each resource kind uses a distinct, host-assigned namespace. Two
    // unrelated writers may share one signed package, never a value slot.
    for(const auto& [name,selected]:resources.items()){
        if(!name.starts_with("economy/venue/"))continue;
        const auto id=selected.get<std::string>();
        const auto& package=library.at(id);
        if(name!="economy/venue/"+id || package.verified_signer.empty())
            fail("layer.owner",id,name,"Expected a private signed venue wallet");
        const auto& data=package.files.at(package.manifest.at("resources").at(name).get<std::string>());
        if(data.size()>1024)fail("layer.invalid",id,name,"Oversized venue wallet");
        const auto doc=parse_json(data,name);
        if(!doc.is_object() || doc.size()!=2 || !doc.contains("schema") || doc.at("schema")!=1 ||
           !doc.contains("maxDebit") || !doc.at("maxDebit").is_number_integer() ||
           doc.at("maxDebit")<1 || doc.at("maxDebit")>500000)
            fail("layer.invalid",id,name,"Invalid venue allowance");
    }
    for(const auto* key:{"story/entry","economy/replacement","actor/outfit","economy/offer"}){
        if(!resources.contains(key))continue;
        const auto id=resources.at(key).get<std::string>();
        const auto& package=library.at(id);
        if(package.verified_signer.empty())
            fail("layer.owner",id,key,"Requires a signed layer owner");
        if(std::string_view(key)!="actor/outfit" && std::string_view(key)!="economy/offer")continue;
        const auto& data=package.files.at(package.manifest.at("resources").at(key).get<std::string>());
        if(data.size()>16384)fail("layer.invalid",id,key,"Oversized overlay policy");
        const auto policy=parse_json(data,key);
        auto integer=[&](const char* k,int lo,int hi){
            return policy.contains(k) && policy.at(k).is_number_integer() &&
                   policy.at(k)>=lo && policy.at(k)<=hi;
        };
        auto text=[&](const char* k,std::size_t cap=255){
            if(!policy.contains(k) || !policy.at(k).is_string())return false;
            const auto& value=policy.at(k).get_ref<const std::string&>();
            return !value.empty() && value.size()<=cap && value.find('\0')==value.npos;
        };
        const bool valid=std::string_view(key)=="actor/outfit" ?
            text("appearance") && integer("role",1,INT32_MAX) :
            text("item",246) && policy.at("item").get_ref<const std::string&>().starts_with(id+"/") &&
            text("event") && integer("price",1,INT32_MAX) && integer("attack",0,1000000) &&
            (!policy.contains("title") || text("title"));
        if(!valid)fail("layer.invalid",id,key,"Invalid signed overlay policy");
    }
}
}
