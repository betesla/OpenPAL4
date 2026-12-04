#include "core/combat/combat_system_manager_aoe_runtime.h"

#include "core/combat/combat_probability_calculator.h"
#include "core/characters/actor_damage_accessors.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/base/random_number_generator.h"

#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
class CriticalMultiplierRuntime final : public pal4::ICombatProbabilityRuntime,
                                        public pal4::IActorDamageAccessorRuntime {
public:
    CriticalMultiplierRuntime(CombatActorRegistry& actors,
                              const CombatFormulaCatalog& formula)
        : actors_(actors), formulas_(formula) {}

    std::uint32_t ReadWord(std::uint32_t address) override {
        if (!actor_ || address < kActor + 344u || address >= kActor + 376u || address % 4u)
            throw std::out_of_range("Combat action rate effective property");
        const auto index = (address - kActor - 340u) / 4u;
        return actors_.Kind(actor_) == CombatActorKind::player
            ? actors_.Player(actor_).CurrentPropertyWord(index)
            : actors_.Monster(actor_).CurrentPropertyWord(index);
    }
    std::uint32_t GameDatabase() override {
        throw std::logic_error("Combat action rate uses the typed formula catalog");
    }
    float FloatArrayElement(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("Combat action rate uses the typed formula catalog");
    }
    float DatabaseFactor(std::uint32_t index) override {
        return formulas_.FloatAt(static_cast<std::int32_t>(index));
    }
    std::uint32_t RandomNumber() override {
        throw std::logic_error("Combat action rate is deterministic");
    }
    std::int32_t ActorStat(std::uint32_t actor, std::uint32_t index) override {
        // 57DB11 -> actor slot48 -> property slot148 -> 56BFC0 reads
        // actor+344+4*index. CurrentStat(5) is experience, not speed.
        actor_ = actor;
        return std::bit_cast<std::int32_t>(
            pal4::ActorDamageAccessors::GetWord344(kActor, index, *this));
    }
    void WriteWord(std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat action rate"); }
    void WriteByte(std::uint32_t, std::uint8_t) override { throw std::logic_error("read-only Combat action rate"); }
    std::int32_t CallIntGet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("direct Combat action rate property"); }
    std::int32_t CallIntSet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::int32_t) override { throw std::logic_error("read-only Combat action rate"); }
    double CallFloatGet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("integer Combat action rate property"); }
    std::int32_t CallFloatSet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat action rate"); }

private:
    static constexpr std::uint32_t kActor = 0x1000u;
    std::uint32_t actor_{};
    CombatActorRegistry& actors_;
    const CombatFormulaCatalog& formulas_;
};
}

CombatSystemManagerAoERuntime::CombatSystemManagerAoERuntime(
    CombatActorRegistry& registry, CombatSystemManagerEvents& manager,
    const CombatFormulaCatalog& formulas, pal4::RandomNumberGenerator& random,
    StartTypeResolver resolver)
    : registry_(registry), manager_(manager), formulas_(formulas), random_(random),
      resolve_start_type_(std::move(resolver)) {
    if (!resolve_start_type_)
        throw std::invalid_argument("Combat SystemManager AoE requires StartType token resolution");
}

void CombatSystemManagerAoERuntime::BeginPreparePayload(std::uint32_t token) {
    if (!token || active_payload_)
        throw std::logic_error("Combat prepare payload context is null or reentered");
    const auto value = resolve_start_type_(token);
    active_payload_ = token;
    payload_word_ = std::bit_cast<std::uint32_t>(value);
}

void CombatSystemManagerAoERuntime::EndPreparePayload() noexcept {
    active_payload_ = 0u;
    payload_word_ = 0u;
}

std::uint32_t CombatSystemManagerAoERuntime::ReadWord(std::uint32_t address) {
    if (address == active_payload_) return payload_word_;
    return manager_.AoEReadWord(address);
}

float CombatSystemManagerAoERuntime::ObjectRate(std::uint32_t object) {
    (void)registry_.Kind(object);
    CriticalMultiplierRuntime critical(registry_, formulas_);
    const auto multiplier = pal4::CombatProbabilityCalculator::CriticalDamageMultiplier(
        object, critical);
    return static_cast<float>(64.0 / multiplier);
}

void CombatSystemManagerAoERuntime::SetObjectProperty(
    std::uint32_t object, float value) {
    (void)registry_.Kind(object);
    manager_.AoESetProgress(object, value);
}

float CombatSystemManagerAoERuntime::GameDbFloat(std::uint32_t index) {
    return formulas_.FloatAt(static_cast<std::int32_t>(index));
}

std::uint32_t CombatSystemManagerAoERuntime::RandomNumber() {
    return random_.Next();
}

std::uint32_t CombatSystemManagerAoERuntime::ObjectGroup(std::uint32_t object) {
    return registry_.Kind(object) == CombatActorKind::player ? 1u : 2u;
}

void CombatSystemManagerAoERuntime::FinalizeManager(std::uint32_t manager) {
    if (manager != manager_.Address())
        throw std::invalid_argument("foreign Combat SystemManager finalization");
    manager_.AoEInvokeManagerSlot4();
}

std::uint32_t CombatSystemManagerAoERuntime::ReleaseOrdered(
    const std::vector<std::uint32_t>& objects) {
    for (const auto object : objects) (void)registry_.Kind(object);
    return 0u;
}

std::uint32_t CombatSystemManagerAoERuntime::InvokeManagerSlot4(
    std::uint32_t manager) {
    FinalizeManager(manager);
    return 0u;
}

} // namespace pal4::portable
