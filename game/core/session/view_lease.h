#pragma once
#include "core/characters/actor_atomic_appearance.h"
#include "core/effects/render_device.h"

namespace pal4::portable {
struct ChapterHost;
class ChapterWorldMap;
// Borrow only the map's integrator on the simulation/render thread. Neither
// the callback that owns arrival nor the wait token is exposed to a presenter.
struct TravelLease {
    const ChapterWorldMap* map{};
    float speed{1},progress{};
    bool finish{};
    bool arrived{},sampleElapsed{};
};
inline thread_local TravelLease* travelLease{};
class CombatCameraProvider;
struct CombatBoundModelView;
// Presentation-only attachment. The snapshot callback may sample live poses
// synchronously; its output is a camera and draw mask, never a model owner.
struct CombatViewLease {
    const CombatCameraProvider* owner{};
    std::function<void(std::span<const CombatBoundModelView>,float)> prepare;
    RenderCamera camera{};
    Matrix matrix{};
    std::uint32_t actor{};
    std::vector<DrawAppearance> mask;
};
inline thread_local CombatViewLease* combatViewLease{};
// Per-render-thread borrowing, never copied into a saved camera or an actor.
struct ViewLease {
    ChapterHost* host{};
    std::uint32_t slot{};
    bool applied{};
    RenderCamera camera{};
    std::function<void(ChapterHost&,Matrix&)> adjust;
    std::function<ActorAtomicAppearance(ActorAtomicAppearance)> filter;
};
inline thread_local ViewLease* viewLease{};
inline const ViewLease* AppliedView(ChapterHost& h) {
    return viewLease && viewLease->host==&h && viewLease->applied?viewLease:nullptr;
}
}
