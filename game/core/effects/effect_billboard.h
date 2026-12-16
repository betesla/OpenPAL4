#pragma once
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_render_state.h"
#include "core/effects/render_device.h"
namespace pal4::portable {
// Owns the original BillBordObject state and its visual plane. Scene camera is
// borrowed as numbers at the original frame callback, never from a GL context.
class EffectBillboard final:public EffectVisualTarget,public EffectPositionTarget {
public:
    EffectBillboard(const BinaryXmlNode&,EffectTextures&,EffectObjectCounts&);
    EffectBillboard(std::shared_ptr<const EffectTexture>,EffectTextures&,EffectObjectCounts&,
                    const std::array<std::uint32_t,3>& source,std::array<float,2> size,
                    bool geometry_mode,std::uint8_t axis,std::uint32_t center,bool strip=false);
    EffectBillboard(std::shared_ptr<const EffectTexture>,EffectTextures&,EffectObjectCounts&,
                    std::array<float,2> size,bool blend,bool axis,bool center,bool strip=false);
    ~EffectBillboard() override;
    EffectBillboard(const EffectBillboard&)=delete;
    EffectBillboard& operator=(const EffectBillboard&)=delete;
    const Scene& Mesh()const;
    const std::array<float,16>& Transform()const;
    std::array<float,16> DrawTransform(const RenderCamera&)const;
    std::array<float,16> RootTransform()const;
    void SetDetachedRootTransform(const std::array<float,16>&);
    EffectRenderState RenderState()const;
    std::vector<DrawAppearance> Appearance()const;
    bool Visible()const;
    bool RenderLast()const;
    double Duration()const;
    void SetSceneCamera(const RenderCamera&);
    void SetParentTransform(const std::array<float,16>&);
    void Show(bool)override;
    void Reset();
    std::array<float,3> Scale()const override;
    void SetScale(std::array<float,3>,bool additive=false)override;
    void SetRotation(std::array<float,3>,bool additive=false);
    std::array<float,3> Rotation()const;
    void SetPosition(std::array<float,3>,bool additive=false)override;
    std::array<float,3> Position()const override;
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override;
    void BindMessageParent(std::uint32_t owner);
    std::uint32_t QueueMessage(std::uint32_t id,std::uint32_t opaque,pal4::IEffectSystemObjectFQueueRuntime&);
    void SetColor(std::array<std::uint8_t,4>)override;
    std::array<std::uint8_t,4> Color()const override;
    void SetColorMode(std::uint8_t)override;
    void SetTimedMode(bool);
    void Advance(double);
    void WriteReport(std::ostream&)const;
    void SetCollectionEnabled(std::uint8_t);
    void InitializeCollectionTransform(const std::array<std::uint32_t,4>& position_and_rotation);
    void SetCollectionColor(const std::array<std::uint8_t,4>&);
    [[nodiscard]] std::array<std::uint8_t,4> CollectionColor()const;
    void UpdateCollection(const std::array<std::uint32_t,3>& origin,
                          const std::array<std::uint32_t,4>& position_and_rotation,
                          const std::array<std::uint32_t,2>& scale,
                          std::uint32_t time_low,std::uint32_t time_high);
    std::uint32_t VisualWord(std::uint32_t offset)const;
    void SetVisualWord(std::uint32_t offset,std::uint32_t);
    void InitializeVisualTransform();
    void UpdateVisual(double elapsed);
    void SetVisualUV(const std::array<std::uint32_t,4>&);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
