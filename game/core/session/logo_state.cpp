#include "core/session/logo_state.h"

#include <cmath>
#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
ChapterLogoState::ChapterLogoState(std::shared_ptr<IChapterLogoRuntime> runtime, std::uint32_t objectToken)
    : runtime_(std::move(runtime)), objectToken_(objectToken) {
    if (!runtime_ || !objectToken_ || objectToken_ % 4u ||
        objectToken_ > std::numeric_limits<std::uint32_t>::max() - 12u)
        throw std::invalid_argument("Logo requires a live runtime and aligned state object");
}

ChapterLogoState::~ChapterLogoState() {
    if (active_) std::terminate();
}

bool ChapterLogoState::Enter(std::uint32_t, std::uint32_t) {
    if (active_) throw std::logic_error("Logo is already active");
    try {
        active_ = LogoState::Enter(objectToken_, *runtime_) != 0;
    } catch (...) {
        runtime_->RollbackLogoEnter();
        throw;
    }
    return active_;
}

void ChapterLogoState::Leave(std::uint32_t) {
    if (!active_) throw std::logic_error("Logo is inactive");
    (void)LogoState::Leave(objectToken_, *runtime_);
    active_ = false;
}

std::uint32_t ChapterLogoState::Update(float elapsed) {
    if (!active_ || !std::isfinite(elapsed) || elapsed < 0.f)
        throw std::logic_error("Logo update requires an active state and valid delta");
    return LogoState::Update(objectToken_, elapsed, 0u, 0u, *runtime_);
}

void ChapterLogoState::Render(std::uint32_t frame) {
    if (!active_ || !frame) throw std::logic_error("Logo render requires an active state and frame");
    LogoState::Render(objectToken_, frame, *runtime_);
}
}
