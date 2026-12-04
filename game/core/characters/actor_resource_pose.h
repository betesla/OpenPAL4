#pragma once
#include "core/characters/actor_renderer.h"
namespace pal4::portable {
struct ActorSecondaryRootServices {
    std::function<void(const ActorMatrixState&)> set_transform;
    std::function<void()> update_objects;
};
// Acquires the actual secondary resource's one exclusive root producer.
// Returned services retain that resource and share this producer lease.
ActorSecondaryRootServices MakeActorSecondaryRootServices(std::shared_ptr<ActorRenderer>);
// Borrows a constructed canonical92-word resource prefix and the one existing
// root producer. Main GPU and canonical state must identify the same resource.
// Initialize before the first animation selection, after main Clump creation.
class ActorResourcePose {
public:
    ActorResourcePose(std::span<std::uint32_t>,std::shared_ptr<ActorRenderer>,ActorRootConsumer,
                      ActorSecondaryRootServices={});
    ~ActorResourcePose();
    ActorResourcePose(const ActorResourcePose&)=delete;
    ActorResourcePose& operator=(const ActorResourcePose&)=delete;
    void Initialize();
    // Adopt only after the creating owner verified an exact native checkpoint.
    // Does not replay root events, recalculate bounds or select animation.
    void AdoptRestored();
    // Explicit coordinated path: the creating SceneObjectResource must verify
    // the restored binding and install its actual secondary root services.
    void AdoptRestoredWithSecondary();
    void Position(std::array<float,3>,bool relative=false);
    void Rotation(std::array<float,3>,bool relative=false);
    void Scale(std::array<float,3>,bool relative=false);
    void ResetTransform();
    bool Failed()const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
