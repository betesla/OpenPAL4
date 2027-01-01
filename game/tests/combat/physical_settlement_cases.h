#pragma once

#include "core/combat/normal_attack_effects.h"
#include <array>
#include <stdexcept>

namespace pal4::portable::physical_cases {

inline void require(bool condition) {
    if (!condition) throw std::runtime_error("physical HP/reflect/secondary settlement mismatch");
}

// Only the observations and signed damage pair are controlled. Production
// ApplyDamage still decides which actor is written, when and how often.
struct Runtime final : INormalAttackEffectRuntime {
    static constexpr std::uint32_t source = 1, selected = 2, secondary = 3, task = 100;
    std::array<int, 4> hp{0, 70, 210, 26};
    std::array<unsigned, 4> writes{};
    NormalAttackDamage pair{-26.875f, -5.875f};
    bool allowed = true, block_reflect = false;
    unsigned evaluations{}, source_events{}, target_events{}, wounded{}, unchanged{}, states{};
    std::uint32_t victim{};

    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address == task + 64) return selected;
        require(address == task + 60);
        return source;
    }
    std::uint8_t ReadByte(std::uint32_t address) override { require(address == task + 73); return 1; }
    float ReadFloat(std::uint32_t address) override { require(address == task + 68); return .5f; }
    std::uint8_t ActorReady(std::uint32_t id) override { victim = id; return 1; }
    NormalAttackDamage CalculateDamage(std::uint32_t a, std::uint32_t t, std::uint8_t mode,
                                       NormalAttackDamageKind kind) override {
        require(a == source && t == victim && mode == 1 && kind == NormalAttackDamageKind::Physical);
        ++evaluations;
        return pair;
    }
    void NotifyAttacker(std::uint32_t a, std::uint32_t t, NormalAttackDamageKind kind) override {
        require(a == source && t == victim && kind == NormalAttackDamageKind::Physical);
        ++source_events;
    }
    void NotifyTarget(std::uint32_t t, std::uint32_t a) override {
        require(a == source && t == victim);
        ++target_events;
    }
    std::int32_t Value7(std::uint32_t id) override { return hp.at(id); }
    bool HasProperty12(std::uint32_t id) override { require(id == victim); return allowed; }
    std::int32_t FloatToInt(float value) override { return static_cast<std::int32_t>(value); }
    void AddAttackHealth(std::uint32_t a, std::uint32_t t, std::int32_t delta) override {
        require(a == source && t == victim);
        hp.at(t) += delta;
        ++writes.at(t);
    }
    void AddValue7(std::uint32_t id, std::int32_t delta) override {
        require(id == source);
        hp.at(id) += delta;
        ++writes.at(id);
    }
    bool BlocksReflectedDamage(std::uint32_t id) override { require(id == source); return block_reflect; }
    void TransferScaledMetric(std::uint32_t a, std::uint32_t t, float scale) override {
        require(a == source && t == victim && scale == .5f);
    }
    void NotifyCombatState(std::uint32_t, std::uint32_t, std::uint32_t) override { ++states; }
    std::uint8_t CombatWounded(std::uint32_t t, std::uint32_t a) override {
        require(t == victim && a == source);
        ++wounded;
        return 1;
    }
    std::uint8_t UnchangedTarget(std::uint32_t t, std::uint32_t a) override {
        require(t == victim && a == source);
        ++unchanged;
        return 1;
    }
    std::uint32_t TargetState(std::uint32_t) override { throw std::logic_error("unexpected state"); }
    std::uint8_t RegisterFendOff(std::uint32_t, std::uint32_t) override { throw std::logic_error("unexpected fend"); }
    std::uint8_t RegisterMiss(std::uint32_t, std::uint32_t) override { throw std::logic_error("unexpected miss"); }

    void hit(std::uint32_t id) {
        require(NormalAttackEffects::Attack(task, id, *this) == 1);
        require(evaluations == 1 && source_events == 1 && target_events == 1 && states == 4);
    }
};

inline void run() {
    using R = Runtime;
    R reflected;
    reflected.hit(R::selected);
    require(reflected.hp[R::selected] == 184 && reflected.hp[R::source] == 65 &&
            reflected.writes[R::selected] == 1 && reflected.writes[R::source] == 1 && reflected.wounded == 1);

    R lethal;
    lethal.hit(R::secondary);
    require(lethal.hp[R::selected] == 210 && lethal.hp[R::secondary] == 0 && lethal.hp[R::source] == 70 &&
            lethal.writes[R::secondary] == 1 && !lethal.writes[R::selected] && !lethal.writes[R::source] &&
            lethal.wounded == 1);

    R ranged;
    ranged.block_reflect = true;
    ranged.hit(R::selected);
    require(ranged.hp[R::selected] == 184 && !ranged.writes[R::source]);
    for (bool blocked : {false, true}) {
        R no_damage;
        no_damage.allowed = !blocked;
        if (!blocked) no_damage.pair.target = -.9f; // truncated to zero before the HP write
        no_damage.hit(R::selected);
        require(!no_damage.writes[R::selected] && !no_damage.writes[R::source] &&
                !no_damage.wounded && no_damage.unchanged == 1);
    }
}
} // namespace pal4::portable::physical_cases
