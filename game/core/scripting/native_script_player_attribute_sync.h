#pragma once

#include "core/scripting/script_party_recovery.h"
#include "core/scripting/script_player_attribute_sync.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace pal4 {
// Adapts the existing persistent player/stat owner to the original -106
// callback. The borrowed owner outlives this adapter.
class NativeScriptPlayerAttributeSync final : public IScriptPlayerAttributeSyncRuntime {
public:
    explicit NativeScriptPlayerAttributeSync(IScriptPartyRecoveryRuntime& players) : players_(players) {}
    std::uint32_t PlayerManager() override { return players_.PlayerManager(); }
    std::uint32_t PlayerByIndex(std::uint32_t manager, std::int32_t index) override {
        return players_.PlayerByIndex(manager, static_cast<std::uint32_t>(index));
    }
    std::int32_t ReadMaxStat(std::uint32_t state, std::uint32_t stat) override {
        return std::bit_cast<std::int32_t>(players_.ReadMaxStat(state, stat));
    }
    std::uint32_t Ftol(double value) override {
        if (!std::isfinite(value) || value >= 2147483648.0 || value < -2147483648.0)
            return std::bit_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::min());
        return std::bit_cast<std::uint32_t>(static_cast<std::int32_t>(value));
    }
    std::uint32_t WriteCurrentStat(std::uint32_t state, std::uint32_t stat, std::uint32_t value) override {
        return players_.WriteCurrentStat(state, stat, value);
    }
private:
    IScriptPartyRecoveryRuntime& players_;
};
}
