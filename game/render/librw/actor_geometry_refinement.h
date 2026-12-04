#pragma once

#include <functional>
#include <utility>

namespace rw { struct Geometry; }
namespace pal4::portable { struct ActorDffSource; }

namespace pal4::graphics {

// Preview hook used only while loading the specified original Clump. Return a
// new Geometry with one owned reference, or nullptr to retain the source.
// Keep native material slot identity/order and local Skin palette indices.
class ScopedActorGeometryRefinement {
public:
    using Callback = std::function<rw::Geometry*(rw::Geometry&)>;

    ScopedActorGeometryRefinement(const portable::ActorDffSource* source, Callback callback)
        : source_(source), callback_(std::move(callback)), previous_(current_) {
        current_ = this;
    }
    ~ScopedActorGeometryRefinement() { current_ = previous_; }
    ScopedActorGeometryRefinement(const ScopedActorGeometryRefinement&) = delete;
    ScopedActorGeometryRefinement& operator=(const ScopedActorGeometryRefinement&) = delete;

    static const Callback* For(const portable::ActorDffSource* source) {
        return current_ && source && current_->source_ == source && current_->callback_
            ? &current_->callback_ : nullptr;
    }

private:
    const portable::ActorDffSource* source_;
    Callback callback_;
    const ScopedActorGeometryRefinement* previous_;
    inline static thread_local const ScopedActorGeometryRefinement* current_{};
};

} // namespace pal4::graphics
