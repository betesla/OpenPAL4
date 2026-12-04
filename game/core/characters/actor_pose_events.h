#pragma once
#include "core/characters/actor.h"
#include <functional>
namespace pal4::portable {
enum class ActorPoseOperation { select, set_time, add_time, blend, update_matrices };
enum class ActorPoseInterpolator { target, from, to };
struct ActorPoseEvent {
    ActorPoseOperation operation;
    ActorPoseInterpolator interpolator{ActorPoseInterpolator::target};
    // Borrowed only for this synchronous call. Consumers retain original_bytes,
    // not this clip pointer, when loading native animation resources.
    const AnimationClip* clip{};
    float value{};
};
struct ActorPoseResult {
    std::vector<Matrix> frames;
    // Public animation-library calls can round an absolute requested time via
    // a delta. The game reads back this actual clock, as its original adapter did.
    std::optional<float> time;
};
// Only update_matrices returns a complete clump-local skin pose. Other events
// must not update Frame matrices. Selection and elapsed inputs belong to game.
using ActorPoseConsumer=std::function<ActorPoseResult(const ActorPoseEvent&)>;
}
