#pragma once
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_render_state.h"
#include "core/effects/particle_random.h"
#include "core/effects/portable_effect_camera_object.h"

namespace pal4::portable {
struct RenderCamera;
// Owns one original ThunderObject, including its decoded texture and dynamic
// lightning geometry. The sequence must retire task borrowers first.
class EffectThunder final : public EffectVisualTarget, public EffectPositionTarget, public EffectRotationTarget {
public:
    EffectThunder(const BinaryXmlNode&,EffectTextures&,ParticleRandom&,EffectObjectCounts&);
    ~EffectThunder() override;
    EffectThunder(const EffectThunder&)=delete;
    EffectThunder& operator=(const EffectThunder&)=delete;
    const Scene& Mesh()const;
    const std::array<float,16>& Transform()const;
    EffectRenderState RenderState()const;
    std::vector<DrawAppearance> Appearance()const;
    bool Visible()const;
    double Duration()const;
    void SetParentTransform(const std::array<float,16>&);
    void SetSceneCamera(const RenderCamera&);
    void BindLiveTargetReader(IEffectCameraObjectHost::LiveTargetReader);
    void BindStoredTargetReader(IEffectCameraObjectHost::LiveTargetReader);
    void Show(bool)override;
    void Reset();
    std::array<float,3> Scale()const override;
    void SetScale(std::array<float,3>,bool=false)override;
    std::array<float,3> Rotation()const override;
    void SetRotation(std::array<float,3>,bool=false)override;
    std::array<float,3> Position()const override;
    void SetPosition(std::array<float,3>,bool=false)override;
    std::uint32_t TaskFacet(std::uint32_t,std::string_view)const override;
    void SetColor(std::array<std::uint8_t,4>)override;
    std::array<std::uint8_t,4> Color()const override;
    void SetColorMode(std::uint8_t)override;
    void SetTimedMode(bool);
    void Advance(double);
    void WriteReport(std::ostream&)const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
