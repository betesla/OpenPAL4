#pragma once

#include <cstdint>
#include <optional>

namespace pal4::portable {
class PlayerRoster;
class SceneMovement;
class SceneMinimap;
class GameplayCrtRandom;
struct ArenaResources;

// A missing index selects the current leader. A rejected search leaves the
// actor and minimap untouched; the original random draws are still consumed.
bool RelocatePlayerRandomly(PlayerRoster&,SceneMovement&,SceneMinimap&,const ArenaResources&,
                            GameplayCrtRandom&,std::optional<std::int32_t> index,float minimum,float maximum);
}
