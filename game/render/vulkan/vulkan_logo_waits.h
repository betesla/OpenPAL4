#pragma once

#include "core/scripting/native_script_frame_wait_runtime.h"
#include "core/scripting/native_state_script_frame_services.h"
#include "core/scripting/script_stack.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
// Uses the same handler-only frame services as NativeLogoStateUpdate. The
// application, not the retiring chapter, owns this handler queue and its VM.
class VulkanLogoWaits final {
public:
    using Complete = std::function<bool(portable::ScriptToken)>;

    VulkanLogoWaits(NativeStateScriptFrameServices script,
                    INativeScriptHandlerWaitRuntime& waits, Complete complete)
        : script_(std::move(script)), waits_(waits), complete_(std::move(complete)) {
        if (!script_.executor || !script_.process_waits || !complete_)
            throw std::invalid_argument("Logo waits require an application executor, handlers and completion owner");
    }

    void Advance(double elapsed) {
        if (!std::isfinite(elapsed) || elapsed < 0.0 || elapsed > std::numeric_limits<float>::max())
            throw std::invalid_argument("invalid Logo wait elapsed time");
        script_.process_waits(static_cast<float>(elapsed), waits_);
    }

    void CompleteScreen(portable::ScriptToken token) {
        if (!complete_(token)) throw std::logic_error("Logo fade lost its application script waiter");
    }

private:
    NativeStateScriptFrameServices script_;
    INativeScriptHandlerWaitRuntime& waits_;
    Complete complete_;
};
}
