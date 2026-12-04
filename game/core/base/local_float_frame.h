#pragma once
#include "core/characters/actor_root_events.h"
#include "core/compat/rw_math_compat.h"
#include <memory>
#include <optional>

namespace pal4::portable {
class ObjectMemory;
struct LocalFloatActorBinding {
    std::uint32_t actor{},clump{},frame{};
    ActorRootConsumer root;
    std::function<rw_math::RotationQueryResult()> query_rotation;
    // Actual game owner endpoints; translation/rotation must use its shared
    // GameResourceManager transform and bounds policy, not matrix-only shims.
    std::function<void(std::array<float,3>)> translate,position,rotation;
};
struct LocalFloatFrameServices {
    std::function<void(float)> update_machine;
    std::function<std::uint32_t()> actor_control;
    std::function<LocalFloatActorBinding(std::uint32_t)> actor;
    std::function<void(std::uint32_t,std::uint32_t)> update_grid;
    std::function<std::uint32_t()> update_floor;
    std::function<std::optional<std::uint32_t>(std::uint32_t)> read_actor_word{};
};
// Borrows the real platform/Machine image in a shared logical address domain.
// Owns no tasks, actor or graphics. A failed frame poisons the adapter rather
// than replaying a partly executed Machine/game update.
class LocalFloatFrame final {
public:
    LocalFloatFrame(ObjectMemory&,std::uint32_t object,LocalFloatFrameServices);
    ~LocalFloatFrame();
    LocalFloatFrame(const LocalFloatFrame&)=delete;
    LocalFloatFrame& operator=(const LocalFloatFrame&)=delete;
    std::uint32_t Advance(float seconds);
    std::array<float,3> Translation()const;
    float Rotation()const;
    bool Failed()const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
