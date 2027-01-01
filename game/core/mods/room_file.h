#pragma once
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <algorithm>

namespace pal4::mods::room {
inline void validate(const nlohmann::json& d){
    auto need=[](bool c){if(!c)throw std::invalid_argument("invalid network room declaration");};
    need(d.is_object() && d.size()==8 && d.at("schema")==1 && d.at("schema").is_number_integer() &&
         d.at("edition").is_number_integer() && d.at("edition")>=1 && d.at("edition")<=65535);
    for(auto key:{"title","prefix"}){
        const auto& str=d.at(key).get_ref<const std::string&>();
        need(!str.empty() && str.size()<=36 && str.find_first_of("<>&\r\n")==str.npos);
    }
    auto list=[&](const char* key,unsigned count){
        const auto& a=d.at(key);need(a.is_array() && a.size()==count);
        for(auto& v:a){
            const auto& s=v.get_ref<const std::string&>();
            need(!s.empty() && s.size()<=32 && s.find_first_not_of(
               "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")==s.npos);
        }
    };
    list("models",4);list("variants",4);list("clips",7);
    auto& one=d.at("once");need(one.is_array() && one.size()<=7);
    for(const auto& n:one)need(n.is_number_integer() && n>=0 && n<7);
}
inline void contract(const nlohmann::json& manifest,const nlohmann::json& lock,const std::string& owner){
    auto& caps=manifest.at("requires").at("capabilities");
    auto& policy=manifest.at("provides").at("room.policy").at("structured").at("policy");
    auto& providers=lock.at("providers").at("room.policy");
    if(!caps.is_array() || std::find(caps.begin(),caps.end(),"vk.network.room@1")==caps.end() ||
       std::find(caps.begin(),caps.end(),"vk.save.branch@1")==caps.end() ||
       !lock.contains("saveBranch") || policy.at("input")!="json" || policy.at("output")!="json" ||
       !providers.is_array() || providers.size()!=1 || providers.at(0)!=owner)
        throw std::invalid_argument("room requires private branch and a single signed policy");
}
}
