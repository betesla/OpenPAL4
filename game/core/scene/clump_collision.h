#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace pal4::portable {
struct ObjectCollisionGeometry;
struct ClumpCollisionMatrix {
    std::array<float,16> value{};
    std::uint32_t flags{};
};
struct ClumpCollisionHit {
    std::uint32_t atomic{},triangle{};
    float fraction{};
    std::array<float,3> point{};
};
using ClumpCollisionMatrixReader=std::function<ClumpCollisionMatrix(std::size_t)>;
using ClumpCollisionObserver=std::function<void(std::size_t,std::uint32_t,float)>;
// base_target requires a caller that actually consumes target0 without a
// dynamic morph producer. Extra stored targets select the original linear
// morph-query visitation, not the single-target collision-tree branch.
enum class ClumpCollisionMorphMode { single_target,base_target };
// Source geometry is immutable; matrices come from the actual resource at query
// time. Closest/point interpolation use the same game functions as the SDK host.
// Dynamic morph interpolation and unsupported inverse branches remain unbound.
class OriginalClumpCollision final {
public:
    explicit OriginalClumpCollision(const ObjectCollisionGeometry&,
        ClumpCollisionMorphMode=ClumpCollisionMorphMode::single_target);
    ~OriginalClumpCollision();
    OriginalClumpCollision(const OriginalClumpCollision&)=delete;
    OriginalClumpCollision& operator=(const OriginalClumpCollision&)=delete;
    std::optional<ClumpCollisionHit> Closest(
        std::array<float,3> start,std::array<float,3> end,
        const ClumpCollisionMatrixReader&,const ClumpCollisionObserver& = {})const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
