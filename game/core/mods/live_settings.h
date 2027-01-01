#pragma once
#include "core/mods/mods.h"

// Resolve all authors against one immutable base lock. The returned profile
// is a candidate only; callers must commit under their own revision lock.
namespace pal4::mods::live_settings {
inline Json plan_all(const Library& library,const Json& expectedLock,const Json& profile,const Json& owners) {
    if(!expectedLock.is_object() || !expectedLock.contains("packages") || !owners.is_object() || owners.empty() || owners.size()>64)
        fail("live.invalid","","owners","Expected bounded setting authors");
    auto next=profile;
    if(!next.contains("settings"))next["settings"]=Json::object();
    for(const auto& [owner,record]:owners.items()) {
        if(!expectedLock.at("packages").contains(owner) || !library.contains(owner))
            fail("live.owner",owner,"owner","Owner is not active in the signed lock");
        const auto& package=library.at(owner);
        if(package.verified_signer.empty() || package.manifest.value("digest",std::string{})!=
           expectedLock.at("packages").at(owner).value("digest",std::string{}) ||
           record.at("digest")!=expectedLock.at("packages").at(owner).at("digest"))
            fail("live.identity",owner,"digest","Signed package differs from lock");
        const auto& edits=record.at("edits");
        if(!edits.is_object() || edits.empty() || edits.size()>64)
            fail("live.invalid",owner,"edits","Expected bounded setting changes");
        const auto specs=package.manifest.value("settings",Json::object());
        if(!next["settings"].contains(owner))next["settings"][owner]=Json::object();
        for(const auto& [key,value]:edits.items()) {
            if(!specs.contains(key) || !specs.at(key).is_object() ||
               !specs.at(key).value("live",false))
                fail("live.permission",owner,key,"Setting is not declared live");
            next["settings"][owner][key]=value;
        }
    }
    const auto baseline=resolve(catalog(library),profile,expectedLock);
    if(baseline!=expectedLock)fail("live.stale","","lock","Profile or resolved lock changed");
    const auto proposed=resolve(catalog(library),next,expectedLock);
    auto before=expectedLock,after=proposed;before.erase("settings");after.erase("settings");
    if(before!=after)fail("live.graph","","lock","Live change affects another lock field");
    return {{"profile",next},{"lock",proposed},{"lockSha256",sha256(proposed.dump())}};
}
inline Json plan(const Library& library,const Json& lock,const Json& profile,const std::string& owner,const Json& edits){
    if(!lock.at("packages").contains(owner))fail("live.owner",owner,"owner","Owner is not active");
    return plan_all(library,lock,profile,Json{{owner,{{"digest",lock.at("packages").at(owner).at("digest")},{"edits",edits}}}});
}
}
