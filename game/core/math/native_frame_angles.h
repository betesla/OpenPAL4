#pragma once
#include "core/math/game_vector_math.h"
namespace pal4 {
// Game-owned668560 uses FPATAN directly, with no CRT call or double result store.
void CalculateNativeFrameAngles(const std::array<float,11>& basis,
    GameVector3& output,const GameMathTables& tables);
}
