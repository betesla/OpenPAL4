#include "core/combat/combat_normal_attack_probability.h"
#ifdef PAL4_MOD_COMBAT
#include "core/combat/physical_input.h"
#include "core/combat/physical_provider.h"
#include <cmath>
#endif

#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_probability_calculator.h"
#include "core/characters/actor_damage_accessors.h"
#include "core/base/random_number_generator.h"

#include <bit>
#include <stdexcept>
#include <cstdlib>
#include <iostream>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kAttacker = 0x1000u;
constexpr std::uint32_t kTarget = 0x2000u;
}

struct CombatNormalAttackProbability::Impl final : ICombatProbabilityRuntime,
    ICombatNormalDamageRuntime, IActorDamageAccessorRuntime {
    CombatActorRegistry& registry;
    const CombatFormulaCatalog& formulas;
    CombatSkillSystemOwner& system;
    RandomNumberGenerator& random;
    IPhysicalDamageProvider* physical{};
    std::uint32_t attacker{}, target{};
    bool busy{};

    Impl(CombatActorRegistry& r, const CombatFormulaCatalog& f,
         CombatSkillSystemOwner& s)
        : registry(r), formulas(f), system(s), random(s.Random()) {}

    struct Scope final {
        Impl& p;
        CombatActorRegistry::Lease attacker, target;
        Scope(Impl& p, std::uint32_t a, std::uint32_t t)
            : p(p) {
            if (p.busy || !p.system.IsConstructed())
                throw std::logic_error("Combat probability unavailable or reentered");
            attacker = p.registry.Retain(a);
            target = p.registry.Retain(t);
            // Resolve the live property storage before any algorithm can draw.
            for (const auto actor : {a, t}) {
                if (p.registry.Kind(actor) == CombatActorKind::player)
                    (void)p.registry.Player(actor).CurrentPropertyWord(1u);
                else (void)p.registry.Monster(actor).CurrentPropertyWord(1u);
            }
            p.attacker = a; p.target = t; p.busy = true;
        }
        ~Scope() { p.busy = false; p.attacker = p.target = 0u; }
    };

    std::uint32_t ReadWord(std::uint32_t address) override {
        std::uint32_t actor{}, offset{};
        if (address >= kTarget && address < kTarget + 676u) {
            actor = target; offset = address - kTarget;
        } else if (address >= kAttacker && address < kAttacker + 676u) {
            actor = attacker; offset = address - kAttacker;
        } else throw std::out_of_range("Combat probability actor address");
        // Probability receives actor+340 as its base, while the damage and
        // property accessors receive the actor base itself.
        if (offset >= 340u) offset -= 340u;
        else if (offset >= 336u) throw std::out_of_range("Combat actor field gap");
        if (!busy || offset % 4u)
            throw std::invalid_argument("Combat probability actor field");
        if (registry.Kind(actor) == CombatActorKind::player)
            return registry.Player(actor).CurrentPropertyWord(offset / 4u);
        return registry.Monster(actor).CurrentPropertyWord(offset / 4u);
    }
    std::uint32_t GameDatabase() override {
        throw std::logic_error("Combat probability uses typed formulas");
    }
    float FloatArrayElement(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("Combat probability has no legacy formula image");
    }
    float DatabaseFactor(std::uint32_t i) override {
        return formulas.FloatAt(static_cast<std::int32_t>(i));
    }
    std::uint32_t RandomNumber() override {
        const auto index=random.Index();const auto value=random.Next();
        static const bool trace=std::getenv("PAL4_TRACE_NORMAL_ATTACK")!=nullptr;
        if(trace)std::clog<<"normal-attack rng source="<<attacker<<" target="<<target<<" index="<<index<<" value="<<value<<'\n';
        return value;
    }
    std::int32_t ActorStat(std::uint32_t a, std::uint32_t i) override {
        const auto original=std::bit_cast<std::int32_t>(ActorDamageAccessors::GetWord344(a, i, *this));
#ifdef PAL4_MOD_COMBAT
        if(i==3u && a==kAttacker && registry.Kind(attacker)==CombatActorKind::player &&
           playerAttackOverlay>0 && original<=INT32_MAX-playerAttackOverlay)
            return original+playerAttackOverlay;
#endif
        return original;
    }
    std::int32_t ActorBonus(std::uint32_t a, std::uint32_t i) override {
        return std::bit_cast<std::int32_t>(ActorDamageAccessors::GetWord392(a, i, *this));
    }
    std::int32_t ActorElement(std::uint32_t a, std::uint32_t i) override {
        return std::bit_cast<std::int32_t>(ActorDamageAccessors::GetWord464(a, i, *this));
    }
    double ActorDamageFactor(std::uint32_t a, std::uint32_t i) override {
        return ActorDamageAccessors::GetFloat584(a, static_cast<std::int32_t>(i), *this);
    }
    double ActorTargetFactor(std::uint32_t a, std::uint32_t i) override {
        return ActorDamageAccessors::GetFloat604(a, std::bit_cast<std::int32_t>(i), *this);
    }
    double DefenderSecondaryFactor(std::uint32_t a, std::uint32_t i) override {
        return ActorDamageAccessors::GetFloat416(a, static_cast<std::int32_t>(i), *this);
    }
    double DefenderReduction(std::uint32_t a, std::uint32_t i) override {
        return ActorDamageAccessors::GetFloat440(a, static_cast<std::int32_t>(i), *this);
    }
    double HalfValue(std::uint32_t, std::uint32_t) override {
        return CombatDamageConstants::HalfValue();
    }
    void WriteWord(std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat damage"); }
    void WriteByte(std::uint32_t, std::uint8_t) override { throw std::logic_error("read-only Combat damage"); }
    std::int32_t CallIntGet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat damage"); }
    std::int32_t CallIntSet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::int32_t) override { throw std::logic_error("read-only Combat damage"); }
    double CallFloatGet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat damage"); }
    std::int32_t CallFloatSet(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("read-only Combat damage"); }
};

CombatNormalAttackProbability::CombatNormalAttackProbability(
    CombatActorRegistry& r, const CombatFormulaCatalog& f,
    CombatSkillSystemOwner& s, IPhysicalDamageProvider* physical)
    : impl_(std::make_unique<Impl>(r, f, s)) { impl_->physical = physical; }
CombatNormalAttackProbability::~CombatNormalAttackProbability() = default;
IPhysicalDamageProvider* CombatNormalAttackProbability::PhysicalProvider() const noexcept {
    return impl_->physical;
}
bool CombatNormalAttackProbability::CheckHit(std::uint32_t a, std::uint32_t t) {
    Impl::Scope scope(*impl_, a, t);
    return CombatProbabilityCalculator::CheckHit(kAttacker, kTarget, *impl_);
}
bool CombatNormalAttackProbability::CheckFloatProperty(std::uint32_t a, std::uint32_t t) {
    Impl::Scope scope(*impl_, a, t);
    return CombatProbabilityCalculator::CheckFloatProperty(kAttacker, kTarget, *impl_);
}
bool CombatNormalAttackProbability::CheckDodge(std::uint32_t a, std::uint32_t t, float extra) {
    Impl::Scope scope(*impl_, a, t);
    return CombatProbabilityCalculator::CheckDodge(kAttacker, kTarget, extra, *impl_);
}
CombatDamagePair CombatNormalAttackProbability::Calculate(std::uint32_t a, std::uint32_t t, bool skip) {
    Impl::Scope scope(*impl_, a, t);
#ifdef PAL4_MOD_COMBAT
    CombatDamagePair result;
    if(impl_->physical) {
        const auto input = CapturePhysicalInput(kAttacker, kTarget, skip, *impl_);
        result = impl_->physical->Evaluate(input);
        if (!std::isfinite(result.main) || !std::isfinite(result.secondary))
            throw std::runtime_error("Non-finite physical damage");
    } else {
        (void)CombatNormalDamageCalculator::Calculate(result, kAttacker, kTarget, skip, *impl_);
    }
#else
    CombatDamagePair result;
    (void)CombatNormalDamageCalculator::Calculate(result, kAttacker, kTarget, skip, *impl_);
#endif
    return result;
}
CombatDamagePair CombatNormalAttackProbability::CalculateExtended(std::uint32_t a, std::uint32_t t, bool skip) {
    Impl::Scope scope(*impl_, a, t); CombatDamagePair result;
    (void)CombatNormalDamageCalculator::CalculateExtended(result, kAttacker, kTarget, skip, *impl_);
    return result;
}
}
