#include "core/session/android_party_debug.h"

#include <stdexcept>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
}

int main() {
    using pal4::portable::PartyDebugHealthTarget;
    Check(PartyDebugHealthTarget(40, 250) == 100,
          "living party member is raised to the debug floor");
    Check(PartyDebugHealthTarget(140, 250) == 140,
          "healthy party member is not lowered");
    Check(PartyDebugHealthTarget(40, 80) == 80,
          "debug floor respects a maximum below 100");
    Check(PartyDebugHealthTarget(0, 250) == 0,
          "debug floor does not revive a dead party member");
    Check(PartyDebugHealthTarget(40, 0) == 40,
          "invalid maximum does not rewrite current health");
}
