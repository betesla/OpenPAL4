#pragma once
#include "core/effects/effect_sequence.h"
#include "core/effects/effect_transform.h"
#include "core/scene/world.h"
namespace pal4::portable {
// 原Dialog生命周期；帧更新、primitive更新分别由上层EffectSystem调度。
// 本类不拥有GOB句柄、active/pending计时器或GPU对象。
class EffectDialog {
public:
    // A {0,group} camera context uses this real owner's RuntimeIdentity for a
    // distinct nested Dialog token; explicit playback slot identities stay intact.
    EffectDialog(EffectPlan,EffectTextures&,ParticleRandom&,ParticleCounts&,EffectObjectCounts&,pal4::INativeEffectSound* audio=nullptr,EffectRangeRandom* ranges=nullptr,IEffectCameraObjectHostFactory* camera_hosts=nullptr,IEffectCameraObjectHostFactory::DialogContext context={},EffectTaskClock task_clock={});
    ~EffectDialog();
    EffectDialog(const EffectDialog&)=delete;
    EffectDialog& operator=(const EffectDialog&)=delete;
    bool Prepare();
    bool BeginWaiting();
    void AdvanceTasks(float elapsed);
    void AdvanceObjects(double elapsed);
    void SetSceneCamera(const RenderCamera&);
    void Reset();
    void ReturnToCache();
    double Stop(bool detach_frame);
    void SetParentTransform(const EffectMatrix&);
    // Remove the actual Dialog root from its parent before restoring its LTM.
    void DetachParentFrame();
    void RestoreDetachedTransform(const EffectMatrix&);
    void SetTransform(Point3 position,Point3 rotation,Point3 scale);
    void SetPosition(Point3 position);
    void SetScale(Point3 scale);
    // Reader must retain its source or use a weak lifetime guard. Empty clears tracking.
    void SetPositionFollower(std::function<Point3()> reader);
    using LiveTargetReader=std::function<Point3()>;
    void SetLiveTarget(std::string_view name,LiveTargetReader);
    std::optional<Point3> ReadLiveTarget(std::string_view name) const;
    void SetRotation(Point3 rotation,bool additive=false);
    bool HasTasks() const;
    bool Prepared() const;
    bool Waiting() const;
    std::size_t QueuedObjects() const;
    bool Queued(std::size_t index)const;
    bool ShadowQueued(std::size_t object,std::size_t child)const;
    const EffectMatrix& WorldTransform() const;
    const EffectSequence& Sequence() const;
    // Bridge to shared EffectObject algorithms. Tokens are scoped to this
    // actual Dialog owner; they are never native addresses.
    std::uint32_t RuntimeWord(std::uint32_t byte_offset)const;
    std::uint8_t RuntimeByte(std::uint32_t byte_offset)const;
    void SetRuntimeWord(std::uint32_t byte_offset,std::uint32_t value);
    void SetRuntimeByte(std::uint32_t byte_offset,std::uint8_t value);
    std::uint64_t RuntimeIdentity()const;
    std::optional<std::uint32_t> RuntimeId()const;
    void SetRuntimeId(std::optional<std::uint32_t>);
    using MessageSender=std::function<void(std::uint32_t,std::int32_t,std::string_view)>;
    void BindMessageSender(MessageSender);
    // Original retail validator uses a 1200-unit default camera radius.
    bool RenderAllowed(std::size_t index,Point3 camera,float radius=1200.f) const;
    bool RenderAllowedTransform(const EffectMatrix&,Point3 camera,float radius=1200.f) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
