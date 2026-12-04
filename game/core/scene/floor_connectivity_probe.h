#pragma once
#include "core/scene/world.h"
namespace pal4::portable {
struct FloorPortal {std::uint32_t from_face{},to_face{};Point3 midpoint{};};
struct FloorConnectivityResult {bool found{};std::optional<FloorHit> start,goal;std::size_t visited{},shared_edges{},ambiguous_edges{};std::vector<FloorPortal> portals;};
// Diagnostic candidates only; validate every portal against player movement
// and a separately snapshotted wall/GOB collision owner before using a route.
FloorConnectivityResult FindFloorConnectivity(std::span<const CollisionTriangle>,Point3 start,Point3 goal,float above,float below,std::size_t max_faces=100000);
}
