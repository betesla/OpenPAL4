#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include "core/effects/effect_handle.h"

namespace pal4::portable {
class CombatActorEffectOwner;
// Borrows the live actor effect owner and its actor-image mapping.
class CombatEndingLevelEffect final {
public:
    using ActorImage=std::function<std::uint32_t(std::uint32_t)>;
    CombatEndingLevelEffect(CombatActorEffectOwner&,ActorImage);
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
