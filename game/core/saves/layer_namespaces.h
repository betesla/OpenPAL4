#pragma once
#include "core/saves/layer_bindings.h"
#include <compare>

namespace pal4::portable::records {
// The outer DAT format stays byte-compatible with readers that do not know
// this directory. Only a host binding for the exact signer may open it.
struct Key {
    std::string space,instance{"default"};
    auto operator<=>(const Key&) const = default;
};
using Directory=std::map<Key,SaveLayer>;
inline constexpr std::string_view marker="pal4.records:1";
inline constexpr std::string_view magic="P4REC001";
inline const Key nodes{"checkpoint"},story{"story"},wallet{"wallet"},
                 shop{"shop"},offer{"offer"},outfit{"wardrobe"};

inline Key Legacy(const SaveLayer& row) {
    if(row.baseline=="story-node:1")return nodes;
    if(row.baseline=="market/1")return shop;
    if(row.baseline=="venue.1")return wallet;
    if(!row.baseline.empty() && row.baseline.find_first_not_of("0123456789")==row.baseline.npos)return story;
    if(row.baseline.empty()){
        if(row.payload.size()>=4 && !std::memcmp(row.payload.data(),"P4L2",4))return offer;
        for(auto b:row.payload){
            const char c=char(std::to_integer<unsigned char>(b));
            if(c=='{')return outfit;
            if(c!=' ' && c!='\t' && c!='\n' && c!='\r')break;
        }
    }
    return {"opaque"};
}
inline void Validate(const Key& key,const SaveLayer& row){
    using namespace layer_detail;
    auto valid=[](const std::string& s){return !s.empty() && s.size()<=maxText && s.find('\0')==s.npos;};
    Check(valid(key.space) && valid(key.instance) && row.schema &&
          row.baseline.size()<=maxText && row.baseline.find('\0')==row.baseline.npos &&
          row.dependencies.size()<=maxDependencies && row.payload.size()<=maxPayload &&
          std::all_of(row.dependencies.begin(),row.dependencies.end(),valid),"invalid layer record");
}
inline Directory Open(const SaveLayer& owner){
    using namespace layer_detail;
    if(owner.baseline!=marker)return {{Legacy(owner),owner}};
    Check(owner.schema==1 && owner.dependencies.empty() && owner.payload.size()<=maxPayload,
          "unsupported layer directory");
    Reader r{owner.payload};
    Check(!std::memcmp(r.take(magic.size()).data(),magic.data(),magic.size()),"invalid layer directory");
    const auto count=r.number();
    Check(count>0 && count<=maxLayers,"invalid layer directory length");
    Directory out;
    for(std::uint32_t i=0;i<count;++i){
        Key key{r.text(),r.text()};
        SaveLayer row{owner.package,owner.author,r.text(),r.number(),{},{}};
        const auto n=r.number();
        Check(n<=maxDependencies,"too many record dependencies");
        for(std::uint32_t j=0;j<n;++j)row.dependencies.push_back(r.text());
        auto bytes=r.blob(maxPayload);
        Check(Crc(bytes)==r.number(),"record checksum mismatch");
        row.payload.assign(bytes.begin(),bytes.end());
        Validate(key,row);
        Check(out.emplace(std::move(key),std::move(row)).second,"duplicate layer record");
    }
    Check(r.remaining.empty(),"trailing layer records");
    return out;
}
inline SaveLayer Pack(const Directory& entries){
    using namespace layer_detail;
    Check(!entries.empty() && entries.size()<=maxLayers,"invalid layer directory size");
    const auto& first=entries.begin()->second;
    SaveLayer out{first.package,first.author,std::string(marker),1,{},{}};
    Writer w;
    w.append(std::as_bytes(std::span(magic)));
    w.number(static_cast<std::uint32_t>(entries.size()));
    for(const auto& [key,row]:entries){
        Validate(key,row);
        Check(row.package==out.package && row.author==out.author,"mixed layer identity");
        w.text(key.space);w.text(key.instance);w.text(row.baseline);w.number(row.schema);
        w.number(static_cast<std::uint32_t>(row.dependencies.size()));
        for(const auto& dep:row.dependencies)w.text(dep);
        w.blob(row.payload,maxPayload);w.number(Crc(row.payload));
        Check(w.data.size()<=maxPayload,"oversized owner directory");
    }
    out.payload=std::move(w.data);
    return out;
}

// One filtered view per (namespace, instance), retaining the original
// registry, signer, dependency graph and schema checks in Mount/PutLayer.
inline SaveLayers View(const SaveLayers& save,const LayerRegistry& registry,const Key& key){
    SaveLayers result;
    result.world=save.world;
    for(const auto& layer:save.layers){
        auto found=registry.find(layer.package);
        if(found==registry.end())continue;
        if(found->second.author!=layer.author){
            // Do not parse unknown authors, even if they claim our marker.
            result.layers.push_back({layer.package,layer.author,{},1,{},{}});
            continue;
        }
        try{
            auto rows=Open(layer);
            if(auto it=rows.find(key);it!=rows.end())result.layers.push_back(std::move(it->second));
        }catch(const std::runtime_error&){
            // A newer directory, bad CRC, or interrupted migration freezes
            // this owner. The original bytes stay in save, not this view.
            result.layers.push_back({layer.package,layer.author,{},0,{},{}});
        }
    }
    return result;
}
inline LayerMount Mount(const SaveLayers& save,const LayerRegistry& registry,const Key& key){
    return ResolveLayers(View(save,registry,key),"pal4.base",registry,true);
}

// Never mutate the original directory in place. On success only this row
// changes; unsupported schemas and all other namespaces remain opaque.
inline void Put(SaveLayers& save,const LayerRegistry& registry,const Key& key,SaveLayer row){
    if(save.world!="pal4.base")throw std::invalid_argument("wrong saved world");
    Validate(key,row);
    const auto& binding=registry.at(row.package);
    if(binding.author.empty() || binding.author!=row.author)throw std::invalid_argument("foreign save writer");
    auto view=View(save,registry,key);
    auto found=std::find_if(save.layers.begin(),save.layers.end(),[&](const auto& l){
        return l.package==row.package && l.author==row.author;
    });
    auto entries=found==save.layers.end()?Directory{}:Open(*found);
    auto old=entries.find(key);
    if(old!=entries.end() && old->second.schema!=row.schema){
        // A declared migration must actually run and succeed, even for a
        // caller intending to overwrite the old data rather than read it.
        auto migrated=ResolveLayers(view,save.world,registry,true);
        if(!migrated.active.contains(row.package))throw std::runtime_error("dormant record migration");
    }
    PutLayer(view,registry,row);
    for(auto& value:view.layers)if(value.package==row.package && value.author==row.author){
        entries.insert_or_assign(key,std::move(value));
        break;
    }
    // Keep the historical one-directory checkpoint encoding readable by
    // standalone v1 tools. The first additional writer promotes it atomically.
    const bool legacy=key==nodes && entries.size()==1 && row.schema==1 &&
                      row.baseline=="story-node:1" && (found==save.layers.end() || found->baseline!=marker);
    auto packed=legacy?entries.begin()->second:Pack(entries);
    if(found==save.layers.end()){
        layer_detail::Check(save.layers.size()<layer_detail::maxLayers,"too many save owners");
        save.layers.push_back(std::move(packed));
    }else *found=std::move(packed);
}

// The publish callback may preflight/write a private recovery branch. The
// live state is adopted only after all record changes and publication succeed.
template<class Edit,class Publish>
void Commit(SaveLayers& live,Edit edit,Publish publish){
    auto candidate=live;
    edit(candidate);
    publish(candidate);
    live=std::move(candidate);
}
}
