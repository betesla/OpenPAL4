#pragma once
#include "core/characters/actor.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace pal4::portable {
// Context-independent, in-memory checkpoint. No engine, callback, Frame or GPU
// objects are retained. This is not a persistent save-game/file format.
struct ActorMatrixState {
    // right/up/at/position xyz, in that order. Native matrix padding is omitted.
    std::array<std::uint32_t,12> components{};
    std::uint32_t flags{};
    bool operator==(const ActorMatrixState&) const = default;
};
struct ActorFrameState {
    ActorMatrixState modelling,ltm;
    std::uint8_t flags{},private_flags{};
    bool operator==(const ActorFrameState&) const = default;
};
struct ActorInterpolationState {
    struct Frame {
        std::uint32_t key1{},key2{};
        std::array<std::uint32_t,7> quaternion_translation{};
        bool operator==(const Frame&) const = default;
    };
    std::vector<std::uint8_t> original_anm;
    std::uint32_t duration{},time{},next_key{};
    std::vector<Frame> frames;
    bool operator==(const ActorInterpolationState&) const = default;
};
struct ActorAtomicState {
    std::uint8_t flags{},private_flags{};
    std::array<std::uint32_t,4> local_sphere{},world_sphere{};
    bool operator==(const ActorAtomicState&) const = default;
};
struct ActorRenderNodeState {
    ActorFrameState frame;
    std::int32_t hierarchy_flags{};
    std::vector<ActorMatrixState> palette;
    bool operator==(const ActorRenderNodeState&) const = default;
};
// Portable identities for backend callback phases, never process addresses.
// 1 is the existing lower render chain (8450/8449); 2 is its8452 wrapper.
// Reset keeps saved_callback, as the original plugin does.
struct ActorFrustumCallbackState {
    std::uint32_t current_callback{1},saved_callback{},classification{},active{};
    bool operator==(const ActorFrustumCallbackState&)const=default;
};
struct ActorNativeState {
    std::vector<ActorFrameState> indexed_frames;
    ActorFrameState render_root;
    std::vector<ActorAtomicState> atomics;
    std::vector<ActorFrustumCallbackState> frustum_callbacks;
    std::vector<std::optional<ActorRenderNodeState>> render_nodes;
    bool has_hierarchy{},hierarchy_matrices_valid{};
    std::int32_t hierarchy_flags{};
    std::vector<ActorMatrixState> hierarchy_matrices;
    // Target / source-from / source-to. Empty slots have never been selected.
    std::array<std::optional<ActorInterpolationState>,3> interpolators;
    // Relative order of owned roots in the engine dirty list: original=0,
    // render=1. Global order/World associations belong to a scene checkpoint.
    std::vector<std::uint32_t> dirty_roots;
    bool operator==(const ActorNativeState&) const = default;
};
struct ActorRuntimeState {
    std::uint32_t version{1};
    std::vector<std::uint8_t> original_dff;
    std::vector<std::uint32_t> hierarchy_frames,geometry_flags;
    std::vector<Matrix> sampled_frames;
    ActorMatrixState instance;
    bool original_pose{};
    std::uint64_t spatial_revision{};
    ActorNativeState native;
    bool operator==(const ActorRuntimeState&) const = default;
};
}
