#pragma once
#include "core/scene/bsp_world_source.h"
#include <functional>
namespace pal4::portable::rw_collision {
struct WorldLineSector {std::uint32_t index;float begin,end;};
class WorldLineIterator final {
public:
    WorldLineIterator(const BspWorldSource&,const Vector3& start,const Vector3& end);
    std::optional<WorldLineSector> NextSector();
    const Vector3& Padding() const {return padding_;}
private:
    struct Node {BspSourceNode source;float begin,end;unsigned depth;};
    const BspWorldSource& world_;Vector3 start_{},delta_{},reciprocal_{},padding_{};std::vector<Node> stack_;
};
struct WorldLineHit {std::uint32_t sector,triangle;float fraction;};
using WorldLineVisitor=std::function<bool(const WorldLineHit&)>;
bool ForAllWorldLineIntersections(const BspWorldSource&,const Vector3&,const Vector3&,const WorldLineVisitor&);
}
