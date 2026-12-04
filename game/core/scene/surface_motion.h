#pragma once
#include "core/scene/collision_surface.h"
#include <functional>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <type_traits>
namespace pal4 {struct BaseObjectState;}
namespace pal4::portable {
class ObjectMemory;
using SurfaceMotionImage=std::array<std::uint32_t,40>;
struct MovementCollisionQuery {
    std::function<bool(Point3,Point3)> query;
    std::uint32_t world_token{1};
    MovementCollisionQuery()=default;
    template<class F> requires (!std::is_same_v<std::remove_cvref_t<F>,MovementCollisionQuery>)
    MovementCollisionQuery(F&& f):query(std::forward<F>(f)){}
    MovementCollisionQuery(std::uint32_t token,std::function<bool(Point3,Point3)> f)
        :query(std::move(f)),world_token(token){}
    explicit operator bool()const noexcept{return bool(query) && world_token;}
    bool operator()(Point3 a,Point3 b)const{return query(a,b);}
};
// 借用当前地面与原世界碰撞查询。只负责原CollisionActor状态，不持有GPU。
class SurfaceMotion {
public:
    // Construct the real member before the original scene-property initializer;
    // that initializer places it from its own zero-vector branch.
    SurfaceMotion(CollisionSurface&,MovementCollisionQuery,std::uint32_t actor_token);
    SurfaceMotion(CollisionSurface& surface,Point3 position,float height,MovementCollisionQuery collision,std::uint32_t actor_token=0x8000);
    // 共享存储必须比运动对象活得更久；Close只释放本对象的路径。
    // constructed提供已构造成员的快照时借用其路径，不再次构造/销毁。
    // 调用者须独占成员、在每次操作（含异常）后回写Image，Close后交回原所有者销毁。
    // 仅接受尚未放置且路径为空的成员；原所有者和shared_memory必须存活更久。
    SurfaceMotion(CollisionSurface&,Point3,float,MovementCollisionQuery,std::uint32_t actor_token,ObjectMemory* shared_memory,
        std::optional<SurfaceMotionImage> constructed=std::nullopt);
    ~SurfaceMotion();
    SurfaceMotion(const SurfaceMotion&)=delete;
    SurfaceMotion& operator=(const SurfaceMotion&)=delete;
    bool Start(Point3 from,Point3 to,std::uint32_t target_face);
    void SetSpeed(float speed);
    void AddVelocity(Point3 value);
    void Advance(float elapsed);
    // Original movement receives the current world context; portable callers
    // pass the token bound to this motion's actual collision query.
    std::uint32_t Advance(float elapsed,std::uint32_t world_context);
    // Borrowed numeric path tokens belong to this owner; not a save format.
    SurfaceMotionImage Image() const;
    void Stop();
    // Scene leave clears the actual owned CollisionActor, retaining its path
    // allocation until the original owner closes it.
    void ClearBinding();
    // Execute the original property/callback initializer against the actual
    // owning BaseObject and this movement state. Uses its +DC property bits.
    void InitializeProperties(pal4::BaseObjectState&);
    void InitializeProperties(std::span<const std::uint32_t> actual_resource);
    void Close();
    bool Active() const;
    Point3 Position() const;
    Point3 Velocity() const;
    std::uint32_t Face() const;
    std::uint32_t Status() const;
    std::vector<SurfacePathPoint> Path() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
