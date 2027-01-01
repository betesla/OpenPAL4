#pragma once
#include "core/saves/layer_archive.h"
#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>

namespace pal4::portable {

// Installed identities and migration routines come from the host, never the save.
// Callers receive copies so failed imports cannot damage the still-loaded branch.
struct LayerBinding {
    std::string author;
    std::uint32_t schema{1};
    std::function<bool(std::string_view)> compatible;
    std::function<std::vector<std::byte>(std::uint32_t, std::span<const std::byte>)> migrate;
};
using LayerRegistry = std::map<std::string, LayerBinding>;
struct LayerMount {
    std::map<std::string,SaveLayer> active;
    std::map<std::string,std::string> suspended;
    bool needs_branch{};
};

inline LayerMount ResolveLayers(const SaveLayers& save, std::string_view world,
                                const LayerRegistry& available,bool suspendFailedMigration) {
    if(save.world != world) throw std::invalid_argument("save belongs to another world");
    LayerMount result;
    for(const auto& layer : save.layers) {
        const auto& key = layer.package;
        auto binding = available.find(key);
        if(binding == available.end()) result.suspended[key] = "missing";
        else if(binding->second.author != layer.author) result.suspended[key] = "author";
        else if(!layer.schema)result.suspended[key]="schema";
        else if(binding->second.compatible && !binding->second.compatible(layer.baseline))
            result.suspended[key] = "baseline";
        else if(layer.schema != binding->second.schema &&
                (layer.schema > binding->second.schema || !binding->second.migrate))
            result.suspended[key] = "schema";
        else result.active.emplace(key,layer);
    }
    // A package may have opaque data from an earlier unrelated author in the slot.
    for(const auto& [id,_] : result.active) result.suspended.erase(id);
    // Evaluate dependencies before running any migration. A cycle cannot
    // bootstrap itself, and a present package with a dormant layer is not a
    // valid map/task provider. Installed stateless providers need no payload.
    std::set<std::string> visiting,ready;
    const auto usable=[&](auto& self,const std::string& id)->bool {
        if(!available.contains(id) || result.suspended.contains(id))return false;
        if(!result.active.contains(id) || ready.contains(id))return true;
        if(!visiting.insert(id).second)return false;
        const auto& deps=result.active.at(id).dependencies;
        const bool ok=std::all_of(deps.begin(),deps.end(),[&](const auto& dep){return self(self,dep);});
        visiting.erase(id);
        if(ok)ready.insert(id);
        else result.suspended[id]="dependency";
        return ok;
    };
    for(const auto& [id,_]:result.active)usable(usable,id);
    for(const auto& [id,_]:result.suspended)result.active.erase(id);
    for(auto& [id,layer] : result.active) {
        const auto& b=available.at(id);
        if(b.schema == layer.schema) continue;
        try {
            auto bytes=b.migrate(layer.schema,layer.payload);
            if(bytes.size()>(8u<<20)) throw std::length_error("migrated layer too large");
            layer.payload=std::move(bytes);
            layer.schema=b.schema;
        } catch(const std::exception&){
            if(!suspendFailedMigration)throw;
            result.suspended[id]="migration";
        }
        result.needs_branch=true;
    }
    if(suspendFailedMigration && !result.suspended.empty()){
        ready.clear();
        for(const auto& [id,_]:result.active)usable(usable,id);
        for(const auto& [id,_]:result.suspended)result.active.erase(id);
    }
    if(!result.suspended.empty()) result.needs_branch=true;
    return result;
}
inline LayerMount MountLayers(const SaveLayers& save, std::string_view world,const LayerRegistry& available) {
    return ResolveLayers(save,world,available,false);
}

// Only replace a layer authenticated for this binding. The original opaque
// payloads and order of unknown layers are not reconstructed from projections.
inline void PutLayer(SaveLayers& save, const LayerRegistry& available, SaveLayer value) {
    const auto& binding=available.at(value.package);
    if(value.author.empty() || value.author!=binding.author || value.schema!=binding.schema ||
       (binding.compatible && !binding.compatible(value.baseline)))
        throw std::invalid_argument("save writer does not own layer");
    auto validate=[&]{
        if(value.dependencies.empty())return;
        // Inspect metadata alone. A write must not invoke migration code on
        // another (possibly missing) layer, or silently strip its dependency.
        SaveLayers graph;
        graph.world=save.world;
        for(const auto& layer:save.layers)if(layer.package!=value.package)
            graph.layers.push_back({layer.package,layer.author,layer.baseline,layer.schema,layer.dependencies,{}});
        graph.layers.push_back({value.package,value.author,value.baseline,value.schema,value.dependencies,{}});
        auto bindings=available;
        for(auto& [_,b]:bindings)b.migrate={};
        if(!MountLayers(graph,save.world,bindings).active.contains(value.package))
            throw std::runtime_error("missing layer dependency");
    };
    for(auto& row : save.layers) {
        if(row.package!=value.package || row.author!=value.author)continue;
        if(row.schema>binding.schema || (row.schema<binding.schema && !binding.migrate) ||
           (binding.compatible && !binding.compatible(row.baseline)))
            throw std::runtime_error("suspended layer requires a compatible branch");
        if(value.dependencies.empty())value.dependencies=row.dependencies;
        if(value.dependencies!=row.dependencies && row.schema==binding.schema)
            throw std::runtime_error("changed layer dependencies require a migration");
        validate();
        row=std::move(value);
        return;
    }
    validate();
    save.layers.push_back(std::move(value));
}
}
