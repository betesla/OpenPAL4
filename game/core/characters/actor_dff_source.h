#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace pal4::portable {
struct ActorDffTexture {std::string name;std::uint32_t texture{};std::string mask;};
// Original CPK member retained in memory. Texture indices refer to Actor::mesh;
// hierarchy entries map original Skin indices to the shared sampled frame space.
// Copies of an actor share these immutable bytes, never a platform resource.
struct ActorDffSource {
    std::vector<std::uint8_t> bytes;
    std::vector<std::uint32_t> hierarchy;
    std::vector<ActorDffTexture> textures;
};
}
