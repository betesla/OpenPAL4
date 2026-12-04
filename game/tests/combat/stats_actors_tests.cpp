#include "core/combat/stats_actors.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/game_stats.h"
#include "core/combat/runtime.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_player_equipment.h"
#include "core/characters/original_player_data.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <tinyxml.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
static void Check(bool v){if(!v)throw std::runtime_error("Combat stats actor contract failed");}
struct TempDirectory {
    std::filesystem::path path=std::filesystem::temp_directory_path()/("pal4-stats-actors-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDirectory(){Check(std::filesystem::create_directory(path));}
    ~TempDirectory(){std::error_code e;std::filesystem::remove_all(path,e);}
};
struct Platform final:ICombatSystemStartServices {
    void InitializeRequest(std::uint32_t)override{} std::int32_t ConfigChildCount(std::uint32_t)override{return 0;}
    std::optional<std::string> FindAttributeString(std::uint32_t,std::string_view)override{return {};}
    std::int32_t GetConfigInt(std::uint32_t,std::string_view,std::int32_t d)override{return d;}
    bool ColdInitialized()override{return true;}void InitializeCold()override{}void ResetCollections()override{}
    void ClearRosters()override{}void ResetConsole()override{}bool Inactive()override{return false;}
    void LoadWorld(std::string_view,std::string_view)override{}void InitializeGameManager()override{}void ShowUi()override{}
    void CreateMonsters(std::uint32_t,std::int32_t)override{}void CreatePlayers()override{}
    bool HasPlayers()override{return false;}bool CommitReady(std::int32_t)override{return false;}
};
struct Events final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t)override{}void HealthStateChanged(std::int32_t,std::int32_t)override{}
    void BecameAlive()override{}void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t)override{}
};
struct Activation final:IPlayerCacheActivation {void RefreshEquipment(CombatPlayerModel&,ICombatSceneModel&)override{}};
struct Lifecycle final:ICombatModelLifecycle {
    bool CombatInactive()const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&)override{}void DisableCamera(Actor&,ActorPlayback&)override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t)override{}
};
struct WorldModels final:ICombatWorldModelServices,ICombatWorldSceneRenderOwner {
    void Activate(const CombatBoundModelView&,const Scene&)override{}void Deactivate(const CombatBoundModelView&,const Scene&)override{}
    void PrepareWorld(CombatWorldScene&)override{}void ReleaseWorld(CombatWorldScene&)override{}
};
struct Context final:ICombatSchedulingContext {
    std::uint32_t TargetId()const override{return 0;}void SetState(std::uint32_t)override{}
    std::uint32_t CombatState()const override{return 1;}void TouchSkillSystem()override{}void TouchGlobalSystem()override{}
};
struct Factory final:ICombatActorStartServicesFactory {
    void PrepareRetirement()override{}std::size_t RetainedActorLeases(std::uint32_t)const override{return 0;}
    std::unique_ptr<ICombatActorStartServices> Create(CombatActorRegistry&,NativeScriptEventRouter&,CombatSystemManagerEvents&,ICombatSchedulingContext&)override{throw std::logic_error("unexpected actor factory");}
    void RetireMonster(CombatMonsterModel&,std::uint32_t)override{}void RetirePlayer(CombatPlayerModel&,std::uint32_t)override{}
};
struct StageFixture final:ICombatStageServices {
    std::uint32_t SceneJoinSubscription() const override{return 0u;}
    std::uint32_t PlayerSceneJoinSubscription() const override{return 0u;}
};
struct MotionFixture final:ICombatStatsMotionFields {
    std::uint32_t SecondaryMotionState(std::uint32_t)override{return 2;}
    std::uint32_t Metric832(std::uint32_t)override{return 0;}
};
int main(int argc,char** argv){
    try {
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path game_data(argv[1]);TempDirectory output;
        const auto database=ReadOriginalDatabasePackage(game_data);
        const auto combat=ReadOriginalCombatData(database);const auto player_data=ReadOriginalPlayerData(database);
        CombatWorldResources resources(game_data);resources.Load("M01");auto lease=resources.Borrow();auto source=lease.Source();
        PlayerRoster players;players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view name){
            return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(name)+"\\",name,{},true);});
        PlayerEquipment inventory(players,player_data.equipment);Events events;Activation activation;
        std::array<CombatRoster::PlayerBinding,4> bindings{};
        for(std::size_t i=0;i<players.Slots().size();++i)if(players.Slots()[i].inventory_enabled)
            bindings[i]={players.Slots()[i].role.Text("RA_MODEL"),&events,&activation};
        ChapterCombatRuntime* request_ptr{};
        ChapterCombatRuntime request([]{return std::optional<std::int32_t>{1};},[](std::string_view s){return std::string(s);},[](std::uint32_t){},
            [&](std::uint32_t,std::uint32_t handle){request_ptr->AssignRequest(handle);});request_ptr=&request;
        TiXmlElement xml("CombatParam");auto* monster=new TiXmlElement("CbMonster");
        monster->SetAttribute("MonsterId",2501);monster->SetAttribute("CombatPosition",1);monster->SetAttribute("MonsterAbState",0);xml.LinkEndChild(monster);
        request.DispatchCombat(3u,xml);ChapterCombatRequestConfig config(request);
        NativeScriptEventRouter router;ChapterCombatSystemOwner system;ChapterCombatGameStats stats(system,combat,router);
        Platform platform;Lifecycle lifecycle;WorldModels world;Context context;Factory factory;
        CombatStartOwner start(request,platform,combat,players,inventory.Instances(),bindings,
            [](const Actor&){return CombatActorRenderConsumers{[](const ActorPoseEvent&){return ActorPoseResult{};},[](const ActorRootEvent&){return Matrix{};}};},
            lifecycle,world,world,router,context,factory,&system);
        start.BindWorldResources(lease);auto& roster=start.Roster();
        roster.CreateMonsters(config,request.AssignedRequest(),1);roster.CreatePlayers(players,inventory.Instances(),bindings);
        Check(!roster.Players().empty() && roster.Monsters().size()==1u);
        for(const auto& m:roster.Monsters())(void)m->BindStats(events);
        std::vector<std::uint32_t> ids;
        for(const auto& p:roster.Players())ids.push_back(p.actor);
        for(std::size_t i=0;i<roster.Monsters().size();++i)ids.push_back(roster.MonsterActor(i));
        StageFixture stage_services;CombatStageEntry stage(roster,router,stage_services);
        start.ManagerEvents().BindStage(stage);
        for(auto id:ids)start.ManagerEvents().BindActor(id);
        const auto staged_player=roster.Players().front().actor;
        (void)router.Dispatch("re_join_stage",staged_player);
        RandomNumberGenerator random;CombatSkillSystemOwner skill(combat,random,output.path,[]{return 0x1234u;});(void)skill.Construct();
        std::string ownership_failure;
        {
            CombatSkillExecution execution(skill,start.Registry(),router,random);MotionFixture motion;
            ChapterCombatStatsActors actor_stats(start,system,stats,execution,router,motion);
            const auto player=roster.Players().front().actor, enemy=roster.MonsterActor(0);
            {
                CombatJointEventOwner joint(system.Memory(),start.Registry(),router);
                actor_stats.BindJointEvents(joint);
                std::uint32_t joint_token{};
                const auto watch=router.Subscribe(router.Key("re_can_take_action"),1u,[&](auto token){joint_token=token;Check(actor_stats.ActorFromFacet(token)==0x80000000u+player*0x1000u);});
                const auto role=roster.Players().front().model->RoleData().words[4];
                const auto prior=stats.Snapshot()[(0x238u+role*4u)/4u];
                (void)joint.EmitCanTakeAction(player);
                Check(joint_token && stats.Snapshot()[(0x238u+role*4u)/4u]==prior+1u);
                bool expired=false;try{(void)actor_stats.ActorFromFacet(joint_token);}catch(const std::exception&){expired=true;}Check(expired);
                Check(router.Unsubscribe(watch));actor_stats.UnbindJointEvents(joint);
                bool foreign=false;try{(void)joint.EmitCanTakeAction(player);}catch(const std::exception&){foreign=true;}Check(foreign);
            }
            // Preserve the first failure while releasing both borrowed owners.
            // Throw only after normal roster retirement, so lifecycle checks do not
            // mask the original diagnostic with std::terminate during unwinding.
            const std::uint32_t protection_token=0x77u;
            actor_stats.BindProtectionResolver([&](std::uint32_t token)->std::optional<std::uint32_t>{
                return token==protection_token?std::optional<std::uint32_t>{player}:std::nullopt;
            });
            try {
                const auto before=stats.Snapshot();
                (void)router.Dispatch("ae_protect_action",protection_token);
                if(stats.Snapshot()[0xf0u/4u]!=before[0xf0u/4u]+1u)
                    throw std::runtime_error("protection event did not increment stat 0");
            } catch(const std::exception& e) {ownership_failure=std::string("protection: ")+e.what();}
            actor_stats.UnbindProtectionResolver();
            try {
                (void)router.Dispatch("ae_protect_action",protection_token);
                if(ownership_failure.empty())ownership_failure="expired protection event was accepted";
            } catch(const std::exception&) {}
            CombatActorActionEvents actions(start.Registry(),router,skill,execution,start.ManagerEvents());
            actor_stats.BindActorEvents(actions);
            const auto previous_state=start.ManagerEvents().ActionState(player);
            try {
                const auto before=stats.Snapshot();
                actions.FleeFailed(player);
                if(stats.Snapshot()[(0xf0u+10u*4u)/4u]!=before[(0xf0u+10u*4u)/4u]+1u)
                    throw std::runtime_error("flee failure event did not increment stat 10");
            } catch(const std::exception& e) {if(ownership_failure.empty())ownership_failure=std::string("flee: ")+e.what();}
            actor_stats.UnbindActorEvents(actions);
            start.ManagerEvents().SetActionState(player,previous_state);
            CombatReactionOwner reaction(start.Registry(),execution,actions,actor_stats,
                [&](std::uint32_t id)->ActorPlayback& {
                    if(start.Registry().Kind(id)==CombatActorKind::player)return start.Registry().Player(id).Playback();
                    return start.Registry().Monster(id).Playback();
                });
            std::uint32_t reaction_token{};
            const auto reaction_observer=router.Subscribe(router.Key("ae_fend_offed"),1u,[&](std::uint32_t token){
                reaction_token=token;
                Check(actor_stats.ActorFromFacet(token)!=actor_stats.ReadWord(token+4u));
            });
            reaction.FendOffed(player,enemy);
            Check(reaction_token!=0u);
            bool reaction_expired{};try{(void)actor_stats.ActorFromFacet(reaction_token);}catch(const std::exception&){reaction_expired=true;}
            Check(reaction_expired);
            Check(router.Unsubscribe(reaction_observer));reaction.Close();
            std::uint32_t expired{};
            const auto observe=router.Subscribe(router.Key("ae_joint_attack"),1u,[&](std::uint32_t token){
                expired=token;Check(actor_stats.OwnsCurrentPayload(token)&&actor_stats.DecodeActorIdentity(token)==player);
                Check(actor_stats.ActorFromFacet(token)!=actor_stats.ReadWord(token+4u));
            });
            const auto before=stats.Snapshot();
            (void)actor_stats.DispatchActorEvent("ae_joint_attack",player,enemy);
            Check(stats.Snapshot()[(240u+4u)/4u]==before[(240u+4u)/4u]+1u);
            (void)actor_stats.DispatchActorEvent("ae_react_attack",player);
            Check(stats.Snapshot()[(240u+5u*4u)/4u]==before[(240u+5u*4u)/4u]+1u);
            bool missing_target{};try{(void)actor_stats.DispatchActorEvent("ae_physical_attack",player);}catch(const std::invalid_argument&){missing_target=true;}Check(missing_target);
            bool expired_rejected{};try{(void)actor_stats.ActorFromFacet(expired);}catch(const std::exception&){expired_rejected=true;}Check(expired_rejected);
            Check(!actor_stats.OwnsCurrentPayload(expired));expired_rejected=false;
            try{(void)actor_stats.DecodeActorIdentity(expired);}catch(const std::exception&){expired_rejected=true;}Check(expired_rejected);
            Check(router.Unsubscribe(observe));
            const auto iterator=actor_stats.CreateIterator(actor_stats.GetActorManager()+32u);
            Check(!actor_stats.IteratorDone(iterator));const auto address=actor_stats.IteratorCurrent(iterator);
            Check(actor_stats.ReadWord(address+804u)==1u && actor_stats.ReadWord(address+1192u)==roster.Players().front().model->RoleData().words[4]);
            Check(actor_stats.ActorProperty52(address,7u)==std::bit_cast<std::uint32_t>(roster.Players().front().model->CurrentStat(7u)));
            auto& status=execution.Property(player);
            (void)status.CreateStatus(1u,1u);
            const auto current_hp=actor_stats.ActorProperty52(address,7u);
            const auto maximum_hp=actor_stats.ActorProperty48(address,0u);
            status.ClearPrimaryStatuses();
            Check(current_hp==std::bit_cast<std::uint32_t>(roster.Players().front().model->CurrentStat(7u)) &&
                  maximum_hp==std::bit_cast<std::uint32_t>(roster.Players().front().model->Stat(0u)));
            bool blocked{};try{actor_stats.Close();}catch(const std::logic_error&){blocked=true;}Check(blocked);
            (void)actor_stats.DestroyIterator(iterator,1u);
            (void)router.Dispatch("combat_start",0u);
            Check(stats.Snapshot()[(240u+14u*4u)/4u]==roster.Players().size());
            bool foreign{};try{(void)router.Dispatch("ae_joint_attack",player);}catch(const std::exception&){foreign=true;}Check(foreign);
        }
        (void)router.Dispatch("re_leave_stage",staged_player);
        for(auto id:ids)start.ManagerEvents().RetireActor(id);
        start.ManagerEvents().UnbindStage(stage);stage.Close();
        roster.Clear();start.ClearWorldResources();lease={};resources.Reset();request.ClearAssignedRequest();
        if(!ownership_failure.empty())throw std::runtime_error(ownership_failure);
        std::cout<<"original Combat stats actor provider passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
