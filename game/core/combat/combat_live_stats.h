#pragma once

#include "core/characters/player_property_validator.h"
#include <cstdint>

namespace pal4::portable {

// Callbacks are synchronous. Exceptions leave already committed state intact.
class ICombatLiveStatEvents {
public:
    virtual ~ICombatLiveStatEvents() = default;
    virtual void MirrorCurrentStat4(std::int32_t requested) = 0;
    virtual void HealthStateChanged(std::int32_t previous, std::int32_t current) = 0;
    virtual void BecameAlive() = 0;
    virtual void CurrentStatChanged(std::uint32_t index, std::int32_t previous,
                                    std::int32_t requested) = 0;
};

// Owns the copied 0xf4-byte property prefix, not a combat roster or skill runtime.
class CombatLiveStats final {
public:
    explicit CombatLiveStats(PlayerPropertyState initial, ICombatLiveStatEvents& events);
    CombatLiveStats(PlayerPropertyState initial, ICombatLiveStatEvents& events, std::int32_t initial_health_state);
    [[nodiscard]] std::int32_t Stat(std::uint32_t index) const noexcept;
    [[nodiscard]] std::int32_t CurrentStat(std::uint32_t index) const noexcept;
    [[nodiscard]] std::int32_t HealthState() const noexcept { return health_state_; }
    std::int32_t SetHealthState(std::uint32_t value,bool player=false);
    [[nodiscard]] std::int32_t SetCurrentStat(std::uint32_t index, std::int32_t requested);
    [[nodiscard]] std::int32_t AddCurrentStat(std::uint32_t index, std::int32_t delta);
    [[nodiscard]] const PlayerPropertyState& Properties() const noexcept { return properties_; }
    // Used by shared 531450 property sequence; no attribute events are sent.
    void CopyBase(const PlayerPropertyState& base) { properties_=base; }
    void WriteHealthRaw(std::uint32_t value) { properties_.words[58]=value; }
    void WriteCurrentRaw(std::uint32_t index,std::uint32_t value);
    void SetValidatedRaw(std::uint32_t index,std::uint32_t value);
    std::int32_t RefreshHealth();
private:
    void UpdateHealth();
    PlayerPropertyState properties_;
    ICombatLiveStatEvents& events_;
    std::int32_t health_state_{};
};
}
