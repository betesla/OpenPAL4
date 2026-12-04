#pragma once
#include <memory>
namespace pal4::portable {
class EffectSystemRegistry;
// One started registry per process. Hosts hold a lease while their groups live.
std::shared_ptr<EffectSystemRegistry> AcquireProcessEffectSystemRegistry();
}
