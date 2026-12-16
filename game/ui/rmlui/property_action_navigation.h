#pragma once

namespace pal4::sdl_game {
// Keep Enter anchored to Use, including when Use is unavailable. Discard is
// reached only by an explicit navigation action or a pointer click.
constexpr unsigned InitialPropertyAction() noexcept { return 0u; }
constexpr unsigned MovePropertyAction(unsigned current, bool other_enabled) noexcept {
    return other_enabled ? 1u - current : current;
}
}
