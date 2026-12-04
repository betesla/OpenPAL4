#pragma once
#include "core/combat/native_combat_world_resources.h"
#include "core/combat/native_combat_world_scene_events.h"
#include "core/combat/native_combat_monster_manager.h"
#include "core/characters/native_actor_instance_pool.h"
#include "core/characters/native_monster_record_catalog.h"
#include "core/scripting/native_script_event_router.h"
#include "core/characters/actor_facet_event_record.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::test {
// Constructor-level actor fixture, deliberately without the normal new-actor
// initializer. It proves null-child event behavior, not playable Quick Start.
inline void VerifyNativeCombatUnloadedScene(NativePkFileManagerRuntime& packages,
    NativePalGameIVTextureStorage& textures,NativeMonsterRecordCatalog& records,
    NativeSkillRecordCatalog& skills,INativeSkillSystemServices& system,
    const std::filesystem::path& output){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto rejects=[&](auto&& f,const char* why){
        bool rejected{};try{f();}catch(const std::logic_error&){rejected=true;}check(rejected,why);
    };
    unsigned model_creations{};
    NativeActorInstancePool pool([]{return true;},[&](std::string_view)->NativeActorInstancePool::Owner{
        ++model_creations;throw std::logic_error("unloaded scene fixture must not load models");
    });
    NativeScriptEventRouter router;
    NativeCombatMonsterManager monsters(pool,records,skills,router,system);
    const auto actor=monsters.CreateMonster(2579,0u);
    check(actor&&!monsters.SceneChild(actor),"actual constructed Monster has no model");
    NativeCombatWorldResources world(packages,textures);
    check(!world.Loaded(),"fixture world remains unloaded");
    const auto baseline=router.SubscriptionCount();
    NativeCombatWorldSceneEvents events(world,router,monsters);
    check(events.SubscriptionCount()==4u,"unloaded world binds all four scene events");
    class Record final : public IActorFacetEventRecordRuntime {
    public:
        std::uint32_t word{};
        std::uint32_t Address(){return reinterpret_cast<std::uint32_t>(&word);}
        std::uint32_t ReadWord(std::uint32_t a) override {if(a!=Address())throw std::logic_error("foreign fixture record");return word;}
        void WriteWord(std::uint32_t a,std::uint32_t v) override {if(a!=Address())throw std::logic_error("foreign fixture record");word=v;}
        void ResetTemporaryHandle(std::uint32_t&,std::uint32_t&) override {throw std::logic_error("fixture record has no handle");}
    } record;
    const auto dispatch=[&](std::string_view name,std::uint32_t a){
        (void)ActorFacetEventRecord::ConstructFacet(record.Address(),a,record);
        (void)router.Dispatch(name,record.Address());
    };
    for(auto name:{"me_join_scene","me_leave_scene","re_join_scene","re_leave_scene"})dispatch(name,0u);
    dispatch("me_join_scene",actor);dispatch("me_leave_scene",actor);
    rejects([&]{dispatch("me_join_scene",actor+4u);},"foreign Monster facet still rejects");
    rejects([&]{dispatch("re_join_scene",actor);},"missing Player owner still rejects");
    rejects([&]{world.Reset();},"bound unloaded world cannot reset");
    rejects([&]{monsters.Close();},"bound model-less actor owner cannot close");
    rejects([&]{NativeCombatWorldSceneEvents duplicate(world,router,monsters);},"duplicate unloaded world binding rejects");
    {
        auto lease=world.BorrowFrame();
        rejects([&]{dispatch("me_join_scene",actor);},"even null-child events retain frame lease exclusion");
        rejects([&]{events.Close();},"Close retains frame lease exclusion");
    }
    dispatch("me_join_scene",actor);dispatch("me_leave_scene",actor);
    check(!world.Loaded()&&!world.GeometryAllocations()&&!model_creations&&!monsters.SceneChild(actor),
          "null-child events do not load world/model or allocate geometry");
    events.Close();events.Close();
    check(router.SubscriptionCount()==baseline,"Close removes only scene subscriptions");
    world.Reset();monsters.Close();
    check(!router.SubscriptionCount()&&!pool.CachedCount(),"actual constructor owners retire without leaked subscriptions/models");
    std::ofstream report(output/"quick-unloaded-scene.json");
    report<<"{\"status\":\"passed\",\"actual_monster_constructor\":true,\"world_loaded\":false,"
        "\"model_creations\":"<<model_creations<<",\"null_child_events\":true,\"ownership_guards\":true,"
        "\"frame_lease_guards\":true,\"cleanup\":true,\"actual_quick_combat\":false}";
    check(bool(report),"unloaded scene receipt written");
}
}
