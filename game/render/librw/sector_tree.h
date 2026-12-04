#pragma once
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_world_renderer.h"
#include <span>

namespace rw {struct Camera;struct Sphere;struct BBox;}

namespace pal4::graphics {
// Backend-owned BSP index, built from stream topology. No SDK ABI, captured
// candidate IDs, platform API or per-scene ordering table is retained.
class SectorTree {
public:
    explicit SectorTree(const portable::BspWorldSource&);
    ~SectorTree();
    std::vector<std::uint32_t> Membership(const rw::Sphere&) const;
    std::vector<std::uint32_t> Visible(const rw::Camera&,portable::WorldRenderOrder) const;
    std::span<const rw::BBox> Bounds() const;
private:
    portable::BspSourceNode root_;
    std::vector<portable::BspSourcePlane> planes_;
    std::vector<rw::BBox> boxes_;
};
}
