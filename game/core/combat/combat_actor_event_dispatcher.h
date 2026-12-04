#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

namespace pal4::portable {
// Synchronous typed actor event delivery; the payload belongs to the actual
// dispatcher and remains valid only while its router callbacks run.
class ICombatActorEventDispatcher {
public:
    virtual ~ICombatActorEventDispatcher() = default;
    virtual std::uint32_t DispatchActorEvent(std::string_view name, std::uint32_t actor,
        std::optional<std::uint32_t> target = std::nullopt) = 0;
};
}
