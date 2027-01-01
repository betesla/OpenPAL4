#pragma once
#include <functional>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;class RandomNumberGenerator;class IPhysicalDamageProvider;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class ChapterCombatGameStats;class ChapterCombatStatsActors;
class CombatStartOwner;class CombatActorStartFactory;class CombatSkillSystemOwner;
class CombatFormulaCatalog;class CombatActorEffectOwner;class CombatActorManagerIdentity;
class CombatTaskQueue;class CombatSceneRender;class EffectPlayback;class SoundServices;
class CombatActorStateQueries;class CombatJointEventOwner;
class CombatAttackActions;class CombatCommandSelection;class CombatTargetCommandOwner;
class CombatDeadTaskDomain;class CombatMissActions;class CombatPhysicalServices;
class CombatFendOffServices;class CombatNormalAttackActorServices;class CombatDeathStateReset;
class ChapterCombatEndBorrowers;class CombatActorActionEvents;class CombatReactionOwner;
class ICombatDeathLifecycle;

struct ChapterCombatBattleInputs {
    ChapterCombatSystemOwner& system;ChapterCombatGameStats& game_stats;
    CombatStartOwner& start;CombatActorStartFactory& actors;CombatSkillSystemOwner& skills;
    RandomNumberGenerator& random;NativeScriptEventRouter& router;
    const CombatFormulaCatalog& formulas;EffectPlayback& effects;SoundServices& sound;
    CombatActorEffectOwner& actor_effects;CombatActorManagerIdentity& effect_manager;
    CombatTaskQueue& queue;CombatSceneRender& renderer;
    std::function<void(float)> update_player_activities,update_monster_activities;
    std::function<void()> retire_visuals;
    bool target_effects{};
    IPhysicalDamageProvider* physical_damage{}; // borrowed from the live battle
};

// Construct after actual roster entry and before actions; close before roster
// retirement. Visual callbacks and all supplied owners outlive this session.
class ChapterCombatBattleSession final {
public:
    explicit ChapterCombatBattleSession(ChapterCombatBattleInputs);
    ~ChapterCombatBattleSession();
    ChapterCombatBattleSession(const ChapterCombatBattleSession&)=delete;
    ChapterCombatBattleSession& operator=(const ChapterCombatBattleSession&)=delete;
    void AdvanceActors(float elapsed);
    void SyncAttachments();
    void RetireBorrowers();
    void Close();
    ChapterCombatStatsActors& Stats();
    CombatActorStateQueries& States();
    CombatActorActionEvents& ActorEvents();
    CombatJointEventOwner& Joint();
    CombatAttackActions& Attacks();
    CombatCommandSelection& Commands();
    CombatTargetCommandOwner& Targets();
    CombatDeadTaskDomain& Deaths();
    CombatMissActions& Reactions();
    CombatReactionOwner& ReactionOwner();
    CombatPhysicalServices& Physical();
    CombatFendOffServices& FendOff();
    CombatNormalAttackActorServices& ActorServices();
    CombatDeathStateReset& DeathReset();
    ICombatDeathLifecycle& DeathLifecycle();
    float& FrameScale();
    ChapterCombatEndBorrowers& EndBorrowers();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
