#include "core/effects/effect_task_clock.h"
#include <chrono>
namespace pal4::portable {
std::uint32_t EffectPlatformTickMilliseconds(){
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}
