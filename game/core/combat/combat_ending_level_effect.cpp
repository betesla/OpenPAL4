#include "core/combat/combat_ending_level_effect.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/effects/effect_handle.h"
#include <map>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatEndingLevelEffect::Impl {
    CombatActorEffectOwner& effects;ActorImage image;
    std::map<std::uint32_t,pal4::EffectSystemHandleWords> handles;
    std::uint32_t next{1u};
    Impl(CombatActorEffectOwner& e,ActorImage i):effects(e),image(std::move(i)){
        if(!image)throw std::invalid_argument("Ending effect requires live actor images");
    }
};
CombatEndingLevelEffect::CombatEndingLevelEffect(CombatActorEffectOwner& e,ActorImage i):impl_(std::make_unique<Impl>(e,std::move(i))){}
CombatEndingLevelEffect::~CombatEndingLevelEffect(){for(auto& [token,handle]:impl_->handles){(void)token;pal4::EffectHandle::ResetThunk(handle);}}
std::uint32_t CombatEndingLevelEffect::Spawn(std::uint32_t actor,std::string_view resource,std::string_view hook){
    auto& p=*impl_;if(resource!="EFF17" || hook!="hook_ef_pos")throw std::invalid_argument("Ending level effect identity");
    if(p.next==std::numeric_limits<std::uint32_t>::max())throw std::overflow_error("Ending level effect tokens exhausted");
    const auto token=p.next++;auto [it,inserted]=p.handles.emplace(token,pal4::EffectSystemHandleWords{});
    if(!inserted)throw std::logic_error("duplicate Ending effect token");
    try{const auto handle=p.effects.CreateNamed(actor,p.image(actor),resource,hook);it->second={handle.id,handle.owner};
        if(!handle.id || !handle.owner)throw std::runtime_error("Ending level effect creation failed");}
    catch(...){pal4::EffectHandle::ResetThunk(it->second);p.handles.erase(it);throw;}
    return token;
}
pal4::EffectSystemHandleWords CombatEndingLevelEffect::Handle(std::uint32_t token)const{const auto& p=*impl_;const auto it=p.handles.find(token);if(it==p.handles.end())throw std::invalid_argument("foreign Ending effect token");return it->second;}
void CombatEndingLevelEffect::Reset(std::uint32_t token){auto& p=*impl_;const auto it=p.handles.find(token);if(it==p.handles.end())throw std::invalid_argument("foreign Ending effect token");pal4::EffectHandle::ResetThunk(it->second);p.handles.erase(it);}
}
