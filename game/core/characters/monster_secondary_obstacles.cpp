#include "core/characters/monster_secondary_obstacles.h"
#include <bit>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
std::vector<MonsterMovementObstacle> ReadMonsterSecondaryObstacles(
    const pal4::GridManagerMembersState& state,pal4::IGridManagerMembersRuntime& runtime) {
    const auto tokens=pal4::GridManagerMembers::SecondaryElements(state,runtime);
    std::vector<MonsterMovementObstacle> result;result.reserve(tokens.size());
    for(const auto token:tokens) {
        if(!token || token%4 || token>std::numeric_limits<std::uint32_t>::max()-16u)
            throw std::logic_error("invalid monster secondary obstacle token");
        MonsterMovementObstacle obstacle;obstacle.word0=runtime.ReadWord(token);
        obstacle.radius=std::bit_cast<float>(runtime.ReadWord(token+4u));
        for(unsigned axis=0;axis<3;++axis)obstacle.center[axis]=std::bit_cast<float>(runtime.ReadWord(token+8u+axis*4u));
        result.push_back(obstacle);
    }
    return result;
}
}
