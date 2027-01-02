#pragma once
#include "core/objects/object_collision.h"
#include "core/scene/scene_collision.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// Borrows the live collision owner and original model collision geometry.
// Frames and model must be sampled from the same live instance on each sync.
class MonsterSceneRegistration final {
public:
    using Frames=std::function<std::vector<Matrix>()>;
    // Write the entire current pose into caller storage without retaining it.
    using FillFrames=std::function<void(std::vector<Matrix>&)>;
    using Model=std::function<Matrix()>;
    using Eligibility=std::function<bool(std::size_t)>;
    MonsterSceneRegistration(SceneCollision&,const ObjectCollisionGeometry&,
        std::uint32_t manager,Frames,Model,Eligibility,bool script_enter=false);
    MonsterSceneRegistration(SceneCollision&,const ObjectCollisionGeometry&,
        std::uint32_t manager,FillFrames,Model,Eligibility,bool script_enter=false);
    ~MonsterSceneRegistration();
    MonsterSceneRegistration(const MonsterSceneRegistration&)=delete;
    MonsterSceneRegistration& operator=(const MonsterSceneRegistration&)=delete;
    void Register();
    void Sync();
    void Unregister();
    bool Registered() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
