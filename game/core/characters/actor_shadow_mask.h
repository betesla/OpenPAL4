#pragma once
#include "core/characters/actor.h"
#include "core/effects/portable_shadow_camera.h"
#include "core/characters/actor_resource_pose.h"
#include "core/effects/shadow_actor_runtime_state.h"
#include "core/effects/shadow_frame_resources.h"
#include <memory>
#include <optional>
namespace pal4::portable {
class RenderBackend;
class ShadowHookNames;
enum class ShadowCameraAllocation { immediate, deferred };
struct ActorShadowMaskRuntimeState {
    std::uint32_t version{1};
    ShadowMaskSequenceOptions options;
    ShadowActorRuntimeState resource;
    std::optional<ShadowCameraRuntimeState> camera;
    std::optional<RenderTexturePixels> image;
    bool initialized{},has_image{};
    bool operator==(const ActorShadowMaskRuntimeState&)const=default;
};
// Owns the real shadow actor/light, numeric camera and opaque mask surfaces.
// Complete GameResourceManager activation and world BOX ownership are separate.
class ActorShadowMask {
public:
    ActorShadowMask(RenderBackend&,const Actor& originalShadow,std::shared_ptr<ShadowHookNames>,ShadowMaskSequenceOptions={},ShadowCameraAllocation=ShadowCameraAllocation::immediate);
    ~ActorShadowMask();
    ActorShadowMask(const ActorShadowMask&)=delete;
    ActorShadowMask& operator=(const ActorShadowMask&)=delete;
    void Render(std::span<const Matrix> mainPose,const Matrix& actualRoot,
        const std::array<float,4>& localSphere,const std::array<float,4>& worldSphere);
    ActorSecondaryRootServices RootServices();
    ActorFrameState BorrowRootFrameState()const;
    // Root belongs to original resource events; mask update borrows pose only.
    void RenderResourcePose(std::span<const Matrix> mainPose,
        const std::array<float,4>& localSphere,const std::array<float,4>& worldSphere);
    // Borrowed only after successful Render; it must not outlive this owner.
    RenderTexture& Image();
    // Consume this owner's latest successful mask using its actual updated
    // shadow camera. Caller retains the owner throughout the synchronous query.
    // Current target updates only the projection query frustum, preserving the
    // mask's earlier pose/camera. Original resource bounds can change between
    // its resource update and separate character camera pass.
    ShadowProjectionStats ProjectGround(const ShadowGroundSettings&,const ShadowProjectionQuery&,
        const std::array<float,4>* currentTarget=nullptr);
    // Camera/rasters are a separate original enable/disable lifetime. Keep
    // the actual shadow Clump/root/light intact across reactivation.
    // The creating backend must remain alive for ActivateCamera calls; already
    // created resources retain their device when its factory is released.
    void ActivateCamera();
    void DeactivateCamera();
    bool CameraActive()const;
    bool Failed()const;
    ActorShadowMaskRuntimeState CaptureRuntimeState()const;
    ShadowFrameResources BorrowFrameResources()const;
    // Restore into an unbound owner with its creating backend still alive.
    // Bound owners reject replacement; use a fresh owner and explicitly rebind
    // RootServices afterwards. Consumer lifetimes are not serialized.
    void RestoreRuntimeState(const ActorShadowMaskRuntimeState&);
private:
    struct Impl;std::shared_ptr<Impl> impl_;
};
}
