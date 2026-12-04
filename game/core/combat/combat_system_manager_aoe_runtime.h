#pragma once

#include "core/combat/combat_system_manager_events.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/session/system_manager_aoe.h"

#include <cstdint>
#include <functional>

namespace pal4 {
class RandomNumberGenerator;
}

namespace pal4::portable {

// Optional event context understood by CombatSystemManagerAoEEventOwner. It
// turns the portable StartType token into the scalar word the original body
// reads, without treating the token as a host pointer.
class ICombatSystemManagerAoEPayloadContext {
public:
    virtual ~ICombatSystemManagerAoEPayloadContext() = default;
    virtual void BeginPreparePayload(std::uint32_t token) = 0;
    virtual void EndPreparePayload() noexcept = 0;
};

// Concrete adapter for the shared original SystemManager AoE algorithms.
// Formula data, game RNG, and StartType resolution are mandatory borrowed
// owners and must outlive this object and the event owner using it.
class CombatSystemManagerAoERuntime final : public pal4::ISystemManagerAoERuntime,
                                             public ICombatSystemManagerAoEPayloadContext {
public:
    using StartTypeResolver = std::function<std::int32_t(std::uint32_t)>;

    CombatSystemManagerAoERuntime(CombatActorRegistry&, CombatSystemManagerEvents&,
        const CombatFormulaCatalog&, pal4::RandomNumberGenerator&, StartTypeResolver);
    ~CombatSystemManagerAoERuntime() override = default;
    CombatSystemManagerAoERuntime(const CombatSystemManagerAoERuntime&) = delete;
    CombatSystemManagerAoERuntime& operator=(const CombatSystemManagerAoERuntime&) = delete;

    void BeginPreparePayload(std::uint32_t token) override;
    void EndPreparePayload() noexcept override;
    [[nodiscard]] std::uint32_t ReadWord(std::uint32_t address) override;
    [[nodiscard]] float ObjectRate(std::uint32_t object) override;
    void SetObjectProperty(std::uint32_t object, float value) override;
    [[nodiscard]] float GameDbFloat(std::uint32_t index) override;
    [[nodiscard]] std::uint32_t RandomNumber() override;
    [[nodiscard]] std::uint32_t ObjectGroup(std::uint32_t object) override;
    void FinalizeManager(std::uint32_t manager) override;
    [[nodiscard]] std::uint32_t ReleaseOrdered(
        const std::vector<std::uint32_t>& objects) override;
    [[nodiscard]] std::uint32_t InvokeManagerSlot4(std::uint32_t manager) override;

private:
    CombatActorRegistry& registry_;
    CombatSystemManagerEvents& manager_;
    const CombatFormulaCatalog& formulas_;
    pal4::RandomNumberGenerator& random_;
    StartTypeResolver resolve_start_type_;
    std::uint32_t active_payload_{};
    std::uint32_t payload_word_{};
};

} // namespace pal4::portable
