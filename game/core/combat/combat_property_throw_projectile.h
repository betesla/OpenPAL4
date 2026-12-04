#pragma once

#include "core/combat/throw_property_task.h"
#include <memory>

namespace pal4::portable {
class ArenaSource;
class ObjectMemory;
struct CombatStuntActionDependencies;

// Owns the original ThrowPropertyTask projectile resource and transform.
// Retail loads the clump in mode 0 without attaching it to the world.
class CombatPropertyThrowProjectile final {
public:
    CombatPropertyThrowProjectile(CombatStuntActionDependencies&,ObjectMemory&,ArenaSource&,
                                  std::uint32_t embedded,std::uint32_t record);
    ~CombatPropertyThrowProjectile();
    pal4::IThrowPropertyTaskRuntime& Runtime() noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
