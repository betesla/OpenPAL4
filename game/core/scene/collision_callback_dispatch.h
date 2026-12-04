#pragma once

namespace pal4 {
// Preserve monster-first precedence and propagate owner validation failures.
// The supplied handlers own the actual scene registration and callback work.
template<class FindMonster, class FindNpc, class Monster, class Npc, class Other>
void DispatchCollisionCallback(FindMonster&& find_monster, FindNpc&& find_npc,
                               Monster&& monster, Npc&& npc, Other&& other) {
    if (find_monster()) monster();
    else if (find_npc()) npc();
    else other();
}
}
