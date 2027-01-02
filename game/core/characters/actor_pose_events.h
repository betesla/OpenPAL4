#pragma once
#include "core/characters/actor.h"
#include <functional>
#include <memory>
namespace pal4::portable {
// A worker sees only the private interpolator snapshot. The scene retains
// the immutable animation keys until the batch joins. Each job owns separate
// scratch and may be consumed as soon as its Compute() has returned.
struct ActorTimeJob {
    virtual ~ActorTimeJob()=default;
    virtual void Compute()=0;
    bool applied{}; // written by the owner only after a validated commit
};
struct ActorTimeSnapshot {
    std::shared_ptr<ActorTimeJob> job;
    std::shared_ptr<const void> keys;
};
struct ActorTimeSource {
    virtual ActorTimeSnapshot Snapshot(float delta)=0;
protected:
    ~ActorTimeSource()=default;
};
enum class ActorPoseOperation { select, set_time, add_time, blend, update_matrices };
enum class ActorPoseInterpolator { target, from, to };
struct ActorPoseEvent {
    ActorPoseOperation operation;
    ActorPoseInterpolator interpolator{ActorPoseInterpolator::target};
    // Borrowed only for this synchronous call. Consumers retain original_bytes,
    // not this clip pointer, when loading native animation resources.
    const AnimationClip* clip{};
    float value{};
    const ActorTimeJob* prepared{}; // completed add_time candidate, not a command
    // Optional, synchronous update_matrices output storage. A consumer may
    // move it into the result but must overwrite every frame. Never aliases
    // the playback's last validated pose, even during a failed callback.
    std::vector<Matrix>* frameStorage{};
};
struct ActorPoseResult {
    std::vector<Matrix> frames;
    // Public animation-library calls can round an absolute requested time via
    // a delta. The game reads back this actual clock, as its original adapter did.
    std::optional<float> time;
    // Optional owner-thread service borrowed for this consumer's lifetime.
    ActorTimeSource* timeSource{};
};
// Only update_matrices returns a complete clump-local skin pose. Other events
// must not update Frame matrices. Selection and elapsed inputs belong to game.
using ActorPoseConsumer=std::function<ActorPoseResult(const ActorPoseEvent&)>;
}
