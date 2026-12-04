#pragma once
#include <array>
#include <cstdint>
#include <memory>
namespace pal4::portable {
// One canonical resource prefix. A persistent logical actor and its graphics
// owner may retain the same allocation; neither keeps a copied manager image.
using ActorResourceStorage=std::array<std::uint32_t,92>;
class SceneObjectResource;
struct PlayerResourceBinding {
    std::shared_ptr<ActorResourceStorage> words;
    std::shared_ptr<SceneObjectResource> owner;
};
}
