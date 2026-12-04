#include "core/effects/effect_system_registry.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"
#include <bit>
#include <exception>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
EffectSystemRegistry::~EffectSystemRegistry(){if(!groups_.empty())std::terminate();}
void EffectSystemRegistry::Start(){if(available_ || !groups_.empty())throw std::logic_error("EffectSystem registry already started");available_=true;}
void EffectSystemRegistry::Stop(){if(!available_ || !groups_.empty())throw std::logic_error("EffectSystem registry still owns groups");available_=false;}
bool EffectSystemRegistry::Contains(const ObjectMemory& memory,std::uint32_t system)const noexcept{return groups_.contains({memory.AddressSpaceIdentity(),system});}
bool EffectSystemRegistry::Enable(ObjectMemory& memory,std::uint32_t system,EffectPlayback& playback,
    std::uint32_t camera,ClearAtomics clear){
    if(!system || !playback.GroupToken() || !clear)throw std::invalid_argument("EffectSystem requires live group and atomic owner");
    Disable(memory,system,playback);
    if(!camera || !available_)return false;
    if(memory.ReadByte(system+4u))throw std::logic_error("EffectSystem enabled outside its registry");
    (void)memory.ReadDword(system+44u);(void)memory.ReadDword(system+48u);
    for(const auto& [identity,group]:groups_){
        (void)identity;
        if(group.playback==&playback)throw std::logic_error("EffectPlayback already belongs to another EffectSystem");
    }
    clear();
    const auto [it,inserted]=groups_.emplace(Key{memory.AddressSpaceIdentity(),system},Group{&memory,&playback,std::move(clear)});
    if(!inserted)throw std::logic_error("EffectSystem group already registered");
    try{
        memory.WriteByte(system+4u,1u);memory.WriteDword(system+48u,camera);
        memory.WriteDword(system+44u,std::bit_cast<std::uint32_t>(1.f));
    }catch(...){groups_.erase(it);throw;}
    return true;
}
void EffectSystemRegistry::Disable(ObjectMemory& memory,std::uint32_t system,EffectPlayback& playback){
    const auto it=groups_.find({memory.AddressSpaceIdentity(),system});
    if(it==groups_.end()){
        if(memory.ReadByte(system+4u))throw std::logic_error("EffectSystem enabled outside its registry");
        return;
    }
    if(it->second.memory!=&memory || it->second.playback!=&playback || !memory.ReadByte(system+4u))
        throw std::logic_error("EffectSystem registry identity changed");
    playback.Clear();it->second.clear_atomics();
    memory.WriteByte(system+4u,0u);memory.WriteDword(system+48u,0u);groups_.erase(it);
}
}
