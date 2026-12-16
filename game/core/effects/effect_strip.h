#pragma once
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_render_state.h"
namespace pal4 { class IStripQueueRuntime; }
namespace pal4::portable {
// Owns the original StripObject state, original-CPK texture and emitted mesh.
// Rendering borrows them; task queues must retire before this object.
class EffectStrip final:public EffectVisualTarget,public EffectPositionTarget,public EffectRotationTarget {
public:
    EffectStrip(const BinaryXmlNode&,EffectTextures&,EffectObjectCounts&);
    ~EffectStrip() override;
    EffectStrip(const EffectStrip&)=delete;
    EffectStrip& operator=(const EffectStrip&)=delete;
    const Scene& Mesh()const;
    const std::array<float,16>& Transform()const;
    EffectRenderState RenderState()const;
    std::vector<DrawAppearance> Appearance()const;
    bool Visible()const;
    bool RenderLast()const;
    double Duration()const;
    void SetParentTransform(const std::array<float,16>&);
    void Show(bool)override;
    void Reset();
    std::array<float,3> Scale()const override;
    void SetScale(std::array<float,3>,bool additive=false)override;
    std::uint32_t TaskFacet(std::uint32_t,std::string_view)const override;
    void BindMessageParent(std::uint32_t);
    std::uint32_t QueueMessage(std::uint32_t,std::uint32_t,pal4::IStripQueueRuntime&);
    std::array<float,3> Rotation()const override;
    std::array<float,3> Position()const override;
    void SetRotation(std::array<float,3>,bool additive=false)override;
    void SetPosition(std::array<float,3>,bool additive=false)override;
    void ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion);
    void SetColor(std::array<std::uint8_t,4>)override;
    std::array<std::uint8_t,4> Color()const override;
    void SetColorMode(std::uint8_t)override;
    void SetTimedMode(bool);
    void Advance(double);
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
