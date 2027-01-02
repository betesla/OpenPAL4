#pragma once
#include "core/effects/effect_document.h"
#include "core/effects/effect_task_clock.h"
#include <functional>
#include <memory>
#include <stdexcept>
namespace pal4::portable {
// 借用实际对象的视觉接口；调度器不拥有对象、网格或GPU资源。
class EffectVisualTarget {
public:
    virtual ~EffectVisualTarget()=default;
    virtual void Show(bool visible)=0;
    virtual std::array<float,3> Scale() const=0;
    virtual void SetScale(std::array<float,3> scale,bool additive=false)=0;
    virtual std::array<std::uint8_t,4> Color() const=0;
    virtual void SetColor(std::array<std::uint8_t,4> color)=0;
    virtual void SetColorMode(std::uint8_t mode)=0;
    virtual bool HasEmissionFacet() const{return false;}
    virtual void StopEmission(){throw std::logic_error("effect emission facet is not bound");}
    virtual void SetEmissionTime(float,bool){throw std::logic_error("effect emission facet is not bound");}
};
class EffectSoundTarget {
public:
    virtual ~EffectSoundTarget()=default;
    virtual void PlaySound(bool once)=0;
    virtual void StopSound()=0;
};
class EffectPositionTarget {
public:
    virtual ~EffectPositionTarget()=default;
    virtual std::array<float,3> Position()const=0;
    virtual void SetPosition(std::array<float,3>,bool relative=false)=0;
    // Query the real class's shared task-slot resolver, including absent facets.
    virtual std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const=0;
    virtual void SetFaceTarget(const std::array<float,3>&){throw std::logic_error("effect face facet is not bound");}
    virtual void SetFaceRotation(const std::array<float,3>&){throw std::logic_error("effect face facet is not bound");}
    virtual void ActivateFace(){throw std::logic_error("effect face facet is not bound");}
    virtual std::uint8_t ControlEnabled()const{throw std::logic_error("effect control facet is not bound");}
    virtual void SetControlEnabled(std::uint8_t){throw std::logic_error("effect control facet is not bound");}
};
class EffectRotationTarget {
public:
    virtual ~EffectRotationTarget()=default;
    virtual std::array<float,3> Rotation()const=0;
    virtual void SetRotation(std::array<float,3>,bool relative=false)=0;
    virtual std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const=0;
};
enum class EffectNestedCapability : std::uint8_t { Playback=1u, Message=2u };
class EffectNestedTarget {
public:
    virtual ~EffectNestedTarget()=default;
    virtual std::uint8_t Capabilities()const noexcept=0;
    // Implement with the nested EffectObject's original task-slot resolver.
    virtual std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const=0;
    virtual void PlayEffect(std::uint32_t facet,std::uint8_t loop)=0;
    virtual float RemainingEffectTime(std::uint32_t facet)=0;
    virtual void StopEffect(std::uint32_t facet)=0;
    virtual void PauseEffect(std::uint32_t){throw std::logic_error("nested effect pause facet is not bound");}
    virtual std::int32_t ReadConfiguredId(std::uint32_t,std::string_view,std::int32_t){throw std::logic_error("nested effect message ID reader is not bound");}
    virtual void SendMessage(std::uint32_t,std::int32_t,std::string_view){throw std::logic_error("nested effect message consumer is not bound");}
};
class EffectCameraTaskTarget : public EffectPositionTarget, public EffectRotationTarget {
public:
    virtual std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task) const override=0;
    virtual void StartCamera()=0;
    virtual void StopCamera()=0;
    virtual void SetLockedLookAt(bool)=0;
    virtual bool HasSourceFrameParent() const=0;
    virtual void DetachSourceFrame()=0;
};
// Narrow owner boundary for the shared RevoluteTask. It resolves actual task
// facets and owns camera constraints/target lookup and revolute transforms.
class EffectRevolutionTarget {
public:
    virtual ~EffectRevolutionTarget()=default;
    virtual std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const=0;
    // IDA 0x6209A0 calls StartCameraTask facet slots +12/+16/+24. They
    // expose InheritCurrent(+44), LockLookAt(+47), then GetLookAtWorld.
    virtual bool CameraInheritsCurrent(std::uint32_t facet)=0;
    virtual bool CameraHasLockedLookAt(std::uint32_t facet)=0;
    virtual void ReadCameraTarget(std::uint32_t facet,std::array<float,3>& target)=0;
    virtual void ApplyRevolution(std::uint32_t facet,const std::array<float,3>& origin,
        const std::array<float,6>& motion)=0;
};
class EffectRumpShadow;
struct EffectTaskBinding {
    BinaryXmlNode configuration;
    EffectVisualTarget* target{};bool dummy{};EffectSoundTarget* sound{};
    EffectPositionTarget* position{};EffectRotationTarget* rotation{};EffectNestedTarget* nested{};
    EffectCameraTaskTarget* camera{};EffectRevolutionTarget* revolution{};EffectRumpShadow* shadow{};
    std::function<std::array<float,16>()> dialog_local;
    std::function<void(std::int32_t,float)> slow_motion;
    // Only an immutable sequence plan that outlives the tasks may lend a node.
    // Standalone tasks (including temporary XML arguments) keep owning theirs.
    const BinaryXmlNode* plan_node{};
    const BinaryXmlNode& Configuration()const noexcept{return plan_node?*plan_node:configuration;}
};
// Preserve the final diagnostic state, not the live targets, callbacks or XML.
// Formatting a full JSON report is deliberately not part of restarting a loop.
struct EffectTaskReport {
    struct Entry {
        std::string name;
        unsigned phase{},wait_mode{};
        float wait_time{},expect_time{},run_elapsed{},finish_latch{};
        bool live{};
    };
    bool finished{};
    float seconds{};
    unsigned frames{},started{},completed{},deleted{};
    std::vector<Entry> entries;
    void WriteReport(std::ostream&) const;
};
class EffectTasks {
public:
    // 复制配置；target和随机服务须覆盖调度器寿命。未提供随机服务时，随机任务明确失败。
    explicit EffectTasks(std::vector<EffectTaskBinding> bindings,std::function<int()> random15={},bool begin_waiting=true,
                         std::function<double(float,float)> range_random={},std::function<std::uint32_t()> tick_ms={});
    ~EffectTasks();
    EffectTasks(const EffectTasks&)=delete;
    EffectTasks& operator=(const EffectTasks&)=delete;
    void Advance(float elapsed);
    void Stop();
    void BeginWaiting();
    bool Finished() const;
    void CaptureReport(EffectTaskReport&) const;
    void WriteReport(std::ostream&) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
