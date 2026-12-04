#pragma once
#include "core/characters/actor_runtime_state.h"
#include <functional>
#include <memory>
#include <span>
namespace rw {struct Atomic;}
namespace pal4::graphics {
// Actual game-plugin owner for one native Clump. Its Atomic view borrows the
// original loaded order; both dispatch and admission consume this same state.
// No native callback pointers survive in a portable graphics checkpoint.
class AtomicFrustumCallbacks final {
public:
    explicit AtomicFrustumCallbacks(std::span<rw::Atomic* const>);
    ~AtomicFrustumCallbacks();
    void SetEnabled(bool);
    bool HasWrapper()const;
    bool CollisionAllowed()const;
    void Dispatch(std::size_t,const std::function<portable::Matrix()>&,
                  const std::function<void()>& continuation);
    std::vector<portable::ActorFrustumCallbackState> Capture()const;
    void Validate(std::span<const portable::ActorFrustumCallbackState>)const;
    void Restore(std::span<const portable::ActorFrustumCallbackState>);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
