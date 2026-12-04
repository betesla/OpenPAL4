#pragma once
#include <cstdint>
namespace pal4::portable {
// Borrowed synchronous typed actor-facet records.
class ICombatActorStateEventRecords {
public:
    virtual ~ICombatActorStateEventRecords()=default;
    [[nodiscard]] virtual bool OwnsCurrentPayload(std::uint32_t token) const noexcept=0;
    [[nodiscard]] virtual std::uint32_t Actor(std::uint32_t token) const=0;
};
}
