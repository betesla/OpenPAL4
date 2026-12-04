#pragma once
#include "core/characters/monster_pursuit_frame.h"
#include "core/characters/actor_resource_frame.h"
#include "core/objects/object_memory.h"
#include "core/characters/monster_encounter_storage.h"
#include "core/scene/collision_actor.h"
#include <string_view>

namespace pal4::portable {
class IMonsterSceneRenderServices {
public:
    virtual ~IMonsterSceneRenderServices()=default;
    virtual bool FrustumTestSphere(SceneMonsterHandle,std::uint32_t camera,std::array<float,4> sphere)=0;
    virtual void DrawClump(SceneMonsterHandle,std::uint32_t clump)=0;
};
struct MonsterSceneRenderResult {
    std::uint32_t active_objects{},render_successes{},visible_objects{},animation_calls{},character_updates{};
};
struct MonsterActorIdentity {std::uint32_t manager{},clump{};};
class IMonsterActorIdentityDomain {
public:
    virtual ~IMonsterActorIdentityDomain()=default;
    virtual ObjectMemory& Memory()=0;
    virtual MonsterActorIdentity Bind(SceneMonsterHandle,MonsterBehaviorManagerState&)=0;
    virtual std::uint32_t Frame(std::uint32_t clump,SceneMonsterHandle)=0;
    virtual void Unbind(std::uint32_t manager)=0;
};
// 所有引用和回调均由场景拥有并须活得更久；不推测初始动作或玩法服务。
// 单线程使用，禁止在帧更新及其回调期间关闭或销毁。
class MonsterSceneActor final {
public:
    MonsterSceneActor(MonsterMovementWorld&, SceneMonsterInstances&, SceneMonsterHandle,
        MonsterOrientation&, MonsterMovementBehavior::Radius, MonsterMovementBehavior::Identifier,
        PackageReader&, std::uint32_t manager, std::uint32_t clump, std::uint32_t mode, std::uint32_t extra,
        CollisionSurface&, const CollisionMesh&, MovementCollisionQuery,
        IMonsterPursuitSceneServices&);
    MonsterSceneActor(MonsterMovementWorld&, SceneMonsterInstances&, SceneMonsterHandle,
        MonsterOrientation&, MonsterMovementBehavior::Radius, MonsterMovementBehavior::Identifier,
        PackageReader&, IMonsterActorIdentityDomain&, std::uint32_t mode, std::uint32_t extra,
        CollisionSurface&, const CollisionMesh&, MovementCollisionQuery,
        IMonsterPursuitSceneServices&);
    ~MonsterSceneActor();
    MonsterSceneActor(const MonsterSceneActor&)=delete;
    MonsterSceneActor& operator=(const MonsterSceneActor&)=delete;
    MonsterBehaviorManagerState& State();
    MonsterMovementBehavior& Behavior();
    MonsterBaseMotion& Motion();
    MonsterPursuitFrame& Frame();
    MonsterEncounterStorage& Encounter();
    std::uint32_t EnterPursuit(std::uint32_t target);
    std::uint32_t CleanupSceneBehavior();
    std::string_view AnimationName() const;
    bool SelectAnimation(std::string_view name);
    void RestartAnimation();
    std::uint32_t RestartAnimationFlag() const;
    void SetRestartAnimationFlag(std::uint32_t value);
    std::uint32_t ReplaceBehaviorComponent(std::uint32_t source,
                                           bool dispatch_fields);
    std::uint32_t ManagerToken() const noexcept;
    SceneMonsterHandle Handle() const noexcept;
    bool UsesInstances(const SceneMonsterInstances&) const noexcept;
    std::string Label() const;
    // Calls shared BaseObjectActivity/Resource/Animation/CollisionActor rules.
    // Platform services provide culling/drawing; callbacks use this actor's
    // actual state and path storage through the shared game implementations.
    MonsterSceneRenderResult Render(std::uint32_t camera,IMonsterSceneRenderServices&);
    // 调用方可显式检查解绑或原成员释放错误；关闭后不可继续使用。
    void Close();
private:
    friend class MonsterSceneActors;
    bool CanAttachScene() const noexcept;
    void AttachScene(const bool* allow_close);
    struct Impl;std::unique_ptr<Impl> impl_;
    void Initialize(MonsterOrientation&,MonsterMovementBehavior::Radius,MonsterMovementBehavior::Identifier,
        PackageReader&,std::uint32_t clump,std::uint32_t mode,std::uint32_t extra,
        CollisionSurface&,const CollisionMesh&,MovementCollisionQuery,IMonsterPursuitSceneServices&);
};
}
