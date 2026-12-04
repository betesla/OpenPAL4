#pragma once
#include "core/characters/actor_shadow_mask.h"
#include "core/characters/actor_renderer.h"
#include <functional>
#include <type_traits>
#include <utility>
namespace pal4 {class GameResourceManager;class IRwDictSchemaUpdateRuntime;}
namespace pal4::portable {
class SceneWorldRenderer;
// Caller-issued identities in its real resource address domain. The binding
// owns the shadow/light represented by these words, never native pointers.
struct ActorShadowIdentities {std::uint32_t shadow{},light{},world{};};
// Numeric prerequisites owned by the canonical game resource. Pointer-like
// identities are represented only by presence and supplied again on restore.
struct ActorShadowResourceConditions {
    std::array<std::uint32_t,32> pose_bounds{}; // canonical words40..71
    std::uint32_t mode{},previous_visible{},uv_time_scale{};
    bool loaded{},schema_present{},uv_list_present{};
    bool operator==(const ActorShadowResourceConditions&)const=default;
};
struct ActorShadowBindingRuntimeState {
    std::uint32_t version{1},enabled{};
    ActorShadowResourceConditions resource;
    ActorShadowMaskRuntimeState mask;
    bool resource_root{};
    bool operator==(const ActorShadowBindingRuntimeState&)const=default;
};
using ActorShadowPose=ActorPoseView;
class ActorShadowPoseSource {
    std::function<ActorShadowPose()> callback_;
    std::weak_ptr<ActorRenderer> actor_;
    friend ActorShadowPoseSource MakeActorShadowPoseSource(std::shared_ptr<ActorRenderer>);
public:
    ActorShadowPoseSource()=default;
    template<class F>requires(!std::is_same_v<std::remove_cvref_t<F>,ActorShadowPoseSource>&&std::is_invocable_r_v<ActorShadowPose,F&>)
    ActorShadowPoseSource(F&& callback):callback_(std::forward<F>(callback)){}
    explicit operator bool()const{return bool(callback_);}
    ActorShadowPose operator()()const{return callback_();}
    bool UsesActor(const ActorRenderer& actor)const{return actor_.lock().get()==&actor;}
};
// Retains the real main resource; observes its already-produced pose without
// retaining a stale frame span or sampling another animation clock.
ActorShadowPoseSource MakeActorShadowPoseSource(std::shared_ptr<ActorRenderer>);
// Canonical shared GameResourceManager state must outlive this binding. The
// source borrows the actual main pose/root synchronously, without sampling it.
class ActorShadowBinding {
public:
    ActorShadowBinding(RenderBackend&,pal4::GameResourceManager&,const Actor& originalShadow,
        std::shared_ptr<ShadowHookNames>,ActorShadowIdentities,
        std::shared_ptr<SceneWorldRenderer>,ActorShadowPoseSource,ShadowMaskSequenceOptions={});
    // Exactly the canonical92-word resource prefix of an existing game actor.
    // No copied manager or C++ object overlay is constructed in that storage.
    ActorShadowBinding(RenderBackend&,std::span<std::uint32_t> canonicalResource,const Actor& originalShadow,
        std::shared_ptr<ShadowHookNames>,ActorShadowIdentities,
        std::shared_ptr<SceneWorldRenderer>,ActorShadowPoseSource,ShadowMaskSequenceOptions={});
    ~ActorShadowBinding();
    ActorShadowBinding(const ActorShadowBinding&)=delete;
    ActorShadowBinding& operator=(const ActorShadowBinding&)=delete;
    std::uint32_t Enable(std::uint32_t enabled);
    // Scene handoff only: the old camera must have been disabled by its real
    // leave event. Retains Clump/light/root/pose; subsequent BOX queries use
    // the supplied live world. Does not replay entry or allocate a camera.
    void RebindWorld(std::shared_ptr<SceneWorldRenderer>,std::uint32_t identity);
    ActorSecondaryRootServices RootServices();
    ActorFrameState BorrowRootFrameState()const;
    bool Update(float elapsed,pal4::IRwDictSchemaUpdateRuntime& actualSchema);
    bool Render(const ShadowGroundSettings&,ShadowProjectionStats&);
    RenderTexture& Image();
    void Close();
    bool Failed()const;
    ActorShadowBindingRuntimeState CaptureRuntimeState()const;
    bool UsesCanonicalResource(std::span<std::uint32_t>)const;
    bool UsesPoseActor(const ActorRenderer&)const;
    const ActorShadowMask& BorrowFrameMask()const;
    // Restore into a fresh canonical resource whose shadow words11..13 are
    // zero. Main/world/pose must already belong to their restored owners.
    // No Enable/update/pose callback is replayed. If resource_root was true,
    // call RootServices before using the restored binding.
    static std::unique_ptr<ActorShadowBinding> RestoreRuntimeState(RenderBackend&,
        std::span<std::uint32_t> canonicalResource,const Actor& originalShadow,
        std::shared_ptr<ShadowHookNames>,ActorShadowIdentities,
        std::shared_ptr<SceneWorldRenderer>,ActorShadowPoseSource,
        const ActorShadowBindingRuntimeState&);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    explicit ActorShadowBinding(std::unique_ptr<Impl>)noexcept;
};
}
