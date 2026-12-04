#include "core/characters/actor_manager_combat_actor.h"

namespace pal4 {

std::int32_t ActorManagerCombatActor::RebuildStats(
    const std::uint32_t object,
    IActorManagerCombatStatsRuntime& runtime) {
    const auto storage = runtime.Allocate(12u);
    std::uint32_t damage = 0u;
    try {
        if (storage != 0u) damage = runtime.ConstructDamage(storage);
    } catch (...) {
        runtime.Free(storage);
        throw;
    }

    const auto temporary = runtime.TemporarySlotAddress();
    runtime.WriteByte(temporary, damage ? 1u : 0u);
    runtime.WriteWord(temporary + 4u, damage);
    try {
        (void)ActorManagerOwnedSlot::MoveAssign(object + 796u, temporary,
                                                 runtime);
    } catch (...) {
        (void)ActorManagerOwnedSlot::Destroy(temporary, 0u, runtime);
        throw;
    }
    (void)ActorManagerOwnedSlot::Destroy(temporary, 0u, runtime);

    class Values final : public IActorManagerCombatStatsValuesRuntime {
    public:
        std::uint32_t object;
        IActorManagerCombatStatsRuntime& runtime;
        Values(std::uint32_t o,IActorManagerCombatStatsRuntime& r):object(o),runtime(r) {}
        std::uint32_t Current(std::uint32_t i) override {return runtime.ReadWord(object+544u+4u*i);}
        void CopyBase() override {runtime.CopyBytes(object+340u,object+4u,336u);}
        void ProcessSkills() override {runtime.ProcessSkills(object,1u);}
        void WriteHealth(std::uint32_t v) override {runtime.WriteWord(object+572u,v);}
        std::int32_t Maximum(std::uint32_t i) override {return runtime.DataElement(object+340u,i);}
        std::uint32_t FirstBaseWord() override {return runtime.ReadWord(object+344u);}
        void SetValidated(std::uint32_t i,std::uint32_t v) override {runtime.SetValidatedProperty(object+340u,i,v);}
        std::int32_t UpdateHealth() override {return runtime.UpdateHealthStatus(object);}
    } values(object,runtime);
    return RebuildStatsValues(values);
}

std::int32_t ActorManagerCombatActor::RebuildStatsValues(IActorManagerCombatStatsValuesRuntime& runtime) {
    const auto old_value9 = runtime.Current(9u);
    const auto old_value8 = runtime.Current(8u);
    const auto old_health = runtime.Current(7u);
    runtime.CopyBase();
    runtime.ProcessSkills();

    runtime.WriteHealth(old_health);
    const auto maximum_health = runtime.Maximum(0u);
    if (static_cast<std::int32_t>(old_health) > maximum_health)
        runtime.WriteHealth(
                          static_cast<std::uint32_t>(
                              runtime.Maximum(0u)));
    else if (static_cast<std::int32_t>(old_health) < 0)
        runtime.WriteHealth(0u);

    runtime.SetValidated(9u, old_value9);
    runtime.SetValidated(8u, old_value8);
    const auto current_health = runtime.Current(7u);
    const auto current_maximum_health = runtime.Maximum(0u);
    if (static_cast<std::int32_t>(current_health) > current_maximum_health) {
        runtime.SetValidated(7u,
            static_cast<std::uint32_t>(runtime.Maximum(0u)));
    }
    const auto current_value9 = runtime.Current(9u);
    const auto current_maximum_value9 = runtime.Maximum(2u);
    if (static_cast<std::int32_t>(current_value9) > current_maximum_value9) {
        runtime.SetValidated(9u, runtime.FirstBaseWord());
    }
    return runtime.UpdateHealth();
}

}  // namespace pal4
