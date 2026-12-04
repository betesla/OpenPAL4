#include "core/combat/combat_property_live_services.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_property_actor_events.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_stage_entry.h"
#include "core/inventory/inventory.h"
#include "core/characters/actor.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_handle.h"
#include <stdexcept>
namespace pal4::portable {
struct CombatPropertyLiveServices::Impl {
 CombatStuntActionDependencies& d;CombatPropertyActorEvents& events;std::uint32_t record;
 Impl(CombatStuntActionDependencies& value,CombatPropertyActorEvents& e,std::uint32_t r):d(value),events(e),record(r){if(!r || !d.inventory || !d.stage)throw std::invalid_argument("Property live inventory/stage/record");}
 std::uint32_t Id(std::uint32_t a)const{constexpr std::uint32_t base=0x80000000u,stride=0x1000u;if(a<=base || (a-base)%stride)throw std::invalid_argument("Property actor address");auto id=(a-base)/stride;if(!d.actors.Contains(id))throw std::invalid_argument("retired Property actor");return id;}
 std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !d.actors.Contains(id))throw std::invalid_argument("Property actor ID");return 0x80000000u+id*0x1000u;}
 CombatPropertyServices Bind(){CombatPropertyServices s;
  s.use=[this](auto source,auto item,auto target){if(!d.inventory->Count(item))throw std::logic_error("Property item absent");events.Use(Id(source),Id(target),record);};
  s.consume=[this](auto item){if(!d.inventory->Count(item))throw std::logic_error("Property item removed before consumption");d.inventory->Remove(item,1);d.skills.NotifyInventoryChange(item,-1);};
  s.receive=[this](auto target,auto source,auto){events.Received(Id(target),Id(source));};
  s.skill=[this](auto source,auto skill,auto target){d.skills.TriggerSkillForTarget(Id(source),skill,Id(target));};
  s.available=[this](auto actor){return d.skills.Property(Id(actor)).AllowsDamage(4);};
  s.eligible=[this](auto actor){return d.state_queries.SecondaryState(Id(actor))!=3u;};
  s.actor_kind=[this](auto actor){return d.actors.Kind(Id(actor))==CombatActorKind::player?1u:2u;};
  s.group=[this](auto actor){std::vector<std::uint32_t> out;const auto& stage=d.actors.Kind(Id(actor))==CombatActorKind::player?d.stage->PlayerStage():d.stage->Stage();for(auto id:stage)out.push_back(Address(id));return out;};
  s.scale=[this](auto actor)->std::array<float,3>{const auto id=Id(actor);if(d.actors.Kind(id)==CombatActorKind::player)return {1.f,1.f,1.f};auto& model=d.actors.Monster(id);if(!model.HasModelChild())return {1.f,1.f,1.f};auto sphere=ActorBindSphere(model.ModelBinding().SceneModel().View().actor);if(!sphere)throw std::logic_error("Property target bind sphere unavailable");const float scale=(*sphere)[3]*0.025f;return {scale,scale,scale};};
  s.create_effect=[this](auto actor)->pal4::PropertyTaskEffectHandle{const auto id=Id(actor);auto h=d.attachments.CreateNamed(id,d.motion.ActorImage(id),"EFF14","hook_ef_chest");return {h.id,h.owner};};
  s.release_effect=[](pal4::PropertyTaskEffectHandle& h){pal4::EffectSystemHandleWords value{h.first,h.second};pal4::EffectHandle::ResetThunk(value);h={value.id,value.system};};
  s.scale_effect=[this](pal4::PropertyTaskEffectHandle h,const std::array<float,3>& value){d.effects.SetScale({h.first,h.second},value);};
  s.wounded=[this](auto target,auto source){(void)d.reactions.RegisterWounded(Id(target),Id(source));};
  s.effect_busy=[this](pal4::PropertyTaskEffectHandle h){return d.effects.Contains({h.first,h.second});};return s;
 }
};
CombatPropertyLiveServices::CombatPropertyLiveServices(CombatStuntActionDependencies& d,CombatPropertyActorEvents& e,std::uint32_t r):impl_(std::make_unique<Impl>(d,e,r)){}
CombatPropertyLiveServices::~CombatPropertyLiveServices()=default;
CombatPropertyServices CombatPropertyLiveServices::Callbacks(){return impl_->Bind();}
}
