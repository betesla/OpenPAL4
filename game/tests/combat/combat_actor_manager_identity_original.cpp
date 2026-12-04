#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/system_owner.h"
#include "core/effects/effect_playback.h"
#include "core/characters/actor_manager_main_event_handlers.h"
#include "core/objects/game_object_frame_lifecycle.h"
#include <stdexcept>

namespace pal4::portable {
void VerifyOriginalCombatActorManagerIdentity(ChapterCombatSystemOwner& system,EffectPlayback& effects){
    if(system.ReadWord(system.Token()+424u) || effects.ActiveCount() || effects.PendingCount())
        throw std::logic_error("Combat manager identity fixture requires an unpublished System and idle effect group");
    CombatActorManagerIdentity manager(system,effects);const auto token=manager.Token();
    if(!token || token==effects.GroupToken() || system.ReadWord(system.Token()+424u)!=token ||
       &manager.Effects()!=&effects || system.Memory().ReadDword(token)!=ActorManagerLifecycle::kVtable ||
       system.Memory().ReadDword(token+300u)!=GameObjectFrameLifecycle::kFrameCallback ||
       system.Memory().ReadDword(token+384u)!=0xffffffffu || system.Memory().ReadDword(token+392u)!=0xffffffffu)
        throw std::logic_error("Combat manager original identity or constructed fields differ");
    bool rejected=false;try{CombatActorManagerIdentity duplicate(system,effects);}catch(const std::logic_error&){rejected=true;}
    if(!rejected)throw std::logic_error("Combat manager accepted duplicate System publication");
    manager.BindEvent(8u,123u,456u);
    rejected=false;try{manager.Close();}catch(const std::logic_error&){rejected=true;}
    if(!rejected)throw std::logic_error("Combat manager retired with a live event owner");
    manager.UnbindEvent(8u,123u,456u);
    manager.Close();
    if(system.ReadWord(system.Token()+424u))throw std::logic_error("Combat manager identity was not unpublished");
}
}
