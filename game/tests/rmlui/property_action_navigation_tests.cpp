#include "ui/rmlui/property_action_navigation.h"

using namespace pal4::sdl_game;
static_assert(InitialPropertyAction() == 0u);
static_assert(MovePropertyAction(InitialPropertyAction(), true) == 1u);
static_assert(MovePropertyAction(InitialPropertyAction(), false) == 0u);
static_assert(MovePropertyAction(1u, true) == 0u);
static_assert(MovePropertyAction(1u, false) == 1u);
int main() {}
