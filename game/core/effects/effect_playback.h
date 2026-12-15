#pragma once
#include "core/effects/effect_dialog.h"
#include "core/effects/effect_system_object_f_queue.h"
#include <functional>
namespace pal4::portable {
// 每个场景/特效组的所有者；句柄值不含宿主指针。
class EffectPlayback {
public:
    using PlanLoader=std::function<EffectPlan(std::string_view)>;
    using Handle=pal4::EffectSystemHandleWords;
    EffectPlayback(PlanLoader,EffectTextures&,ParticleRandom&,ParticleCounts&,EffectObjectCounts&,pal4::INativeEffectSound* audio=nullptr,EffectRangeRandom* ranges=nullptr,IEffectCameraObjectHostFactory* camera_hosts=nullptr,EffectTaskClock task_clock={});
    ~EffectPlayback();
    EffectPlayback(const EffectPlayback&)=delete;
    EffectPlayback& operator=(const EffectPlayback&)=delete;
    // Bind once, before creating any Dialog; the factory must outlive playback.
    void BindCameraHosts(IEffectCameraObjectHostFactory&);
    // Original pool/file-open failure returns {-1,0}; malformed data and
    // unsupported runtime classes remain errors. Check Contains before use.
    Handle Create(std::string_view name,std::int32_t repeats,bool distance_clip);
    // IDA 630990: BeginWaiting precedes active insertion/ID and notification.
    Handle CreateWaiting(std::string_view name,std::int32_t repeats,bool distance_clip);
    // Position is assigned before task Start/registration, as in original630990.
    Handle CreateAt(std::string_view name,Point3 position,std::int32_t repeats,bool distance_clip=false);
    Handle CreateUnpausedAt(std::string_view name,Point3 position,std::int32_t repeats,bool distance_clip=false);
    // Explicit original Arena/group slot+12 receiver (556AD0). Combat requires
    // its own message consumer; it must not inherit this owner implicitly.
    void BindArenaMessages();
    // Bound for the live Combat owner; other owners keep their original no-op slot.
    void BindScaleReceiver(const void* owner, std::function<void(std::int32_t,float)>);
    void UnbindScaleReceiver(const void* owner) noexcept;
    using MessageListener=std::function<void(Handle,std::string_view)>;
    void BindMessageListener(const void* owner,MessageListener);
    void UnbindMessageListener(const void* owner) noexcept;
    // Each owner may subscribe once. Callbacks run synchronously in binding
    // order while the effect remains active. Unbinding takes effect immediately;
    // subscriptions added during dispatch begin with the next notification.
    // Listeners must not erase that effect or clear/advance the group.
    using FinishListener=std::function<void(Handle,std::int32_t)>;
    void BindFinishListener(const void* owner,FinishListener);
    void UnbindFinishListener(const void* owner) noexcept;
    // Empty means the referenced retail object/task classes are implemented.
    // Malformed/missing CPK resources still throw rather than being hidden.
    std::string SupportIssue(std::string_view name) const;
    bool Contains(Handle) const;
    // Name of an active/pending effect; empty for a stale handle.
    [[nodiscard]] std::string_view Name(Handle) const;
    [[nodiscard]] std::uint32_t GroupToken() const noexcept;
    void Attach(Handle,const EffectMatrix& parent);
    void SetTransform(Handle,Point3 position,Point3 rotation,Point3 scale);
    // Original EffectHandle position update preserves rotation, scale and parent.
    void SetPosition(Handle,Point3 position);
    void SetScale(Handle,Point3 scale);
    // Cleared on stop/release/cache. Reader owns or weakly guards its source.
    void SetPositionFollower(Handle,std::function<Point3()> reader);
    // Reader must retain its actor for as long as the effect can consume it.
    // It is released when the effect returns to cache or is destroyed.
    void SetLiveTarget(Handle,std::string_view,EffectDialog::LiveTargetReader);
    void SetRotation(Handle,Point3 rotation,bool additive=false);
    void SetAttachedCast(Handle,std::uint32_t task);
    [[nodiscard]] std::uint32_t AttachedCast(Handle) const;
    bool BeginWaiting(Handle);
    void Stop(Handle&);
    void Release(Handle&,bool force=true);
    void Advance(float elapsed);
    void SetSceneCamera(const RenderCamera&);
    void Clear();
    const EffectDialog* Dialog(Handle) const;
    void Visit(const std::function<void(std::uint32_t,const EffectDialog&)>&) const;
    std::size_t ActiveCount() const;
    std::size_t ActiveCount(std::string_view name) const;
    std::size_t PendingCount() const;
    std::size_t CachedCount() const;
    void WriteReport(std::ostream&,bool include_particles=true) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
