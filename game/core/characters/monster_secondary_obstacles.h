#pragma once
#include "core/scene/grid_manager_members.h"
#include "core/characters/monster_movement.h"
namespace pal4::portable {
// L01: read the live secondary range, not moving-neighbor sphere results.
// The source owns numeric tokens and records for the duration of this call.
// Preserves raw word0, float bits, order and duplicate records; rejects failed
// reads instead of converting them to an empty obstacle list.
std::vector<MonsterMovementObstacle> ReadMonsterSecondaryObstacles(
    const pal4::GridManagerMembersState&,pal4::IGridManagerMembersRuntime&);
}
