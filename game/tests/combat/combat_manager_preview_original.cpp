#include "core/combat/combat_manager_preview_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/effects/effect_playback.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>

namespace pal4::portable {
void VerifyOriginalCombatManagerPreview(ChapterCombatSystemOwner& system,CombatActorRegistry& actors,
    ChapterCombatStatsActors& stats,CombatActorManagerIdentity& manager,NativeScriptEventRouter& router,
    std::uint32_t source,std::uint32_t monster){
    auto& effects=manager.Effects();
    if(!system.ReadWord(system.Token()+424u) || actors.Kind(monster)!=CombatActorKind::monster ||
       !actors.Monster(monster).ModelBinding().Attached() || effects.ActiveCount())
        throw std::logic_error("Combat manager preview fixture requires the actual idle owner and staged Monster");
    const auto phase=system.ReadWord(system.Token()+508u);const auto inactive=system.ReadByte(system.Token()+516u);
    struct Restore final {
        ChapterCombatSystemOwner& system;EffectPlayback& effects;std::uint32_t phase;std::uint8_t inactive;
        ~Restore(){effects.Clear();system.WriteWord(system.Token()+508u,phase);system.WriteByte(system.Token()+516u,inactive);}
    } restore{system,effects,phase,inactive};
    system.WriteWord(system.Token()+508u,2u);system.WriteByte(system.Token()+516u,0u);
    CombatManagerPreviewEvents preview(system,actors,stats,manager,router);
    (void)stats.DispatchActorEvent("ae_fleed",monster);
    if(effects.ActiveCount()!=1u)throw std::logic_error("original EFF6 event did not create an effect");
    effects.Clear();
    (void)stats.DispatchActorEvent("ae_critical_attack",source,monster);
    if(effects.ActiveCount()!=1u)throw std::logic_error("original EFF3 event did not create an effect");
    effects.Clear();
    (void)stats.DispatchActorEvent("ae_fend_offed",source,monster);
    if(effects.ActiveCount()!=1u)throw std::logic_error("original EFF4 event did not create an effect");
    effects.Clear();system.WriteByte(system.Token()+516u,1u);
    (void)stats.DispatchActorEvent("ae_fleed",monster);
    if(effects.ActiveCount())throw std::logic_error("inactive Combat created a preview effect");
    preview.Close();
}
}
