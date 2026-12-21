#pragma once
#include "core/scene/world.h"
#include "core/objects/object_collision.h"
#include "core/scene/scene.h"
#include <functional>
#include <string_view>
#include <span>
namespace pal4::portable {
// Reads static collision atomics from an original RenderWare clump in memory.
std::vector<CollisionTriangle> ReadDffCollision(std::span<const std::uint8_t> data);
ObjectCollisionGeometry ReadDffEventCollision(std::span<const std::uint8_t> data);
// GOB movement uses loaded target0; interpolation is not implemented here.
enum class ObjectMorphPolicy { single_target, base_target };
// Full local query metadata is retained only by consumers that request it.
ObjectCollisionGeometry ReadDffObjectCollision(std::span<const std::uint8_t> data,bool retain_query_source=false,
    ObjectMorphPolicy morph=ObjectMorphPolicy::single_target);
Scene ReadDffEnvironment(std::span<const std::uint8_t> data,
                         const std::function<Texture(std::string_view)>& texture,
                         bool preserve_atomic_draws=false,
                         bool retain_native_source=false,
                         bool queue_original_alpha=true,
                         std::string_view original_member={});
}
