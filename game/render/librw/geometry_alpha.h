#pragma once
#include <functional>
namespace rw {struct Geometry;struct Texture;}
namespace pal4::portable {struct Texture;}
namespace pal4::graphics {
bool TextureHasOriginalAlpha(const portable::Texture&);
// Adapter to the shared game8449 classifier. Includes unused material slots;
// it is independent of per-frame appearance/blending and current geometry pose.
bool GeometryHasOriginalAlpha(const rw::Geometry&,
    const std::function<bool(const rw::Texture*)>& texture_alpha);
}
