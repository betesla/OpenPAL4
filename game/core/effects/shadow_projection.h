#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace pal4 { struct CollisionImmediateVertex; }
namespace pal4::portable {
struct ShadowProjectionTriangle {
    std::array<float,3> normal{};
    std::array<std::array<float,3>,3> vertices{};
};
struct ShadowProjectionBox {std::array<float,3> minimum{},maximum{};};
struct ShadowProjectionStats {std::uint32_t triangles{},batches{},vertices{};};
struct ShadowProjectionInput {
    std::array<float,16> camera_world{};
    std::uint32_t matrix_flags{};
    float view_window{},intensity{};
    std::uint32_t mode{};
    ShadowProjectionBox box;
};
// Public library math is supplied below the portable game boundary.
class ShadowProjectionMath {
public:
    virtual ~ShadowProjectionMath()=default;
    virtual std::array<float,16> Inverse(const std::array<float,16>&,std::uint32_t flags)=0;
    virtual void Scale(std::array<float,16>&,const std::array<float,3>&)=0;
    virtual void Translate(std::array<float,16>&,const std::array<float,3>&)=0;
    virtual void Transform(std::array<std::array<float,3>,3>&,
        const std::array<std::array<float,3>,3>&,const std::array<float,16>&)=0;
};
class ShadowProjectionSink {
public:
    virtual ~ShadowProjectionSink()=default;
    // Texture1 is the supplied mask role, never a native pointer or raster ID.
    virtual std::uint32_t SetDeviceState(std::uint32_t,std::uint32_t)=0;
    virtual bool Transform(std::span<const pal4::CollisionImmediateVertex>,std::uint32_t flags)=0;
    virtual void Draw(std::uint32_t primitive)=0;
    virtual void End()=0;
    virtual std::uint32_t GetRenderState(std::uint32_t)=0;
    virtual void SetRenderState(std::uint32_t,std::uint32_t)=0;
    virtual void Statistic(std::uint32_t)=0;
};
using ShadowProjectionVisitor=std::function<void(const ShadowProjectionTriangle&)>;
// Actual BSP world/sector BOX callback order is required. No default, flattened
// scan or ground-height substitute exists. Diagnostic replay is not a query.
// The query calls its borrowed visitor synchronously and must not retain it.
using ShadowProjectionQuery=std::function<void(const ShadowProjectionBox&,const ShadowProjectionVisitor&)>;
class ShadowProjection {
public:
    ShadowProjection(ShadowProjectionMath&,ShadowProjectionSink&,ShadowProjectionQuery);
    ~ShadowProjection();
    ShadowProjection(const ShadowProjection&)=delete;
    ShadowProjection& operator=(const ShadowProjection&)=delete;
    void Render(const ShadowProjectionInput&);
    bool Failed()const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
