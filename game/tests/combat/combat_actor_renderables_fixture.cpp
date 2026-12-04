#include "core/combat/combat_actor_renderables.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_roster.h"
#include "core/objects/object_memory.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// Requires the actual first-roster actors and the same ObjectMemory as Combat.
void TestCombatActorRenderables(ObjectMemory& memory,CombatActorRegistry& registry,
                                const CombatRoster& roster){
    if(roster.Players().empty() || roster.Monsters().empty())
        throw std::logic_error("activity fixture requires Player and Monster rosters");
    const auto player=roster.Players().front().actor,monster=roster.MonsterActor(0);
    struct Activity final:IAnimationEventQueueActivityRuntime {
        std::vector<std::uint32_t> calls;std::uint32_t context{};
        void DeleteAnimation(std::uint32_t)override{throw std::logic_error("fixture owns its activity records");}
        void AdvanceAnimation(std::uint32_t,float)override{}
        void CallAnimationEvent(std::uint32_t a,std::uint32_t c)override{
            if(c!=context)throw std::logic_error("activity render context changed");
            calls.push_back(a);
        }
        std::uint32_t AnimationFinished(std::uint32_t)override{return 0;}
    } activity;
    const auto first=memory.Allocate(56u),second=memory.Allocate(56u);
    struct Free {ObjectMemory& m;std::uint32_t a,b;~Free(){(void)m.Free(a);(void)m.Free(b);}} free{memory,first,second};
    CombatActorRenderables owner(memory,registry,roster,activity);
    owner.Add(monster,second,false);owner.Add(player,first,false);
    owner.Update(0.25f);activity.context=0x1234u;owner.Render(activity.context);
    if(activity.calls!=std::vector<std::uint32_t>{first,second} || owner.Count(player)!=1 || owner.Count(monster)!=1)
        throw std::logic_error("Combat actor activity dispatch order differs");
    owner.Close();
}
}
