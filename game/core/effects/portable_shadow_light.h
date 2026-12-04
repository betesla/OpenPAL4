#pragma once
#include "core/effects/portable_shadow_camera.h"
namespace pal4::portable {
// Parent is an ownership prerequisite, not restored by the light. Global dirty
// order remains with the coordinating Frame checkpoint.
struct ShadowLightRuntimeState {
    std::uint32_t version{1};
    ActorFrameState parent,frame;
    std::array<std::uint32_t,6> values{}; // radius, RGBA, minusCosAngle
    std::uint32_t flags{},private_flags{};
    bool operator==(const ShadowLightRuntimeState&)const=default;
};
// Owned directional light attached to the actual shadow renderer's root.
// Reads reject after that renderer is rebuilt/destroyed or loses its context.
class ShadowLight {
public:
    virtual ~ShadowLight()=default;
    virtual ShadowLightRuntimeState CaptureRuntimeState()const{throw std::logic_error("shadow light checkpoint unavailable");}
    virtual void RestoreRuntimeState(const ShadowLightRuntimeState&){throw std::logic_error("shadow light restoration unavailable");}
    virtual ShadowCameraInput CameraInput(const std::array<float,4>& dimensions,
        const std::array<float,4>& target)=0;
};
}
