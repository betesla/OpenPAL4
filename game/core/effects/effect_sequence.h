#pragma once
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_strip.h"
#include "core/effects/effect_dynamic_strip.h"
#include "core/effects/effect_billboard.h"
#include "core/effects/portable_effect_camera_object.h"
#include "media/audio/effect_sound.h"
#include "core/effects/effect_range_random.h"
namespace pal4::portable {
class EffectNested;
class EffectDialog;
class EffectRumpShadow;
class EffectThunder;
// 原ObjectList引用及全部任务的所有者；不创建未引用模板。
class EffectSequence {
public:
    enum class ObjectCreation { Immediate, OnDialogActivation };
    EffectSequence(const EffectDocument&,EffectTextures&,ParticleRandom&,ParticleCounts&,EffectObjectCounts&,bool start_now=true,pal4::INativeEffectSound* audio=nullptr,EffectRangeRandom* ranges=nullptr,IEffectCameraObjectHostFactory* camera_hosts=nullptr,EffectTaskClock task_clock={});
    EffectSequence(EffectPlan,EffectTextures&,ParticleRandom&,ParticleCounts&,EffectObjectCounts&,bool start_now=true,pal4::INativeEffectSound* audio=nullptr,EffectRangeRandom* ranges=nullptr,IEffectCameraObjectHostFactory* camera_hosts=nullptr,IEffectCameraObjectHostFactory::DialogContext context={},EffectTaskClock task_clock={},ObjectCreation creation=ObjectCreation::Immediate);
    ~EffectSequence();
    EffectSequence(const EffectSequence&)=delete;
    EffectSequence& operator=(const EffectSequence&)=delete;
    void Advance(float elapsed);
    void Restart();
    void Stop();
    // Dialog分阶段接口：创建容器/准备对象与开始等待分别由原处理器调度。
    void BeginTasks(bool begin_waiting);
    void BeginWaiting();
    void AdvanceTasks(float elapsed);
    void AdvanceObjects(double elapsed);
    void AdvanceShadowChildren(double elapsed);
    void SetSceneCamera(const RenderCamera&);
    void AdvanceObject(std::size_t index,double elapsed);
    EffectDialog* AdvanceNestedTasks(std::size_t index,double elapsed);
    void EnsureObject(std::size_t index);
    void ReleaseObject(std::size_t index);
    bool HasObject(std::size_t index) const;
    bool IsDummy(std::size_t index) const;
    void ClearTasks();
    void DestroyTasks();
    bool HasTasks() const;
    bool ResetObject(std::size_t index);
    void PreRenderObject(std::size_t index);
    void SetObjectMode(std::size_t index,bool timed);
    void HideObject(std::size_t index);
    double ObjectDuration(std::size_t index) const;
    void SetObjectParentTransform(std::size_t index,const std::array<float,16>&);
    bool TasksFinished() const;
    // Time consumed by AdvanceTasks, not render time. Restart starts a new epoch.
    float TaskSeconds() const;
    unsigned TaskEpoch() const;
    std::size_t ObjectCount() const;
    std::string_view ObjectName(std::size_t index) const;
    const EffectParticle* Particle(std::size_t index) const;
    const EffectCylinder* Cylinder(std::size_t index) const;
    const EffectThunder* Thunder(std::size_t index) const;
    const EffectStrip* Strip(std::size_t index)const;
    const EffectDynamicStrip* DynamicStrip(std::size_t index)const;
    const EffectCameraObject* Camera(std::size_t index)const;
    const EffectBillboard* Billboard(std::size_t index)const;
    const class EffectSequenceAnim* SequenceAnim(std::size_t index)const;
    const class EffectClump* Clump(std::size_t index)const;
    const EffectSound* Sound(std::size_t index)const;
    const EffectNested* Nested(std::size_t index)const;
    const EffectRumpShadow* Shadow(std::size_t index)const;
    std::size_t ShadowCount(std::size_t index)const;
    const EffectRumpShadow* ShadowAt(std::size_t index,std::size_t pool)const;
    void BindShadowQueue(std::function<void(std::size_t,std::size_t,bool)>);
    void BindDialogLocalTransform(std::function<std::array<float,16>()>);
    void BindParentBytes(std::function<std::uint8_t(std::uint32_t)>);
    void BindParentQueue(std::function<void(std::size_t,bool)>);
    void BindLiveTargetReader(IEffectCameraObjectHost::LiveTargetReader);
    void BindStoredTargetReader(IEffectCameraObjectHost::LiveTargetReader);
    void BindMessages(std::function<std::int32_t(std::uint32_t,std::string_view,std::int32_t)>,
                      std::function<void(std::uint32_t,std::int32_t,std::string_view)>);
    const std::array<float,16>& ObjectTransform(std::size_t index)const;
    void WriteReport(std::ostream&,bool include_particles=true) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
