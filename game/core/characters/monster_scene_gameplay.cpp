#include "core/characters/monster_scene_gameplay.h"
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Time(float seconds) {
    if(!std::isfinite(seconds) || seconds<0)throw std::invalid_argument("invalid monster gameplay time");
}
}
MonsterSceneGameplay::MonsterSceneGameplay(MonsterSceneRuntime& scene,MonsterPlayerView& players,
    const CollisionMesh& collision,IMonsterInteractionRuntime& scripts,ArenaSkillState& skills,
    IMonsterCombatHandoffServices& handoff,std::function<std::string()> arena,
    std::function<void(std::string_view)> observe_encounter)
    :scene_(scene),players_(players),collision_(collision),scripts_(scripts),
     action_interaction_(scene,collision,[this](auto token){return players_.RetainedTargetDoubleHeight(token);}),
     actions_(scene,action_interaction_),skills_(scene,skills),handoff_(handoff),arena_(std::move(arena)),
     observe_encounter_(std::move(observe_encounter)) {
    if(!arena_)throw std::invalid_argument("monster gameplay requires the current arena owner");
}
void MonsterSceneGameplay::Bind() {
    if(collector_ || !scene_.ActorsBound())throw std::logic_error("monster gameplay binding order");
    const auto identities=players_.RegisteredIdentities();
    for(std::size_t i=0;i<scene_.ActorCount();++i) {
        const auto manager=scene_.Actor(i).ManagerToken();
        for(const auto identity:identities)
            if(identity && manager==identity)
                throw std::invalid_argument("monster and player identities overlap");
    }
    // Collector validates the complete real source/manager traversal mapping.
    collector_=std::make_unique<MonsterCombatCollector>(scene_,players_,collision_);
    bound_identities_=identities;
}
void MonsterSceneGameplay::Unbind(){collector_.reset();}
void MonsterSceneGameplay::RequireBound() const {
    if(!collector_ || !scene_.ActorsBound() || scene_.Failed())throw std::logic_error("monster gameplay is not live");
    const auto identities=players_.RegisteredIdentities();
    // An attached actor cannot close or change manager token until the
    // scene closes its entire actor set. Keep querying the live player
    // resolver, but reuse Bind's disjointness proof for that exact tuple.
    if(identities==bound_identities_)return;
    for(std::size_t i=0;i<scene_.ActorCount();++i){
        const auto manager=scene_.Actor(i).ManagerToken();
        for(const auto identity:identities)
            if(identity && manager==identity)
                throw std::logic_error("monster and player identities overlap");
    }
}
MonsterSceneActor& MonsterSceneGameplay::Actor(std::uint32_t manager) {
    RequireBound();
    for(std::size_t i=0;i<scene_.ActorCount();++i)
        if(scene_.Actor(i).ManagerToken()==manager)return scene_.Actor(i);
    throw std::invalid_argument("monster gameplay manager is not owned");
}
MonsterProximityActor MonsterSceneGameplay::ControlledActor(){RequireBound();return players_.ControlledActor();}
MonsterPursuitTarget MonsterSceneGameplay::Target(std::uint32_t token){RequireBound();return players_.Target(token);}
bool MonsterSceneGameplay::PlayerControlBusy(){RequireBound();return players_.EncounterProtected();}
bool MonsterSceneGameplay::ProcessObjectInteraction(MonsterBehaviorManagerState& state,
    std::uint32_t manager,std::uint32_t target,float elapsed) {
    Time(elapsed);auto& actor=Actor(manager);
    if(&actor.State()!=&state)throw std::invalid_argument("monster gameplay state is not owned");
    MonsterInteraction interaction(scene_.Monsters(),actor.Handle(),state,manager,
        actor.Behavior().SourceToken(),players_,scripts_);
    return interaction.Process(target);
}
void MonsterSceneGameplay::DispatchCombatPositions(std::uint32_t manager,float elapsed) {
    Time(elapsed);(void)Actor(manager);collector_->CollectByManager(manager);
}
void MonsterSceneGameplay::InitializeCombat(std::uint32_t manager,std::int32_t mode) {
    auto& actor=Actor(manager);const auto arena=arena_();
    if(arena.empty())throw std::logic_error("monster combat arena is unavailable");
    (void)handoff_.Process(actor,mode,arena);
    if(observe_encounter_)observe_encounter_(scene_.Monsters().Source(actor.Handle()).name);
}
void MonsterSceneGameplay::ClearHistoryRecord(std::uint32_t manager,std::uint32_t record) {
    (void)Actor(manager);actions_.ClearHistoryRecord(manager,record);
}
void MonsterSceneGameplay::ProcessActionWithScript(std::uint32_t manager,float elapsed) {
    Time(elapsed);(void)Actor(manager);actions_.ProcessActionWithScript(manager);
}
void MonsterSceneGameplay::VisitArenaObjects(std::uint32_t manager){(void)Actor(manager);skills_.Visit(manager);}
}
