#pragma once
namespace pal4::portable {
class ActorRenderer;class ShadowLight;class ShadowCamera;
// Synchronous read-only borrow of actual owned portable resources. Never
// native Frame/GL handles; invalidated by mask replacement or retirement.
struct ShadowFrameResources {
    const ActorRenderer* actor{};
    const ShadowLight* light{};
    const ShadowCamera* camera{};
};
}
