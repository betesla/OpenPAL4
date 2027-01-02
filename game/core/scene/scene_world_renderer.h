#pragma once
#include "core/scene/scene_renderer.h"
#include "core/characters/actor_renderer.h"
#include "core/scene/scene_world_runtime_state.h"
#include "core/effects/shadow_projection.h"
#include <functional>

namespace pal4::portable {
enum class WorldRenderOrder { front_to_back, back_to_front };
struct SceneWorldLayer {
    std::span<const DrawAppearance> appearance;
    SceneRenderOptions options;
};
// Opaque entry identity, independent of caller pointers and recyclable storage.
struct SceneWorldActorHandle {
    std::uint64_t value{};
    bool operator==(const SceneWorldActorHandle&)const=default;
};
struct SceneWorldActor {
    SceneWorldActorHandle handle;
    bool visible{true};
    std::span<const DrawAppearance> appearance;
    ActorRenderOptions options;
};
struct SceneWorldAssociation {
    std::uint32_t sector{};
    bool actor{};
    std::size_t resource{},atomic{};
    std::array<float,4> sphere{};
    // Stable entry identity for dynamic resources; storage indices can be reused.
    SceneWorldActorHandle handle{};
    // Dynamic world actors use their game-owned identity in resource.
    bool dynamic_actor{};
};
// Static world/environment binding with explicit dynamic actor entry/leave.
// A scene replacement creates a new binding;
// in-flight/deferred draws retain the old resources until their queues retire.
// Layers are bound in game load order, not material or address order.
class SceneWorldRenderer {
public:
    virtual ~SceneWorldRenderer()=default;
    // Static world/environment binding precedes game-object entry. Append
    // actors when they enter that world; these are real resource owners.
    // Returns handles in input order. Membership is published at Synchronize,
    // matching the SDK's dirty-Frame boundary, not at each individual AddClump.
    // Detached/foreign handles are rejected.
    virtual std::vector<SceneWorldActorHandle> AttachActors(std::span<ActorRenderer* const>)=0;
    virtual void DetachActors(std::span<const SceneWorldActorHandle>)=0;
    virtual bool GraphicsAbandoned()const noexcept{return false;}
    // CPU membership retirement only, after the platform notified actual
    // context loss. Never synchronizes Frames or issues GPU work.
    virtual void AbandonActors(std::span<const SceneWorldActorHandle>){throw std::logic_error("world renderer: abandoned retirement unavailable");}
    // Call after changing bound actors and before any camera synchronizes dirty
    // Frames, including an auxiliary shadow-mask camera. Render also accepts
    // actor updates made inside its current frame.
    virtual void Synchronize()=0;
    // Synchronous original BSP BOX traversal for ground shadows. The visitor
    // is borrowed only for this call. Never queries environment/floor DFFs.
    // Backend implementations require the live device's active frame.
    virtual void QueryShadowGround(const ShadowProjectionBox&,const ShadowProjectionVisitor&)const {
        throw std::logic_error("world renderer: shadow BOX traversal unavailable");
    }
    virtual std::vector<SceneWorldAssociation> Associations()const=0;
    virtual SceneWorldActorHandle ActorHandle(const ActorRenderer&)const {
        throw std::logic_error("world renderer: actor handle query unavailable");
    }
    virtual SceneWorldRuntimeState CaptureRuntimeState(std::span<const SceneWorldActorHandle>)const {
        throw std::logic_error("world renderer: runtime checkpoint unavailable");
    }
    // Fresh destination only. The supplied actors must already have their
    // exact saved resource states and no spatial bindings. Returns fresh live
    // handles in input order; does not replay entry, transforms or synchronize.
    virtual std::vector<SceneWorldActorHandle> RestoreRuntimeState(const SceneWorldRuntimeState&,std::span<ActorRenderer* const>) {
        throw std::logic_error("world renderer: runtime restoration unavailable");
    }
    virtual void Render(std::span<const DrawAppearance> world_appearance,
                        const SceneRenderOptions& world_options,
                        std::span<const SceneWorldLayer> layers,
                        // Exactly one input per live handle, in any order.
                        std::span<const SceneWorldActor> actors={})=0;
    // Invoke the borrowed backdrop once, synchronously, before any blending.
    // A backend can first populate depth with strictly nearer opaque draws.
    virtual void RenderWithBackdrop(std::span<const DrawAppearance> appearance,
                            const SceneRenderOptions& options,std::span<const SceneWorldLayer> layers,
                            std::span<const SceneWorldActor> actors,const std::function<void()>& backdrop) {
        if(backdrop)backdrop();
        Render(appearance,options,layers,actors);
    }
};
}
