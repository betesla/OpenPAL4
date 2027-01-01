#pragma once
#include "compiler.h"
#include <stdexcept>
#include <utility>

namespace pal4::vkmods {
// A catalog lists resolved public keys, not filenames or unselected packages.
// It does not own trust decisions; fetch still goes through the signed runtime.
struct StageRef {
    std::string key,owner,digest;
};
inline bool IsStageKey(std::string_view key){
    return key.starts_with("shader/") && key!="shader/forward" && key!="shader/target";
}
template<class Fetch>
std::vector<Module> ReadStages(std::span<const StageRef> entries,std::string_view lock,
                               std::uint64_t generation,Fetch&& fetch){
    if(lock.empty() || !generation)throw std::invalid_argument("render.catalog: no active lock");
    std::set<std::string> keys;
    std::vector<Module> modules;
    for(const auto& entry:entries){
        if(!IsStageKey(entry.key))continue;
        if(!keys.insert(entry.key).second)throw std::invalid_argument("render.catalog.duplicate: "+entry.key);
        auto resource=fetch(entry.key);
        if(!resource || resource->author.empty() || resource->package!=entry.owner ||
           resource->digest.empty() || resource->digest!=entry.digest ||
           resource->lock!=lock || resource->generation!=generation)
            throw std::invalid_argument("render.catalog.stale: "+entry.key);
        // shader/ is the public stage namespace. A malformed active module is
        // a diagnostic, never silently lost because a header didn't parse.
        if(modules.size()==64)throw std::invalid_argument("render.module.count");
        modules.push_back(ReadModule(entry.owner,entry.key,resource->text));
    }
    return modules;
}
// Dependent JSON adapter avoids linking the renderer against the manager or
// host JSON library. The caller obtains status and bytes on the same thread.
template<class State,class Fetch>
std::vector<Module> ReadStages(const State& state,Fetch&& fetch){
    if(!state.at("active").template get<bool>())throw std::invalid_argument("render.catalog: inactive");
    const auto& lock=state.at("lock");
    std::vector<StageRef> entries;
    for(const auto& [key,selected]:lock.at("resources").items()){
        if(!IsStageKey(key))continue;
        const auto owner=selected.template get<std::string>();
        entries.push_back({key,owner,lock.at("packages").at(owner).at("digest").template get<std::string>()});
    }
    return ReadStages(entries,state.at("lockSha256").template get<std::string>(),
                      state.at("generation").template get<std::uint64_t>(),std::forward<Fetch>(fetch));
}


// Signed policy chooses one concrete lighting provider and where the composed
// program is used. An absent policy preserves the original local-slot behavior.
struct StageSelection { std::string scope{"slot"}, lighting; };
inline StageSelection ValidateStageSelection(StageSelection result) {
    if(result.scope!="slot" && result.scope!="global")throw std::invalid_argument("render.selection: invalid scope");
    if(!result.lighting.empty() && !IsStageKey(result.lighting))throw std::invalid_argument("render.selection: invalid lighting key");
    return result;
}
template<class Json>
StageSelection ReadStageSelection(const Json& value) {
    if(!value.is_object())throw std::invalid_argument("render.selection: expected object");
    for(auto it=value.begin();it!=value.end();++it)
        if(it.key()!="scope" && it.key()!="lighting")throw std::invalid_argument("render.selection: unknown field");
    StageSelection result;
    if(value.contains("scope"))result.scope=value.at("scope").template get<std::string>();
    if(value.contains("lighting"))result.lighting=value.at("lighting").template get<std::string>();
    return ValidateStageSelection(std::move(result));
}
// Device/quality masks can remove capabilities only. An empty mask disables
// all optional features; unsupported required stages still reject the group.
inline void LimitCapabilities(Options& options,std::string_view allowed){
    std::set<std::string> kept;
    while(!allowed.empty()){
        const auto comma=allowed.find(',');
        const std::string key(allowed.substr(0,comma));
        if(options.capabilities.contains(key))kept.insert(key);
        if(comma==allowed.npos)break;
        allowed.remove_prefix(comma+1);
    }
    options.capabilities=std::move(kept);
}
} // namespace pal4::vkmods
