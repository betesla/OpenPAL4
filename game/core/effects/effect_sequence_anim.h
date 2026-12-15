#pragma once
#include "core/effects/effect_billboard.h"
namespace pal4 { class ISequenceAnimQueueRuntime; }
namespace pal4::portable {
class EffectSequenceAnim final:public EffectVisualTarget,public EffectPositionTarget,public EffectRotationTarget {
public:
    EffectSequenceAnim(const BinaryXmlNode&,EffectTextures&,EffectObjectCounts&);
    ~EffectSequenceAnim()override;
    void Show(bool)override;
    std::array<float,3> Scale()const override;
    void SetScale(std::array<float,3>,bool=false)override;
    std::array<float,3> Position()const override;
    void SetPosition(std::array<float,3>,bool=false)override;
    std::array<float,3> Rotation()const override;
    void SetRotation(std::array<float,3>,bool=false)override;
    std::uint32_t TaskFacet(std::uint32_t,std::string_view)const override;
    void BindMessageParent(std::uint32_t owner);
    void QueueMessage(std::uint32_t id,std::uint32_t opaque,pal4::ISequenceAnimQueueRuntime&);
    std::array<std::uint8_t,4> Color()const override;
    void SetColor(std::array<std::uint8_t,4>)override;
    void SetColorMode(std::uint8_t)override;
    void Reset();void Advance(double);void SetTimedMode(bool);
    void SetSceneCamera(const RenderCamera&);void SetParentTransform(const std::array<float,16>&);
    bool Visible()const;double Duration()const;
    const Scene& Mesh()const;const std::array<float,16>& Transform()const;
    EffectRenderState RenderState()const;std::vector<DrawAppearance> Appearance()const;
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
