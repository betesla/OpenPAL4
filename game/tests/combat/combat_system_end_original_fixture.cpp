#include "combat_system_end.h"
#include "combat_host_services.h"
#include "chapter_combat_ui.h"
#include "core/combat/combat_system_ui.h"
#include "core/combat/system_owner.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_manager_control_events.h"
#include "core/combat/combat_start_input_callback_provider.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/effects/effect_playback.h"
#include "render/librw/librw_combat_screen_catalog.h"
#include "core/combat/combat_system_start_render.h"
#include <stdexcept>
namespace pal4::portable {
void VerifyOriginalCombatSystemEnd(CombatStartOwner& start,ChapterCombatSystemOwner& system,
    CombatActorStartFactory& factory,CombatActorManagerIdentity& manager,CombatActorEffectOwner& effects,
    CombatManagerControlEvents& control,
    CombatTargetCommandOwner& target,CombatAttackActions& attacks,ChapterCombatEndBorrowers& borrowers,
    pal4::sdl_game::ChapterCombatConsoleQueue& console,pal4::graphics::LibrwCombatScreenCatalog& catalog,
    CombatStartInputCallbackProvider& input,ICombatSystemStartRenderRuntime& render,
    ChapterCombatUi& ui,PlayerRoster& players,PlayerEquipment& equipment,CombatSkillSystemOwner& skills,std::uint32_t result,
    ChapterCombatRosterRetirement& retirement){
    (void)factory;
    if(!start.StageEntry() || !manager.Token() || system.ReadWord(system.Token()+424u)!=manager.Token() ||
       !catalog.Initialized() || !input.Installed() || !console.Console())
        throw std::logic_error("original Combat End fixture requires live stage, manager, catalog, input and console owners");
    const auto saved=system.ReadWord(system.Token()+428u);
    pal4::sdl_game::ChapterCombatSystemEnd end(system,target,attacks,retirement,console,
        manager,effects,control,catalog,input,render,borrowers);
    ui.BindPlayerWriteback(start,players,equipment,skills);
    struct WritebackGuard {ChapterCombatUi& ui;~WritebackGuard(){ui.UnbindPlayerWriteback();}} writeback{ui};
    ui.BindEndCombat([&](std::uint32_t token){end.Run(token);});
    struct EndGuard {ChapterCombatUi& ui;~EndGuard(){ui.UnbindEndCombat();}} end_binding{ui};
    (void)CombatSystemUi::EndSequence(system.Token(),result,ui);
    if(system.ReadWord(system.Token()+508u)!=7u || system.ReadByte(system.Token()+516u)!=1u ||
       start.StageEntry() || start.Registry().Size() || catalog.Initialized() || input.Installed() ||
       render.GetRenderCallback()!=saved || manager.Effects().ActiveCount() ||
       manager.Effects().PendingCount() || manager.Effects().CachedCount())
        throw std::logic_error("original Combat End did not retire its live owners in order");
}
}
