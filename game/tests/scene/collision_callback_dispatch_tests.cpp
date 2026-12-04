#include "core/scene/collision_callback_dispatch.h"
#include <iostream>
#include <stdexcept>

int main() {
    unsigned monster = 0, npc = 0, fallback = 0;
    bool registered = true;
    auto route = [&](bool is_monster, bool is_npc) {
        pal4::DispatchCollisionCallback(
            [&]{ return is_monster; },
            [&]{ if (is_npc && !registered) throw std::invalid_argument("retired NPC"); return is_npc; },
            [&]{ ++monster; }, [&]{ ++npc; }, [&]{ ++fallback; });
    };
    route(false, true); // enter
    route(false, true); // leave
    if (npc != 2 || monster || fallback) return 1;
    registered = false;
    for (unsigned i = 0; i != 2; ++i) {
        try { route(false, true); return 2; }
        catch (const std::invalid_argument&) {}
    }
    route(false, false);
    route(true, true);
    if (npc != 2 || monster != 1 || fallback != 1) return 3;
    std::cout << "PASS: synthetic collision dispatch, retired rejection, fallback and precedence\n";
}
