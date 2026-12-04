#pragma once
#include <cstddef>
namespace pal4::portable {
enum class SceneSubmissionStage { queued, drawn };
// Resource-local original prepend traversal ID, never a native pointer.
struct SceneSubmission {
    SceneSubmissionStage stage{};
    std::size_t atomic{};
    float squared_distance{};
};
}
