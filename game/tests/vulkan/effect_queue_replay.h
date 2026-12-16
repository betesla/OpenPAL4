#pragma once
#include "core/effects/effect_dialog.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_queue_order.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace pal4::test {

// Use the relative object order alone, never the reported elapsed times.
// A repeated template can occupy multiple, differently ordered slots.
inline portable::ScopedEffectQueueOrder::Earlier ReadQueueOrder(
    const std::filesystem::path& path, const portable::EffectDialog& root) {
    portable::ScopedEffectQueueOrder::Earlier earlier;
    if(!std::filesystem::exists(path))return earlier;
    std::ifstream input(path);
    std::string line;
    if(!std::getline(input,line) || line!="ms\tpath\telapsed\torder")
        throw std::runtime_error("invalid nested queue header");
    std::map<std::string,std::string> relations;
    while(std::getline(input,line)){
        std::istringstream row(line);
        std::string key,relation,extra;
        unsigned ms{},elapsed{};
        if(!(row>>ms>>key>>elapsed>>relation) || (row>>extra)
           || (relation!="before" && relation!="after" && relation!="root"))
            throw std::runtime_error("invalid nested queue record");
        auto [it,added]=relations.emplace(key,relation);
        if(!added && it->second!=relation)
            throw std::runtime_error("unstable nested queue order");
    }
    // Use the complete registration order, not the subset of branches
    // observed playing. Neither elapsed times nor visibility drive playback.
    const auto order=path.parent_path()/"nested_order.tsv";
    const bool recorded=std::filesystem::exists(order);
    std::map<std::string,std::size_t> ranks;
    if(recorded){
        std::ifstream saved(order);
        if(!saved)throw std::runtime_error("unreadable nested order");
        while(std::getline(saved,line)){
            if(line.empty() || !ranks.emplace(line,ranks.size()).second)
                throw std::runtime_error("invalid nested order key");
        }
        if(saved.bad())throw std::runtime_error("incomplete nested order");
        earlier.order.resize(ranks.size());
        for(const auto& [key,relation]:relations){
            if(!ranks.contains(key))throw std::runtime_error("incomplete nested order");
            if(relation=="root")continue;
            const auto parent=key.substr(0,key.rfind('.'));
            if(!ranks.contains(parent) || (ranks.at(key)<ranks.at(parent))!=(relation=="before"))
                throw std::runtime_error("inconsistent nested order");
        }
    }else{
        for(const auto& [key,relation]:relations)ranks.emplace(key,ranks.size());
    }
    for(const auto& [key,rank]:ranks){
        const auto* dialog=&root;
        const portable::EffectNested* nested=nullptr;
        std::string_view rest(key);
        for(;;){
            auto end=rest.find('.');
            auto token=rest.substr(0,end);
            std::size_t index{};
            auto parsed=std::from_chars(token.data(),token.data()+token.size(),index);
            if(parsed.ec!=std::errc{} || parsed.ptr!=token.data()+token.size() ||
               !dialog || index>=dialog->Sequence().ObjectCount() ||
               !(nested=dialog->Sequence().Nested(index)))
                throw std::runtime_error("unbound nested queue path "+key);
            if(recorded)earlier.order[rank].push_back(index);
            if(end==std::string_view::npos)break;
            dialog=nested->Child();
            rest.remove_prefix(end+1);
        }
        if(auto it=relations.find(key);it!=relations.end()){
            if((it->second=="root")!=(key.find('.')==std::string::npos))
                throw std::runtime_error("invalid nested queue depth");
            if(!recorded && it->second=="before")earlier.nested.insert(nested);
        }
    }
    return earlier;
}
} // namespace pal4::test
