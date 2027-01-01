#pragma once
#include "core/mods/database_plan.h"
#include "mods.h"
namespace pal4::mods {
inline void ValidateDatabase(const Json& lock,const Library& library){
    db::Builder builder;
    const auto& resources=lock.at("resources");
    std::string owner,key;
    try{
        for(auto& [path,id]:resources.items()){
            if(!path.starts_with("rules/database/"))continue;
            key=path;owner=id.get<std::string>();
            const auto& file=library.at(owner);
            const auto& m=file.manifest;
            db::require(!file.verified_signer.empty() && m.at("digest")==lock.at("packages").at(owner).at("digest"),
                        "expected signed, locked database resource");
            const auto& caps=m.at("requires").at("capabilities");
            if(resources.contains("vfs/pal4db.db") || resources.contains("stream/pal4db.db"))
                throw db::Conflict("cannot overlay and incrementally patch pal4db.db");
            const auto& text=file.files.at(m.at("resources").at(path).get<std::string>());
            db::require(text.size()<=262144,"database patch too large");
            auto data=parse_json(text,path);
            const bool suite=data.at("schema")==2;
            auto has=[&](const char* cap){return caps.is_array() && std::find(caps.begin(),caps.end(),cap)!=caps.end();};
            db::require(suite?(has("vk.rules.database@2") && has("vk.save.branch@1")):has("vk.rules.database@1"),
                        "requires matching database capability; schema 2 also requires vk.save.branch@1");
            db::require(!data.value("bulk",false) || (suite && has("vk.rules.bulk@1")),"requires vk.rules.bulk@1");
            builder.add(owner,data,text.size());
        }
        if((builder.plan.tables.contains("Good") || builder.plan.tables.contains("ShopProperty")) && (resources.contains("vfs/shopdb.db") || resources.contains("stream/shopdb.db")))
            throw db::Conflict("cannot overlay and incrementally patch shopdb.db");
        (void)builder.finish();
    }catch(const ModError&){throw;}
    catch(const db::Conflict& e){fail("database.conflict",owner,key,e.what());}
    catch(const std::exception& e){fail("database.invalid",owner,key,e.what());}
}
} // namespace pal4::mods
