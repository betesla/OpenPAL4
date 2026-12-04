#pragma once
#include "core/characters/actor_runtime_state.h"
#include "core/effects/render_device.h"
#include "core/effects/render_fog.h"

namespace pal4::portable {
// Numeric CPU caches only. No camera callbacks, linked-list pointers, rasters,
// device handles or pixels. Invalid never-initialized cache bands stay absent.
struct RenderCameraNumericState {
    struct Cache {
        ActorMatrixState view;
        std::array<std::array<std::uint32_t,4>,6> planes{};
        std::array<std::array<std::uint8_t,3>,6> closest{};
        std::array<std::array<std::uint32_t,3>,8> corners{};
        std::array<std::uint32_t,6> bounds{};
        bool operator==(const Cache&)const=default;
    };
    ActorFrameState frame;
    std::array<std::uint32_t,2> view_window{},view_offset{};
    // Library create/clone do not produce these depth-mapping coefficients.
    std::optional<std::array<std::uint32_t,2>> z_scale_shift;
    std::array<std::uint32_t,3> near_far_fog{};
    std::uint32_t projection{};
    std::uint8_t flags{},private_flags{};
    std::optional<Cache> cache;
    std::optional<std::array<std::uint32_t,32>> device_matrices;
    bool operator==(const RenderCameraNumericState&)const=default;
};
// Main-device composition is separate from an owned auxiliary camera's
// numeric state. Neither checkpoint retains native pointers or rasters.
struct RenderCameraRuntimeState : RenderCameraNumericState {
    RenderCamera pose;
    std::optional<std::array<std::uint32_t,4>> ambient;
    RenderFogRuntimeState fog;
    bool d3d9_sample_centers{};
    bool current_camera{},current_world{};
    int width{},height{};
    bool operator==(const RenderCameraRuntimeState&)const=default;
};
struct RenderSceneFrameState {
    std::vector<std::uint8_t> original_dff;
    std::vector<std::uint32_t> world_layout;
    std::vector<std::int32_t> parents;
    std::vector<ActorFrameState> frames;
    std::vector<std::size_t> atomic_frames;
    std::vector<ActorAtomicState> atomics;
    bool operator==(const RenderSceneFrameState&)const=default;
};
// Resource indices follow the caller's complete semantic order, never backend
// storage slots or addresses. Actor animation/world state is restored first.
struct RenderFrameRuntimeState {
    enum class Kind { camera,scene,actor,shadow };
    struct Shadow {
        // Actual actor original/render roots, then primary/auxiliary camera
        // roots when active. The light is a non-root child of render root.
        std::vector<ActorFrameState> roots;
        ActorFrameState light;
        bool operator==(const Shadow&)const=default;
    };
    struct Root {
        Kind kind{};
        std::size_t resource{},frame{};
        bool operator==(const Root&)const=default;
    };
    std::uint32_t version{1};
    RenderCameraRuntimeState camera;
    std::vector<RenderSceneFrameState> scenes;
    std::vector<std::array<ActorFrameState,2>> actor_roots;
    std::vector<Shadow> shadows;
    std::vector<Root> dirty_order;
    bool operator==(const RenderFrameRuntimeState&)const=default;
};
}
