#pragma once
#include "core/combat/combat_actor_registry.h"
#include "core/scene/arena_source.h"
#include "core/characters/actor_playback.h"
#include "core/characters/actor_root_events.h"
#include "core/characters/actor_runtime_state.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>

namespace pal4::portable {
class ActorRenderer;
// These services own actual Combat activity, camera cleanup and scene/effect
// deactivation. They must outlive the pool and checked-out model bindings.
class ICombatModelLifecycle {
public:
    virtual ~ICombatModelLifecycle()=default;
    virtual bool CombatInactive() const=0;
    // Completes 52AA20 child material/slot initialization after playback reset.
    virtual void InitializeFrame(Actor&,ActorPlayback&)=0;
    virtual void DisableCamera(Actor&,ActorPlayback&)=0;
    // Parent is a current logical association. It can be zero for a repeated
    // pool-return cleanup after deactivation; clean owned resources idempotently.
    virtual void Deactivate(Actor&,ActorPlayback&,std::uint32_t parent)=0;
    virtual Matrix SetScale(Actor&,std::array<float,3>) {
        throw std::logic_error("Combat canonical model scaling is not bound");
    }
    virtual ActorRenderer& Renderer(Actor&) {throw std::logic_error("Combat model renderer unavailable");}
};
class CombatModelBinding;
class CombatPlayerModelCache;
class ICombatChildResources;
struct CombatBoundModelView {
    const Actor& actor;
    ActorPlayback& playback;
    std::uint32_t parent;
    std::array<float,3> position;
    Matrix instance_transform{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    ICombatChildResources* resources{};
};
class ICombatSceneModel;
class SceneRenderQueue;
struct CombatHandObservation {
    bool right{},active{},alternate_resource{};
    std::string hook,resource,variant;
    ActorFrameState root;
};
class ICombatChildResources {
public:
    virtual ~ICombatChildResources()=default;
    // Deactivation may be repeated on a cached child; both operations must
    // retain remaining owned resources when they throw so callers can retry.
    virtual void Deactivate()=0;
    virtual void Close()=0;
    // Called once before the frame, after actor movement; GPU draw stays in the effect phase.
    virtual void AdvanceAttached(float) {}
    virtual void RenderAttachedEffects() {}
    virtual void SetHandActive(bool,bool) { throw std::logic_error("Combat hand activation is not supported by this resource owner"); }
    virtual bool HasHand(bool) const { throw std::logic_error("Combat hand query is not supported by this resource owner"); }
    // Observe owned attachments without synchronizing their frames.
    virtual std::vector<CombatHandObservation> ObserveHands() const { return {}; }
    virtual void SetHandMaterialColor(bool,std::uint32_t) { throw std::logic_error("Combat hand material is not supported by this resource owner"); }
    virtual void RefreshHandAlphaBindings(bool) { throw std::logic_error("Combat hand alpha is not supported by this resource owner"); }
    // Optional child-owned render attachments (for example Player hands) are
    // drawn after the body using the same sampled local-to-clump pose.
    virtual void RenderAttached(const CombatBoundModelView&,
                                std::span<const Matrix>,SceneRenderQueue* = nullptr) {}
};
class ICombatModelScene {
public:
    virtual ~ICombatModelScene()=default;
    virtual void Activate(ICombatSceneModel&)=0;
    virtual void Deactivate(ICombatSceneModel&)=0;
    virtual bool Contains(const ICombatSceneModel&) const noexcept=0;
    virtual void RequireMutation(const ICombatSceneModel&) const=0;
};
class ICombatSceneModel {
public:
    virtual ~ICombatSceneModel()=default;
    virtual CombatBoundModelView View()=0;
    virtual ActorRenderer& Renderer(){throw std::logic_error("Combat scene model renderer unavailable");}
    virtual void EnterScene(ICombatModelScene&)=0;
    virtual void DetachScene()=0;
    virtual void RequireMutation() const=0;
    virtual void SetPosition(std::array<float,3>)=0;
    virtual void SetRotationDegrees(std::array<float,3>)=0;
    [[nodiscard]] virtual std::array<float,3> RotationDegrees() const noexcept=0;
    virtual void SetScale(std::array<float,3>)=0;
    [[nodiscard]] virtual std::array<float,3> Scale() const noexcept=0;
    virtual void SetMaterialColor(std::uint32_t) { throw std::logic_error("Combat model material color unavailable"); }
    virtual void ResetAlphaAndQueue(float) { throw std::logic_error("Combat model alpha queue unavailable"); }
    [[nodiscard]] virtual ICombatChildResources* Resources() noexcept=0;
    virtual void AdoptResources(std::unique_ptr<ICombatChildResources>)=0;
};
struct CombatActorRenderConsumers {
    ActorPoseConsumer animation;
    ActorRootConsumer root;
    std::function<void(std::uint32_t)> material{};
    std::function<void()> refresh_alpha{};
    std::function<Matrix(std::array<float,3>)> position{};
    std::function<Matrix(std::array<float,3>)> rotation{};
};
using CombatActorRenderBindingFactory =
    std::function<CombatActorRenderConsumers(const Actor&)>;
class CombatModelPool final {
public:
    CombatModelPool(std::shared_ptr<ArenaSource>,ICombatModelLifecycle&);
    CombatModelPool(std::shared_ptr<ArenaSource>,ICombatModelLifecycle&,
                    CombatActorRenderBindingFactory);
    ~CombatModelPool();
    CombatModelPool(const CombatModelPool&)=delete;
    CombatModelPool& operator=(const CombatModelPool&)=delete;
    [[nodiscard]] std::size_t CachedCount() const noexcept;
    void Clear();
private:
    friend class CombatModelBinding;
    friend class CombatPlayerModelCache;
    struct Impl;std::unique_ptr<Impl> impl_;
};
// RefreshResource owns the checked-out child. Scene consumers borrow this
// view until the next Refresh/Detach, never across pool or binding destruction.
class CombatModelBinding final {
public:
    CombatModelBinding(CombatActorRegistry&,std::uint32_t monster,CombatModelPool&);
    ~CombatModelBinding();
    CombatModelBinding(const CombatModelBinding&)=delete;
    CombatModelBinding& operator=(const CombatModelBinding&)=delete;
    void Refresh();
    void Detach();
    void EnterScene(ICombatModelScene&);
    void DetachScene();
    [[nodiscard]] bool Attached() const noexcept;
    [[nodiscard]] bool OwnsChild() const noexcept;
    [[nodiscard]] std::uint32_t ParentIdentity() const noexcept;
    void PlayAction(std::string_view action,std::uint8_t flag,const std::function<void()>& touch_skills);
    void SetPosition(std::array<float,3> position);
    [[nodiscard]] CombatBoundModelView View();
    [[nodiscard]] ICombatSceneModel& SceneModel();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
