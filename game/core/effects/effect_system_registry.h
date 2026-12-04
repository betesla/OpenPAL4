#pragma once
#include <cstdint>
#include <functional>
#include <map>
namespace pal4::portable {
class ObjectMemory;class EffectPlayback;
// Process owner for enabled EffectSystem groups. It does not own playback,
// camera or atomic resources; all remain live until their group is disabled.
class EffectSystemRegistry final {
public:
    using ClearAtomics=std::function<void()>;
    ~EffectSystemRegistry();
    EffectSystemRegistry()=default;
    EffectSystemRegistry(const EffectSystemRegistry&)=delete;
    EffectSystemRegistry& operator=(const EffectSystemRegistry&)=delete;
    void Start();
    void Stop();
    bool Available() const noexcept{return available_;}
    bool Enable(ObjectMemory&,std::uint32_t system,EffectPlayback&,
                std::uint32_t camera,ClearAtomics);
    void Disable(ObjectMemory&,std::uint32_t system,EffectPlayback&);
    bool Contains(const ObjectMemory&,std::uint32_t system) const noexcept;
    std::size_t Count() const noexcept{return groups_.size();}
private:
    struct Group {ObjectMemory* memory;EffectPlayback* playback;ClearAtomics clear_atomics;};
    struct Key {const void* domain;std::uint32_t system;};
    struct KeyLess {bool operator()(const Key& a,const Key& b)const noexcept {
        const std::less<const void*> less;return less(a.domain,b.domain)||(!less(b.domain,a.domain)&&a.system<b.system);
    }};
    std::map<Key,Group,KeyLess> groups_;bool available_{};
};
}
