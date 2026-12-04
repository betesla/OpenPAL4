#pragma once
#include "core/combat/combat_property_terminal.h"
#include <cstdint>
#include <memory>
namespace pal4::portable {
struct CombatStuntActionDependencies;class CombatPropertyActorEvents;
// Host callbacks for the real Property terminal. Same-team targets only until
// the original opposite-team EFF14 scale mutation is available portably.
class CombatPropertyLiveServices final {
public:
 CombatPropertyLiveServices(CombatStuntActionDependencies&,CombatPropertyActorEvents&,std::uint32_t record);
 ~CombatPropertyLiveServices();
 CombatPropertyServices Callbacks();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
