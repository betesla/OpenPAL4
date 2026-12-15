#pragma once
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_render_state.h"
namespace pal4::portable {
class EffectDynamicStrip final:public EffectVisualTarget,public EffectPositionTarget,public EffectRotationTarget {
public:
    EffectDynamicStrip(const BinaryXmlNode&,EffectTextures&,EffectObjectCounts&);
    ~EffectDynamicStrip() override;
    EffectDynamicStrip(const EffectDynamicStrip&)=delete;
    EffectDynamicStrip& operator=(const EffectDynamicStrip&)=delete;
    void Show(bool)override;
    std::array<float,3> Scale()const override;
    void SetScale(std::array<float,3>,bool=false)override;
    std::array<float,3> Position()const override;
    void SetPosition(std::array<float,3>,bool=false)override;
    void SetTrackPosition(std::array<float,3>);
    std::array<float,3> Rotation()const override;
    void SetRotation(std::array<float,3>,bool=false)override;
    std::uint32_t TaskFacet(std::uint32_t,std::string_view)const override;
    std::array<std::uint8_t,4> Color()const override;
    void SetColor(std::array<std::uint8_t,4>)override;
    void SetColorMode(std::uint8_t)override;
    void SetTimedMode(bool);
    void Reset();void Advance(double);
    void SetParentTransform(const std::array<float,16>&);
    void ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion);
    [[nodiscard]] bool Visible()const;
    [[nodiscard]] double Duration()const;
    [[nodiscard]] const std::array<float,16>& Transform()const;
    [[nodiscard]] Scene Mesh()const;
    [[nodiscard]] EffectRenderState RenderState()const;
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
