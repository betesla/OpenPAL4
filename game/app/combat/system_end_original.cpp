#include "combat_system_end.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/effects/effect_playback.h"
#include "core/combat/graphics_services.h"
#include "core/combat/combat_system_start_render.h"
#include <stdexcept>
namespace pal4::sdl_game {
ChapterCombatSystemEnd::ChapterCombatSystemEnd(portable::ChapterCombatSystemOwner& system,
    portable::CombatTargetCommandOwner& target,portable::CombatAttackActions& attacks,
    portable::ChapterCombatRosterRetirement& roster,ChapterCombatConsoleQueue& console,
    portable::CombatActorManagerIdentity& manager,portable::CombatActorEffectOwner& actor_effects,portable::CombatManagerControlEvents& control,
    portable::ICombatScreenCatalog& catalog,portable::CombatStartInputCallbackProvider& input,
    pal4::ICombatSystemStartRenderRuntime& render,portable::ChapterCombatEndBorrowers& borrowers)
    :ChapterCombatSystemEnd(system,target,attacks,roster,console,[&borrowers]{borrowers.Retire();},
        [&manager,&actor_effects,&catalog,&control](std::uint32_t object){
            if(!manager.Token() || object!=manager.Token())throw std::invalid_argument("foreign Combat end game object");
            if(catalog.Initialized())catalog.Close();
            manager.Effects().Clear();
            actor_effects.ClearOwnedEffects();
            control.Close();
        },[&input,&render](std::uint32_t callback){
            input.Close();
            if(render.GetRenderCallback()!=callback)throw std::logic_error("Combat end saved render callback changed");
        }){}
}
