#pragma once
#include "core/characters/actor_renderer.h"
#include <array>
#include <cstdint>
#include <memory>

namespace pal4::portable {
// Owns the ActorInstance+524 bounds record for one actual main Clump.
class CombatActorInstanceBounds final {
public:
    explicit CombatActorInstanceBounds(std::shared_ptr<ActorRenderer>);
    ~CombatActorInstanceBounds();
    CombatActorInstanceBounds(const CombatActorInstanceBounds&)=delete;
    CombatActorInstanceBounds& operator=(const CombatActorInstanceBounds&)=delete;
    void Update();
    [[nodiscard]] std::array<std::uint32_t,20> Snapshot()const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
