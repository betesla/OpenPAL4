#pragma once
#include "core/characters/actor_runtime_state.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pal4::portable {
// World-association checkpoint, not a whole scene/device checkpoint. Caller
// supplies a complete ordered handle list; actor indices below refer to that
// list, never to backend slots, addresses or old native handles.
struct SceneWorldRuntimeState {
    struct Actor {
        ActorRuntimeState resource;
        std::uint64_t synchronized_revision{};
        bool associated{};
        std::vector<std::array<std::uint32_t,4>> cached_spheres;
        bool operator==(const Actor&)const=default;
    };
    struct Member {
        bool actor{};
        std::size_t resource{},atomic{};
        bool operator==(const Member&)const=default;
    };
    struct DirtyRoot {
        std::size_t actor{};
        bool render_root{};
        bool operator==(const DirtyRoot&)const=default;
    };
    std::uint32_t version{1};
    bool back_to_front{};
    // Exact BSP partition inputs used by membership/traversal, and original
    // environment streams. Asset loading remains the scene owner's job.
    std::vector<std::uint32_t> world_layout;
    std::vector<std::vector<std::uint8_t>> environment_dff;
    std::vector<std::vector<std::array<std::uint32_t,4>>> static_spheres;
    std::vector<Actor> actors;
    std::vector<std::vector<Member>> members;
    // Relative order of both roots of all bound actors. Environment, camera,
    // player outside this world and other scene resources need a scene layer.
    std::vector<DirtyRoot> actor_dirty_roots;
    bool operator==(const SceneWorldRuntimeState&)const=default;
};
}
