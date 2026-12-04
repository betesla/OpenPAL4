#pragma once

#include "core/scripting/native_script_event_router.h"
#include "core/session/system_manager_aoe.h"

#include <cstdint>
#include <memory>

namespace pal4::portable {

// Owns the real mode-3 SystemManager callbacks. The borrowed runtime must map
// the logical manager and event payload handles to the live Combat scheduler,
// actors, GameDB, RNG and manager virtual slots.
class CombatSystemManagerAoEEventOwner final {
public:
    CombatSystemManagerAoEEventOwner(std::uint32_t logical_manager,
        pal4::NativeScriptEventRouter&, pal4::ISystemManagerAoERuntime&);
    ~CombatSystemManagerAoEEventOwner();
    CombatSystemManagerAoEEventOwner(const CombatSystemManagerAoEEventOwner&) = delete;
    CombatSystemManagerAoEEventOwner& operator=(const CombatSystemManagerAoEEventOwner&) = delete;

    void Close();
    [[nodiscard]] bool Bound() const noexcept;
    [[nodiscard]] std::uint32_t PrepareSubscription() const noexcept;
    [[nodiscard]] std::uint32_t StartSubscription() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
