#pragma once
#include <cstdint>
#include <memory>
#include <string_view>
#include "core/effects/effect_handle.h"

namespace pal4::portable {
class CombatActorEffectOwner;
class CombatActorRegistry;
class CombatActorStartMotion;
// Borrows combat ownership for the optional level-up attachment.
class CombatEndingLevelEffect final {
public:
    CombatEndingLevelEffect(CombatActorEffectOwner&,CombatActorRegistry&,CombatActorStartMotion&);
    ~CombatEndingLevelEffect();
    CombatEndingLevelEffect(const CombatEndingLevelEffect&)=delete;
    CombatEndingLevelEffect& operator=(const CombatEndingLevelEffect&)=delete;
    std::uint32_t Spawn(std::uint32_t actor,std::string_view resource,std::string_view hook);
    [[nodiscard]] pal4::EffectSystemHandleWords Handle(std::uint32_t token) const;
    void Reset(std::uint32_t token);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
