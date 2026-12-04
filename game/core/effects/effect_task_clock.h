#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4::portable {
// Same platform input used by unbound EffectTasks and diagnostic bridges.
std::uint32_t EffectPlatformTickMilliseconds();
// One reader is shared by every actual nested Dialog; a read never advances it.
using EffectTaskClock=std::shared_ptr<const std::function<std::uint32_t()>>;
}
