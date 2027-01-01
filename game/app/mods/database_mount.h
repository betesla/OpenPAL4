#pragma once
#include "p0_bridge.h"
#include "core/mods/database_plan.h"
namespace pal4::mods {
inline void InstallDatabaseRules(){
    // Unrelated hot reloads publish a new mount but need not re-read the
    // chapter database. Preserve XP provenance while the signed edits match.
    using Sources=std::map<std::string,std::pair<std::string,std::string>>;
    static thread_local Sources previous;
    Sources current;
    db::Builder builder;
    for(const auto& [key,file]:SelectedContent("rules/database/")){
        current.emplace(key,std::pair{file.package+":"+file.author,file.text});
        builder.add(file.package,db::Json::parse(file.text),file.text.size());
    }
    if(portable::databasePlan && current==previous)return;
    previous=std::move(current);
    portable::MountDatabasePlan(builder.count?
        std::make_shared<const portable::DatabasePlan>(builder.finish()):nullptr);
}
} // namespace pal4::mods
