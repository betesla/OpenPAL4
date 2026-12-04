#pragma once
#include "core/scene/rw_collision_compat.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace pal4::portable {
struct BspSourceNode {
    bool leaf{};
    std::uint32_t index{};
};
struct BspSourcePlane {
    std::uint32_t type{};
    float value{},leftValue{},rightValue{};
    std::array<BspSourceNode,2> children{};
};
struct BspSourceTriangle {
    std::array<std::uint16_t,3> vertices{};
    std::uint16_t material{}; // sector-local slot; window base remains separate
};
struct BspSourceSector {
    std::uint32_t materialWindowBase{};
    // Streamed tight bounds; not the SDK's derived loose partition box.
    std::array<float,3> minimum{},maximum{};
    std::vector<std::array<float,3>> vertices;
    std::vector<BspSourceTriangle> triangles;
    // Empty sectors have no arrays even when the world format declares them.
    std::optional<std::vector<std::array<std::uint8_t,4>>> normals;
    std::optional<std::vector<std::uint32_t>> colors;
    std::vector<std::vector<std::array<float,2>>> uv;
    std::optional<rw_collision::Tree> collision;
    // The actual renderer draws generated from this sector, in existing order.
    std::uint32_t firstDraw{},drawCount{};
};
// Immutable original stream ownership, independent of GPU or SDK structures.
// Plane/sector indices follow stream preorder; children preserve left/right.
// No intersection query or candidate traversal is implemented by these types.
struct BspWorldSource {
    std::uint32_t format{},materialCount{};
    std::array<float,3> inverseOrigin{},minimum{},maximum{};
    BspSourceNode root;
    std::vector<BspSourcePlane> planes;
    std::vector<BspSourceSector> sectors;
    std::vector<std::string> texture_names; // matches Scene::textures ownership order
};
}
