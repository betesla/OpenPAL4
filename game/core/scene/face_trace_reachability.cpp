#include "core/scene/face_trace_reachability.h"

namespace pal4 {

bool D3dFaceTraceReachability::CanReach(
    std::uint32_t face, const D3dTriangleVector3& start,
    const D3dTriangleVector3& end,
    ID3dFaceTraceReachabilityRuntime& runtime) {
    D3dLine2State line{};
    D3dLine2::SetEndpoints(line, {start.x, start.z},
                           {end.x, end.z});
    // The segment is fixed during this query. Rounding on a shared edge
    // can send the trace back into a face it already left (M07/3). A cycle
    // rules out this shortcut, not the underlying waypoint path. Brent's
    // checkpoint needs no extra traces or per-actor visited-face storage.
    auto checkpoint = face;
    std::uint64_t span = 1u;
    std::uint64_t steps = 0u;
    while (true) {
        std::uint32_t neighbor = 0u;
        const auto status = runtime.Trace(face, line, neighbor);
        if (status != 2u) return status == 1u;
        if (neighbor == 0u || neighbor == checkpoint) return false;
        face = neighbor;
        if (++steps == span) {
            checkpoint = face;
            span *= 2u;
            steps = 0u;
        }
    }
}

}  // namespace pal4
