#include "core/combat/combat_manager_preview_events.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include <stdexcept>
namespace pal4::portable {
CombatManagerPreviewEvents::CombatManagerPreviewEvents(ChapterCombatSystemOwner& s,CombatActorRegistry& a,
    ChapterCombatStatsActors& t,CombatActorManagerIdentity& manager,NativeScriptEventRouter& r)
    :CombatManagerPreviewEvents(s,a,t,manager.Effects(),r){
    if(manager.Token()!=s.ReadWord(s.Token()+424u))throw std::invalid_argument("foreign Combat manager identity");
    BindManagerIdentity(manager);
}
}
