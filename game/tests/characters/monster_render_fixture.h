#pragma once
// Shared original-CPK visual fixture. Explicit origin/action/activity flags and
// fitted cameras are diagnostics, not production world-entry or culling policy.
#include "core/characters/monster_scene_resources.h"
#include "core/characters/monster_scene_runtime.h"
#include "core/scene/scene_movement.h"
#include "core/effects/atomic_distance.h"
#include "core/resources/game_path.h"
#include "core/objects/base_object_activity.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>

namespace pal4::portable::test {
inline void RequireMonsterFixture(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class UnboundSceneServices final:public IMonsterPursuitSceneServices {
    [[noreturn]] static void Missing(){throw std::logic_error("model render fixture cannot run scene gameplay");}
public:
    pal4::MonsterProximityActor ControlledActor() override{Missing();}
    pal4::MonsterPursuitTarget Target(std::uint32_t) override{Missing();}
    bool PlayerControlBusy() override{Missing();}
    bool ProcessObjectInteraction(pal4::MonsterBehaviorManagerState&,std::uint32_t,std::uint32_t,float) override{Missing();}
    void DispatchCombatPositions(std::uint32_t,float) override{Missing();}
    void InitializeCombat(std::uint32_t,std::int32_t) override{Missing();}
    void ClearHistoryRecord(std::uint32_t,std::uint32_t) override{Missing();}
    void ProcessActionWithScript(std::uint32_t,float) override{Missing();}
    void VisitArenaObjects(std::uint32_t) override{Missing();}
};
class RenderServices final:public IMonsterSceneRenderServices {
public:
    std::function<void(SceneMonsterHandle,std::uint32_t)> draw;
    // Fixture camera fits one selected model. This does not validate PC frustum culling.
    bool FrustumTestSphere(SceneMonsterHandle,std::uint32_t,std::array<float,4>) override{return true;}
    void DrawClump(SceneMonsterHandle h,std::uint32_t clump) override{draw(h,clump);}

};
template<class Read> auto Records(ArenaSource& source,const std::string& world,const char* member,Read read){
    const auto bytes=source.ReadSceneMember(world+"\\1\\"+member);
    RequireMonsterFixture(bytes.has_value(),"original scene record missing");
    std::istringstream input(std::string(bytes->begin(),bytes->end()));return read(input);
}

template<class F> void WithMonsterRenderFixture(const std::filesystem::path& data,const std::string& world,std::size_t expected,F test,MonsterPoseConsumerFactory pose_factory={},MonsterRootConsumerFactory root_factory={}){
    auto source=std::make_shared<ArenaSource>(data);
    const auto records=Records(*source,world,"mstInfo.mst",ReadSceneMonsters);
    const auto paths=Records(*source,world,"pathway.pwy",ReadScenePaths);
    auto collision=source->ReadOriginalCollision(world,"1");
    CollisionSurface floor(collision.floor);floor.EnableNavigation();SceneMovement ground(collision.floor);
    MonsterOrientationCaches caches;UnboundSceneServices scene;
    std::ifstream actor_file(ResolveOriginalPath(data/"palactor.cpk"),std::ios::binary);RequireMonsterFixture(bool(actor_file),"original actor package missing");
    PackageReader actor_package(actor_file);std::uint32_t identifier=3;
    MonsterSceneRuntime runtime(61,source,records,paths,[]{throw std::logic_error("render fixture cannot consume RNG");return 0u;},MonsterMovementLimits{},std::move(pose_factory),std::move(root_factory));
    runtime.CreateActors({actor_package,ground,caches,floor,collision,scene,
        [](SceneMonsterHandle h){return MonsterSceneActorTokens{0x10000u+h.index*0x10000u,0x200000u+h.index*8u,1,1};},
        [&](SceneMonsterHandle h){return runtime.Monsters().LocalSphere(h)[3];},[&]{return identifier++;},
        [](Point3,Point3)->bool{throw std::logic_error("render fixture cannot query movement collision");},
        [](MonsterHelperHandle)->std::vector<MonsterMovementObstacle>{throw std::logic_error("render fixture cannot query obstacles");}});
    auto& actors=runtime.Monsters();RequireMonsterFixture(actors.Size()==expected,"original monster count differs");
    for(std::size_t i=0;i<runtime.ActorCount();++i){
        auto& actor=runtime.Actor(i);pal4::BaseObjectState base;
        std::copy_n(actor.State().words.begin(),base.words.size(),base.words.begin());
        (void)pal4::BaseObjectActivity::SetStateFlag(base,1);
        actor.State().words[0x1f0/4]=base.Read(0x1f0);actor.State().words[9]=1; // Explicit visual/world-entry fixture.
    }
    DistanceOptimization distance;distance.SetEnabled(false); // Explicit visual fixture, no game settings changed.
    test(runtime,actors,distance);
    runtime.Close();RequireMonsterFixture(runtime.Closed(),"render fixture did not release original actor owners");
}
}
