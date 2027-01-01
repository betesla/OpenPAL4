#include "core/combat/physical_input.h"
#include "core/mods/rule.h"
#include <utility>

#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::mods {
namespace {
using U = std::uint32_t;
constexpr U attacker = 0x1000u, defender = 0x2000u;

// Two independent instances start from the same seed. Compare both the
// getter/argument transcript and the output: a cached read can change RNG
// order even if a particular pair happens to round to the same damage.
struct Fixture final : ICombatNormalDamageRuntime {
    enum Op : U { word, stat, bonus, element, damage, target, secondary,
                  reduction, factor, sample, half };
    std::vector<std::array<U, 3>> reads;
    U draws{};
    U seed{};
    std::mt19937 rng;
    bool halved{};
    int defense{};
    int flat{};

    explicit Fixture(U n) : seed(n), rng(n), halved(n % 2 == 1) {}

    int between(int lo, int hi) {
        return lo + static_cast<int>(rng() % static_cast<U>(hi - lo + 1));
    }
    U ReadWord(U address) override {
        reads.push_back({word, address, 0});
        if (address == defender + 340u) return seed % 5u;
        if (address == defender + 660u) return halved ? 1u : 0u;
        throw std::logic_error("unknown physical word");
    }
    std::int32_t ActorStat(U a, U i) override {
        reads.push_back({stat, a, i});
        if (seed == 0) return i == 3u ? 90 : i == 4u ? defense : 0;
        return between(0, seed % 11 == 0 ? 40000000 : 1000);
    }
    std::int32_t ActorBonus(U a, U i) override {
        reads.push_back({bonus, a, i});
        return seed ? between(-80, 120) : i == 0 ? flat : 0;
    }
    std::int32_t ActorElement(U a, U i) override {
        reads.push_back({element, a, i});
        return seed ? between(-50, 100) : 0;
    }
    double ActorDamageFactor(U a, U i) override {
        reads.push_back({damage, a, i});
        return seed ? between(0, 330) / 137.0 : 1.0;
    }
    double ActorTargetFactor(U a, U i) override {
        reads.push_back({target, a, i});
        return seed ? between(0, 240) / 107.0 : 1.0;
    }
    double DefenderSecondaryFactor(U a, U i) override {
        reads.push_back({secondary, a, i});
        return seed ? between(-10, 70) / 73.0 : 0.25;
    }
    double DefenderReduction(U a, U i) override {
        reads.push_back({reduction, a, i});
        return seed ? between(-12, 115) / 113.0 : 0.0;
    }
    U GameDatabase() override { throw std::logic_error("unexpected GameDatabase"); }
    float FloatArrayElement(U, U) override { throw std::logic_error("unexpected array"); }
    float DatabaseFactor(U i) override {
        reads.push_back({factor, i, 0});
        return seed ? static_cast<float>(between(5, 200)) / 100.0f : 1.0f;
    }
    U RandomNumber() override {
        reads.push_back({sample, draws++, 0});
        if (seed == 1) return draws % 2 ? 4000000999u : 0u;
        return static_cast<U>(rng());
    }
    double HalfValue(U a, U d) override {
        reads.push_back({half, a, d});
        return seed ? between(1, 5) / 7.0 : 0.5;
    }
};

void equal_bits(const std::string& label, CombatDamagePair expected, CombatDamagePair actual) {
    auto check = [&](const char* field, float a, float b) {
        const auto x = std::bit_cast<U>(a), y = std::bit_cast<U>(b);
        if (x != y)
            throw std::runtime_error(label + ": " + field + " expected bits " +
                                     std::to_string(x) + ", got " + std::to_string(y));
    };
    check("main", expected.main, actual.main);
    check("secondary", expected.secondary, actual.secondary);
}
}  // namespace

// Matching values alone could hide different catalog reads or a second draw.
void CheckRuleVectors(bool overrideMagic) {
    if(!rules::bound("pal4.rules.damage"))throw std::runtime_error("missing damage service");
    using Formula=CombatNormalDamageCalculator;
    for(U i=0;i<256;++i){
        Fixture original(i),modded(i);
        auto run=[&](auto fn,const std::string& label,bool changed=false) {
            CombatDamagePair base{},actual{};
            const auto saved=std::exchange(rules::dispatch,{});
            auto* expectedPtr=fn(base,original);
            rules::dispatch=saved;
            auto* ptr=fn(actual,modded);
            if(ptr!=&actual || expectedPtr!=&base || original.draws!=modded.draws ||
               original.reads!=modded.reads || original.rng!=modded.rng)
                throw std::runtime_error(label+": alias, transcript or draw mismatch");
            if(changed)base.main=-77.0f;
            equal_bits(label+" seed "+std::to_string(i),base,actual);
        };
        run([&](auto& out,auto& rt){return Formula::CalculateExtended(out,attacker,defender,i%3==0,rt);},"extended");
        const float power=(static_cast<int>(i)-16)/49.0f;
        run([&](auto& out,auto& rt){return Formula::CalculateSkill(out,attacker,defender,i%5,power,rt);},"skill");
        run([&](auto& out,auto& rt){return Formula::CalculateMagic(out,attacker,defender,power,rt);},"magic",overrideMagic);
    }
}

void CheckPhysicalVectors(const std::function<CombatDamagePair(const PhysicalInput&)>& evaluate) {
    auto run = [&](const std::string& label, Fixture source, bool skip) {
        auto oracle = source;
        CombatDamagePair expected;
        (void)CombatNormalDamageCalculator::Calculate(expected, attacker, defender, skip, oracle);
        const auto input = CapturePhysicalInput(attacker, defender, skip, source);
        if (source.draws != 6u || source.reads != oracle.reads ||
            input.apply_half != (source.halved && !skip))
            throw std::runtime_error(label + ": physical capture order or draw count changed");
        const auto actual = evaluate(input);
        equal_bits(label, expected, actual);
        return actual;
    };

    Fixture fixed(0);
    fixed.halved = true;
    equal_bits("half", {-45.0f, -22.5f}, run("half", fixed, false));
    equal_bits("skip", {-90.0f, -22.5f}, run("skip", fixed, true));
    fixed.defense = 100;
    equal_bits("clamp", {-0.0f, -0.0f}, run("clamp", fixed, false));
    fixed.flat = -7;
    equal_bits("healing", {7.0f, -0.0f}, run("healing", fixed, false));
    for (U seed = 1; seed <= 512; ++seed)
        run("physical seed " + std::to_string(seed), Fixture(seed), seed % 3 == 0);
}

}  // namespace pal4::mods
