#pragma once
#include "core/effects/effect_texture.h"
#include "core/effects/effect_tasks.h"
#include "core/effects/particle_random.h"
#include <span>
#include "core/effects/particle_instance.h"
namespace pal4::portable {
class EffectBillboard;
struct RenderCamera;
struct ParticleVertexData {
    std::array<float,3> position{};
    std::array<std::uint8_t,4> color{};
    std::array<float,2> size{};
    std::array<float,4> uv{};
    float rotation{};
};
class EffectParticle;
std::vector<ParticleInstance> BuildParticleInstances(const EffectParticle&,const std::array<float,16>&);
struct ParticleCounts {unsigned instances{},created{};};
// 原PTank粒子配置/发射/模拟/流输出；平台绘制器消费公开快照。
class EffectParticle final:public EffectVisualTarget,public EffectPositionTarget {
public:
    EffectParticle(const BinaryXmlNode&,EffectTextures&,ParticleRandom&,ParticleCounts&);
    EffectParticle(const BinaryXmlNode&,EffectTextures&,ParticleRandom&,ParticleCounts&,
                   std::span<const std::array<float,3>> rigid_emitter_vertices,
                   const std::array<float,16>& emitter_world);
    ~EffectParticle() override;
    EffectParticle(const EffectParticle&)=delete;
    EffectParticle& operator=(const EffectParticle&)=delete;
    void Advance(double elapsed,bool skip_emission=false);
    void SetEmission(bool enabled);
    void Show(bool visible) override;
    bool Visible() const;
    void Reset();
    void PreRender();
    void SetTimedMode(bool enabled);
    std::array<float,3> Scale() const override;
    void SetScale(std::array<float,3>,bool additive=false) override;
    std::array<float,3> Rotation()const;
    void SetRotation(std::array<float,3>,bool relative=false);
    std::array<float,3> Position()const override;
    void SetPosition(std::array<float,3>,bool relative=false)override;
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override;
    void ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion);
    std::uint32_t RotationTaskFacet(std::uint32_t owner,std::string_view task)const;
    std::array<std::uint8_t,4> Color() const override;
    void SetColor(std::array<std::uint8_t,4>) override;
    void SetColorMode(std::uint8_t mode) override;
    bool HasEmissionFacet() const override{return true;}
    void StopEmission() override;
    void SetEmissionTime(float seconds,bool increase) override;
    std::vector<ParticleVertexData> Snapshot() const;
    // Borrowed until the next SnapshotView call or destruction; use only on
    // the particle's owning thread and never retain across simulation frames.
    std::span<const ParticleVertexData> SnapshotView() const;
    bool IsCollection()const;
    std::vector<const EffectBillboard*> CollectionVisuals()const;
    const EffectBillboard& CollectionTemplate()const;
    const EffectTexture& Texture() const;
    const std::array<float,16>& Transform() const;
    bool RenderBeforeClump() const;
    unsigned SourceBlend() const;
    unsigned DestinationBlend() const;
    unsigned Capacity() const;
    double Duration() const;
    void SetParentTransform(const std::array<float,16>&);
    void SetSceneCamera(const RenderCamera&);
    void WriteReport(std::ostream&,bool include_particles=true) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
Scene CreateParticleScene(const EffectParticle&);
void UpdateParticleScene(Scene&,const EffectParticle&,const std::array<float,16>& view_projection);
}
