#pragma once
#include <cstdint>
namespace pal4 {
struct NativeCombatSystemImage;
class NativeCombatSkillActorRegistry;
//57B570 runs during stats initialization, before exit/scene services exist.
//The synchronous adapter borrows only the actual image and live actor registry.
class NativeCombatActorStateEvents final {
public:
    static void Handle(NativeCombatSystemImage&,NativeCombatSkillActorRegistry&,std::uint32_t payload);
};
}
