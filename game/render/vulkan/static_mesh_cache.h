#pragma once

#include <atomic>
#include <cstdint>
#include <unordered_map>

namespace pal4::vulkan {

// A non-owning shortcut to a mesh or buffer cache node, never to its vertex
// storage or a driver allocation. Each level still validates the live scene
// lease; a hint does not keep a page alive or bypass its retirement rules.
class StaticMeshHint {
    template<class> friend class StaticMeshCache;
    const void* key_{};
    void* entry_{};
    std::uint64_t epoch_{};

    // Shared across cache types and instances, including address reuse after
    // device recreation. Zero permanently disables shortcuts on exhaustion.
    static std::uint64_t NextEpoch() noexcept {
        static std::atomic<std::uint64_t> next{1};
        auto id=next.load(std::memory_order_relaxed);
        while(id && !next.compare_exchange_weak(id,id+1,std::memory_order_relaxed)){}
        return id;
    }
};

// Owner thread only. unordered_map keeps pointers stable across insertion
// and rehash. Encapsulate removal so a dangling hint can never be followed.
template<class Entry>
class StaticMeshCache {
    using Map=std::unordered_map<const void*,Entry>;
    Map entries_;
    std::uint64_t epoch_{};
public:
    using iterator=typename Map::iterator;
    StaticMeshCache()=default;
    StaticMeshCache(const StaticMeshCache&)=delete;
    StaticMeshCache& operator=(const StaticMeshCache&)=delete;
    auto begin(){return entries_.begin();}
    auto end(){return entries_.end();}
    auto size()const noexcept{return entries_.size();}
    bool empty()const noexcept{return entries_.empty();}
    void clear()noexcept{epoch_=0;entries_.clear();}
    auto find(const void* key){return entries_.find(key);}
    auto try_emplace(const void* key){return entries_.try_emplace(key);}
    auto erase(iterator it){
        epoch_=0;
        return entries_.erase(it);
    }
    Entry* Hinted(const void* key,const StaticMeshHint& hint) noexcept {
        return epoch_ && epoch_==hint.epoch_ && key==hint.key_?static_cast<Entry*>(hint.entry_):nullptr;
    }
    Entry* Resolve(const void* key,StaticMeshHint* hint){
        if(hint)if(auto* entry=Hinted(key,*hint))return entry;
        const auto it=entries_.find(key);
        if(it==entries_.end())return nullptr;
        auto* entry=&it->second;
        if(hint){
            if(!epoch_)epoch_=StaticMeshHint::NextEpoch();
            hint->key_=key;
            hint->entry_=entry;
            hint->epoch_=epoch_;
        }
        return entry;
    }
};
}
