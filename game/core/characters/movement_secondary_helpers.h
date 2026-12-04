#pragma once
#include "core/characters/pal_movement_secondary_child.h"
#include "core/scene/world.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>

namespace pal4::portable {
class SceneObjectResource;
struct ObjectCollisionGeometry;
// Borrowed endpoints of a real LocalFloat helper. Identity is the game helper
// identity; resource identity is its stable scene Clump identity, never a pointer.
struct MovementSecondaryHelper {
    std::uint32_t identity{},clump{};
    SceneObjectResource* resource{};
    std::function<double()> threshold;
    std::function<void()> enter,leave;
};
struct MovementSecondaryAtomic {
    std::uint32_t clump{},atomic{};
};
// Owns only collection storage and opaque identity mappings. Remove helpers
// before destroying/replacing resources or their game callback owners.
// Destruction does not invent Leave callbacks; ClearActive and Remove retain
// the different semantics of the original shared game functions.
class MovementSecondaryHelpers final {
public:
    MovementSecondaryHelpers();
    ~MovementSecondaryHelpers();
    MovementSecondaryHelpers(const MovementSecondaryHelpers&)=delete;
    MovementSecondaryHelpers& operator=(const MovementSecondaryHelpers&)=delete;
    bool Add(MovementSecondaryHelper);
    bool Remove(std::uint32_t identity);
    bool FindHighest(const std::array<float,3>& position,float above,float below,
        std::array<float,3>* output,bool store_atomic=true,bool store_triangle=true);
    bool HasCollision(const std::array<float,3>& position,float above,float below,bool check_height);
    bool UpdateActive(const std::array<float,3>& position,float above,float below);
    void ClearActive();
    std::uint32_t ActiveClump()const;
    std::optional<std::array<float,3>> SweepActive(const std::array<float,3>& start,const std::array<float,3>& finish);
    std::size_t Count()const noexcept;
    const PalMovementSecondaryChildState& State()const noexcept;
    std::optional<MovementSecondaryAtomic> StoredAtomic()const;
    using GeometryForClump=std::function<const ObjectCollisionGeometry*(std::uint32_t)>;
    std::optional<CollisionTriangle> StoredFloorTriangle(const GeometryForClump&)const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
