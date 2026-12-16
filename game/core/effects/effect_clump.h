#pragma once
#include <stdexcept>
#include "core/effects/effect_billboard.h"
#include "core/characters/actor.h"
#include "core/scene/clump_object_queue.h"
namespace pal4::portable {
class MissingClumpModel final : public std::runtime_error {
public:
    explicit MissingClumpModel(const std::string& member)
        : std::runtime_error("original ClumpObject model missing: " + member) {}
};
class EffectClump final:public EffectVisualTarget,public EffectPositionTarget,public EffectRotationTarget {
public:
    EffectClump(const BinaryXmlNode&,EffectTextures&,EffectObjectCounts&);
    ~EffectClump()override;
    void Show(bool)override;
    std::array<float,3> Scale()const override;void SetScale(std::array<float,3>,bool=false)override;
    std::array<float,3> Rotation()const override;void SetRotation(std::array<float,3>,bool=false)override;
    std::array<float,3> Position()const override;void SetPosition(std::array<float,3>,bool=false)override;
    void ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion);
    std::uint32_t TaskFacet(std::uint32_t,std::string_view)const override;
    void QueueMessage(std::uint32_t id,std::uint32_t opaque,IEffectSystemObjectFQueueRuntime&);
    std::array<std::uint8_t,4> Color()const override;void SetColor(std::array<std::uint8_t,4>)override;
    void SetColorMode(std::uint8_t)override;
    void SetFaceTarget(const std::array<float,3>&)override;
    void SetFaceRotation(const std::array<float,3>&)override;
    void ActivateFace()override;
    void SetShadowCopy();
    void SetTimedMode(bool);void Reset();void Advance(double);
    void SetParentTransform(const std::array<float,16>&);
    void SetDetachedRootTransform(const std::array<float,16>&);
    bool Visible()const;double Duration()const;
    const Actor& Model()const;const std::vector<Matrix>& Frames()const;const std::array<float,16>& Transform()const;
    std::uint32_t MaterialColor()const;
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
