#pragma once
#include "core/effects/render_device.h"
#include "core/effects/render_frame_runtime_state.h"
#include <memory>
namespace pal4::portable {
// Numeric snapshots of the actual light frame, not a replacement light owner.
// Source modelling and LTM differ when the light belongs to an actor hierarchy.
// Matrices use portable affine layout (indices 3/7/11 = 0, 15 = 1);
// original RenderWare flags are supplied separately, never as float padding.
struct ShadowCameraInput {
    std::array<float,16> sourceLocal{},sourceWorld{};
    std::uint32_t localFlags{3},worldFlags{3};
    std::array<float,4> dimensions{},target{};
};
struct ShadowCameraSnapshot {
    RenderCamera camera;
    std::array<float,3> maximum{},minimum{};
    std::uint32_t frustumType{};
};
struct ShadowMaskSequenceOptions {
    bool moveAlongTarget{};
    bool downsample{true};
    std::uint32_t filterPasses{2};
    bool operator==(const ShadowMaskSequenceOptions&)const=default;
};
// Owned cameras only. Global cross-resource dirty order, light/actor/texture
// state and chapter activation remain with their coordinating owners.
struct ShadowCameraRuntimeState {
    std::uint32_t version{1};
    RenderCameraNumericState primary,auxiliary;
    ActorMatrixState source_local,source_world;
    // sourceLocal[16],sourceWorld[16],dimensions[4],target[4],then matrix flags.
    std::array<std::uint32_t,42> input{};
    std::array<std::uint32_t,6> bounds{};
    std::uint32_t frustum_type{};
    bool initialized{};
    std::vector<std::uint32_t> dirty_order;
    bool operator==(const ShadowCameraRuntimeState&)const=default;
};
// Original ordinary CameraRenderPass::Render inputs. Special sector/fog
// rendering has a different service boundary and is not selected implicitly.
struct ShadowGroundSettings {
    bool enabled{};
    float strength{},frustumScale{};
    std::uint32_t mode{};
};
// Real resource consumer for the original CameraRenderPass::RenderScene order.
// It owns geometry callbacks and the three mask/texture processing stages.
class ShadowMaskStages {
public:
    virtual ~ShadowMaskStages()=default;
    virtual void PrepareGeometry(bool after)=0;
    virtual void RenderMask(const RenderCamera&)=0;
    virtual void Downsample()=0;
    virtual void Filter(std::uint32_t iterations)=0;
};
class ShadowCamera {
public:
    virtual ~ShadowCamera()=default;
    virtual ShadowCameraRuntimeState CaptureRuntimeState()const{throw std::logic_error("shadow camera checkpoint unavailable");}
    virtual void RestoreRuntimeState(const ShadowCameraRuntimeState&){throw std::logic_error("shadow camera restoration unavailable");}
    // The original shadow resource owns a separate, default auxiliary camera.
    // Texture passes must not inherit the main scene camera's clipping values.
    virtual void Downsample(RenderTexture&,RenderTexture&){throw std::logic_error("shadow auxiliary camera unavailable");}
    virtual void Filter(RenderTexture&,RenderTexture&,std::uint32_t){throw std::logic_error("shadow auxiliary camera unavailable");}
    // Original camera initialization copies the light's modelling matrix once.
    virtual void Initialize(const ShadowCameraInput&)=0;
    // Original per-frame update copies the light LTM, updates frame objects,
    // optionally moves along target, then updates clipping, target and bounds.
    virtual ShadowCameraSnapshot Update(const ShadowCameraInput&,bool moveAlongTarget,
        bool specialMode,float frustumScale)=0;
    // Ordinary RGB mask sequence. ProjectGround consumes the same updated
    // shadow camera; full sector/fog projection is a separate capability.
    virtual RenderCamera RenderSequence(const ShadowCameraInput&,const ShadowMaskSequenceOptions&,
        ShadowMaskStages&)=0;
    // Active main frame; the mask must belong to this camera's device. The
    // actual synchronous BOX provider remains supplied by the world caller.
    virtual ShadowProjectionStats ProjectGround(RenderTexture&,const ShadowGroundSettings&,
        const ShadowProjectionQuery&,const std::array<float,4>* currentTarget=nullptr)=0;
};
}
