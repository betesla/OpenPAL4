#pragma once
#include <string>

namespace pal4::rmlui {
// Draw overlays submit meshes directly, bypassing the RML <img> instancer.
// Share its atlas index and leave all game-space metrics in the original UI.
struct PreparedSprite {
    std::string texture;
    int x{},y{},width{},height{};
};
struct PreparedSpriteSource {
    virtual ~PreparedSpriteSource()=default;
    virtual PreparedSprite ResolveSprite(const std::string& member)const=0;
};
}
