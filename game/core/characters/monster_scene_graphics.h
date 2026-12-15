#pragma once
#include "core/effects/atomic_distance.h"
#include "core/effects/render_backend.h"
#include "core/scene/scene_monster_instances.h"
#include <memory>

namespace pal4::portable {
// Prepared while original instance resources load, before any animation Select.
// No gameplay clock lives here. Adopt exactly once into the matching graphics
// owner; every instance retains a distinct native resource even for one model.
class MonsterRenderResources final {
public:
    explicit MonsterRenderResources(RenderBackend&);
    ~MonsterRenderResources();
    MonsterRenderResources(const MonsterRenderResources&)=delete;
    MonsterRenderResources& operator=(const MonsterRenderResources&)=delete;
    ActorPoseConsumer CreateAnimationConsumer(SceneMonsterHandle,const Actor&);
    ActorRootConsumer CreateRootConsumer(SceneMonsterHandle,const Actor&);
private:
    friend class MonsterSceneGraphics;
    std::vector<std::unique_ptr<ActorRenderer>> Take(SceneMonsterInstances&,RenderBackend&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
class MonsterGraphicsRuntimeState {
public:MonsterGraphicsRuntimeState()=default;
private:friend class MonsterSceneGraphics;friend class MonsterGraphicsResume;struct Data;std::shared_ptr<const Data> data_;
};
// Borrowed instance and distance owners must outlive this object. The scene's
// original render dispatcher decides which handles to draw; no activity or
// animation policy belongs here. Draw never advances a playback clock.
class MonsterSceneGraphics final {
public:
    MonsterSceneGraphics(SceneMonsterInstances&,DistanceOptimization&);
    ~MonsterSceneGraphics();
    MonsterSceneGraphics(const MonsterSceneGraphics&)=delete;
    MonsterSceneGraphics& operator=(const MonsterSceneGraphics&)=delete;
    void Upload();
    // The factory is borrowed only during upload. GPU resources retain their
    // device lease. CPU-only producers may use this legacy upload boundary;
    // native producers must adopt their originally prepared resources below.
    // Failure preserves the currently published graphics and distance owner.
    void Upload(RenderBackend&);
    void Upload(RenderBackend&,MonsterRenderResources& prepared);
    MonsterGraphicsRuntimeState CaptureRuntimeState()const;
    void RestoreRuntimeState(const MonsterGraphicsRuntimeState&,RenderBackend&);
    std::unique_ptr<MonsterGraphicsResume> PrepareRuntimeState(const MonsterGraphicsRuntimeState&,RenderBackend&);
    std::vector<ActorRenderer*> Renderers()const;
    // Keep actual instances, registration, distance/material history and CPU
    // draw caches. Only the current device resources retire.
    void RetireGraphics();
    // The caller supplies its actual frame queue, shared with other characters.
    // Delayed Atomic classification and command ownership remain in the backend.
    // Native distance callbacks read the backend's actual camera/source Frame;
    // numeric camera/projection arguments remain for the explicit legacy path.
    std::uint32_t Draw(SceneMonsterHandle,const Matrix& view_projection,std::array<float,3> camera,
                       const ActorRenderOptions& options={});
    // Borrowed by collision; release collision before this graphics owner.
    AtomicDistanceInstance& Distance(SceneMonsterHandle);
    bool Registered(SceneMonsterHandle) const;
    void SetMaterialColor(SceneMonsterHandle,std::uint32_t);
    // Restore scene draw dispatch for an existing renderer. This does not
    // insert an Atomic or Clump into an RpWorld.
    void Register(SceneMonsterHandle);
    void Unregister(SceneMonsterHandle);
    // Release with the original context current. After actual context loss,
    // the platform must notify its backend before calling Abandon.
    // Both retain CPU instances and distance/material state. Native animation
    // producers detach/freeze; use Capture/Retire/Restore for a resumable handoff,
    // never a fresh Upload that would lose interpolator history.
    void Release();
    void Abandon();
    bool Uploaded() const noexcept;
    bool UsesInstances(const SceneMonsterInstances&) const noexcept;
    // Real device retained by a nonempty set of uploaded GPU instances.
    RenderDevice& Device();
private:
    friend class MonsterGraphicsResume;
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
