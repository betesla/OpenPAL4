#include "core/scene/world_frame_context.h"

#include <stdexcept>

namespace pal4::portable {
ChapterWorldFrameContext::ChapterWorldFrameContext(
    std::uint32_t arena, IChapterWorldFrameRuntime& runtime)
    : arena_(arena), runtime_(runtime) {
    if (!arena_) throw std::invalid_argument("world frame requires a live arena identity");
}

void ChapterWorldFrameContext::Begin(std::uint32_t frame, std::uint32_t camera,
                                     const GameCameraSystem& owner) {
    if (frame_ || processing_) throw std::logic_error("world frame is already active");
    if (!frame || !camera) throw std::invalid_argument("world frame requires live frame and camera identities");
    runtime_.ValidateFrameOwners(arena_, camera, owner);
    frame_ = frame;
    camera_ = camera;
    camera_owner_ = &owner;
}

void ChapterWorldFrameContext::End() {
    if (!frame_ || processing_) throw std::logic_error("world frame cannot end now");
    frame_ = camera_ = 0;
    camera_owner_ = nullptr;
}

std::uint32_t ChapterWorldFrameContext::ReadFrameWord(std::uint32_t frame) {
    if (!frame_ || frame != frame_ || !camera_owner_)
        throw std::logic_error("foreign or inactive world frame");
    runtime_.ValidateFrameOwners(arena_, camera_, *camera_owner_);
    return camera_;
}

std::uint32_t ChapterWorldFrameContext::ManagerToken() const { return arena_; }

void ChapterWorldFrameContext::ProcessFrame(std::uint32_t arena,
                                            std::uint32_t camera) {
    if (processing_ || !frame_ || !camera_owner_ || arena != arena_ || camera != camera_)
        throw std::logic_error("foreign or reentrant world frame dispatch");
    runtime_.ValidateFrameOwners(arena_, camera_, *camera_owner_);
    struct Guard final {
        bool& active;
        explicit Guard(bool& value) : active(value) { active = true; }
        ~Guard() { active = false; }
    } guard(processing_);
    runtime_.ProcessFrame(arena_, camera_);
}
} // namespace pal4::portable
