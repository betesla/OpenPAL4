#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/effects/effect_playback.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>
namespace pal4::portable {
void VerifyOriginalCombatManagerControl(ChapterCombatSystemOwner& system,CombatActorManagerIdentity& manager,
    CombatActorRegistry& actors,CombatJointEventOwner& joint,NativeScriptEventRouter& router,std::uint32_t player){
    auto& effects=manager.Effects();
    if(actors.Kind(player)!=CombatActorKind::player || !actors.Player(player).Cache().Active() ||
       actors.Player(player).RoleData().words[4]>=4u || effects.ActiveCount() || system.ReadByte(system.Token()+516u))
        throw std::logic_error("Combat control fixture requires an active Player and idle effects");
    CombatManagerControlEvents control(system,manager,actors,joint,router);
    (void)joint.EmitUiControl(player);
    const auto token=manager.Token();
    if(effects.ActiveCount()!=1u || system.Memory().ReadDword(token+396u)!=effects.GroupToken())
        throw std::logic_error("Combat control did not retain the original Player effect");
    (void)router.Dispatch("re_close_ui_control",0u);
    if(effects.ActiveCount()!=0u)throw std::logic_error("Combat control effect did not retire");
    control.Close();effects.Clear();
}
}
