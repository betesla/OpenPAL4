#pragma once
#include "core/scene/bsp_world_source.h"
#include <optional>
#include <functional>
namespace pal4::portable::rw_collision {
// Limited shadow BOX exception approved2026-11-09. Immutable source ownership
// must outlive these iterators; collision trees require ValidateTree on load.
struct BoxEntryRange {std::uint16_t start{},count{};std::uint32_t clip_flags{};};
class BoxIterator final {
public:
    BoxIterator(const Tree&,const Vector3& outerMinimum,const Vector3& outerMaximum,
        const Vector3& innerMinimum,const Vector3& innerMaximum);
    std::optional<BoxEntryRange> NextEntries();
private:
    struct Node {Sector sector;std::uint32_t flags{};};
    const Tree& tree_;Vector3 outerMinimum_,outerMaximum_,innerMinimum_,innerMaximum_;
    std::vector<Node> stack_;
};
class WorldBoxIterator final {
public:
    WorldBoxIterator(const BspWorldSource&,const Vector3& minimum,const Vector3& maximum);
    std::optional<std::uint32_t> NextSector();
private:
    struct Node {BspSourceNode source;unsigned depth{};};
    const BspWorldSource& world_;Vector3 minimum_,maximum_;std::vector<Node> stack_;
};
// Original SDK outcode/edge/diagonal predicate, not a generic SAT replacement.
bool IntersectBoxTriangle(const Vector3& minimum,const Vector3& maximum,
    const std::array<Vector3,3>& vertices);
struct WorldBoxHit {
    std::uint32_t sector{},triangle{};
    Vector3 normal{},point{};
    std::array<const Vector3*,3> vertices{};
};
using WorldBoxVisitor=std::function<bool(const WorldBoxHit&)>;
// false means the visitor deliberately stopped; invalid data/errors throw.
bool ForAllWorldBoxIntersections(const BspWorldSource&,const Vector3& minimum,
    const Vector3& maximum,const WorldBoxVisitor&);
}
