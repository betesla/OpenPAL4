#include "core/combat/combat_actor_turn_services.h"
#include "core/combat/combat_monster_turn_state.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"
#include <filesystem>
#include <functional>
#include <stdexcept>

namespace pal4 { class NativeScriptEventRouter; class RandomNumberGenerator; }
namespace pal4::portable {
class ChapterCombatSystemOwner; class CombatActorRegistry; class CombatActorStateQueries;
class CombatStageEntry; class CombatSystemManagerEvents; class CombatJointEventOwner;
class CombatSkillExecution; class CombatSkillSystemOwner; class CombatAttackActions;
class CombatPhysicalServices; class CombatFendOffServices; class EffectPlayback;
class ChapterCombatStatsActors; class CombatActorActionEvents; class CombatActorStartMotion;
class CombatDeathStateReset;
void TestOriginalMonsterAiFlow(const std::filesystem::path&,ChapterCombatSystemOwner&,
    CombatActorRegistry&,CombatActorStateQueries&,CombatStageEntry&,CombatSystemManagerEvents&,
    CombatJointEventOwner&,CombatSkillExecution&,CombatSkillSystemOwner&,CombatAttackActions&,
    CombatPhysicalServices&,CombatFendOffServices&,EffectPlayback&,ChapterCombatStatsActors&,
    CombatActorActionEvents&,NativeScriptEventRouter&,RandomNumberGenerator&,
    const std::function<void()>&,const std::function<void(std::uint32_t)>&);

// Call before the Player attack, while the original Monster is still alive.
void TestOriginalMonsterTurn(const std::filesystem::path& game_data,ChapterCombatSystemOwner& system,
    CombatActorRegistry& registry,CombatActorStateQueries& states,CombatStageEntry& stage,
    CombatSystemManagerEvents& manager,CombatJointEventOwner& joint,CombatSkillExecution& execution,
    CombatSkillSystemOwner& skills,CombatAttackActions& attacks,CombatPhysicalServices& physical,
    CombatFendOffServices& fend,EffectPlayback& effects,ChapterCombatStatsActors& stats,
    CombatActorActionEvents& actor_events,NativeScriptEventRouter& router,RandomNumberGenerator& random,
    CombatActorStartMotion& motion,CombatDeathStateReset& death_reset,const CombatFormulaCatalog& formulas,
    const std::function<void()>& sync_actor_effects) {
    CombatSystemManagerAoERuntime rates(registry,manager,formulas,random,
        [](std::uint32_t)->std::int32_t { throw std::logic_error("unexpected StartType lookup during Monster turn"); });
    CombatActorTurnState player_turn(registry,manager,motion,execution,death_reset);
    CombatMonsterTurnState monster_turn(registry,manager,motion,execution,death_reset);
    CombatActorTurnServices turns(registry,manager,system,motion,rates,joint,player_turn,&monster_turn);
    TestOriginalMonsterAiFlow(game_data,system,registry,states,stage,manager,joint,execution,skills,
        attacks,physical,fend,effects,stats,actor_events,router,random,sync_actor_effects,
        [&](std::uint32_t actor){turns.StartTurn(actor);});
}
}
