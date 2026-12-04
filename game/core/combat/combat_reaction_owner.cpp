#include "core/combat/combat_reaction_owner.h"

#include "core/characters/actor_direction_tasks.h"
#include "core/characters/actor_manager_attack_events.h"
#include "core/combat/combat_global_strings.h"
#include "core/combat/combat_status_tasks.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_actor_event_dispatcher.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kActorAddressBase = 0x20000000u;
constexpr std::uint32_t kTaskAddress = 0x30000000u;
constexpr std::uint32_t kAddressStride = 0x1000u;

std::uint32_t ActorAddress(std::uint32_t id) {
    if (!id || id > (std::numeric_limits<std::uint32_t>::max() -
                     kActorAddressBase) / kAddressStride)
        throw std::overflow_error("Combat reaction actor address exhausted");
    return kActorAddressBase + id * kAddressStride;
}

}

struct CombatReactionOwner::Impl final {
    struct Action final {
        std::uint32_t target{};
        CombatActorRegistry::Lease actor_lease;
        CombatActorRegistry::Lease target_lease;
        bool hit{}, busy{};
        Action(std::uint32_t t, CombatActorRegistry::Lease a,
               CombatActorRegistry::Lease b)
            : target(t), actor_lease(std::move(a)), target_lease(std::move(b)) {}
    };

    CombatActorRegistry& registry;
    CombatSkillExecution& execution;
    CombatActorActionEvents& action_events;
    ICombatActorEventDispatcher& stats;
    PlaybackResolver playback;
    PrepareMotion prepare_motion;
    std::map<std::uint32_t, Action> actions;
    bool closed{};

    Impl(CombatActorRegistry& actors, CombatSkillExecution& skill_execution,
         CombatActorActionEvents& events, ICombatActorEventDispatcher& statistics,
         PlaybackResolver resolve, PrepareMotion prepare)
        : registry(actors), execution(skill_execution), action_events(events),
          stats(statistics), playback(std::move(resolve)), prepare_motion(std::move(prepare)) {
        if (!playback) throw std::invalid_argument("Combat reaction playback resolver is missing");
    }

    void Live() const {
        if (closed) throw std::logic_error("Combat reaction owner is closed");
    }

    ActorPlayback& Playback(std::uint32_t actor) {
        if (!registry.Contains(actor)) throw std::out_of_range("unknown Combat reaction actor");
        auto& current = playback(actor);
        std::string_view expected;
        if (registry.Kind(actor) == CombatActorKind::player) {
            expected = registry.Player(actor).RequestedModel();
        } else {
            const auto* value = registry.Monster(actor).BaseProperties().Find("MA_MODEL");
            if (!value || !std::holds_alternative<std::string>(*value))
                throw std::logic_error("Combat reaction Monster model name is absent");
            expected = std::get<std::string>(*value);
        }
        if (current.ModelName() != expected)
            throw std::logic_error("Combat reaction playback belongs to another model");
        return current;
    }

    CombatPropertyChainOwner& Property(std::uint32_t actor) {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat reaction actor");
        return execution.Property(actor);
    }

    void StateChanged(std::uint32_t actor, std::uint32_t state) {
        if (state > 7u) throw std::out_of_range("Combat reaction facet state");
        action_events.SetState(actor,state,true);
    }

    void RunFendOffTask(std::uint32_t actor, std::uint32_t target) {
        const auto source_address = ActorAddress(actor);
        const auto target_address = ActorAddress(target);
        class Runtime final : public ICombatStatusActorRuntime {
        public:
            Impl& owner;
            std::uint32_t task_actor, task_target;
            Runtime(Impl& p, std::uint32_t a, std::uint32_t t)
                : owner(p), task_actor(a), task_target(t) {}
            std::uint32_t ReadWord(std::uint32_t address) override {
                if (address == kTaskAddress + 60u) return task_actor;
                if (address == kTaskAddress + 64u) return task_target;
                throw std::out_of_range("Combat FendOff task word");
            }
            void CallActor(std::uint32_t actor_address, std::uint32_t slot,
                           std::uint32_t target_address) override {
                if (slot != 508u || actor_address != task_actor ||
                    target_address != task_target)
                    throw std::invalid_argument("Combat FendOff actor callback identity");
                owner.Notify(actor_address, target_address);
            }
        } runtime(*this, source_address, target_address);
        (void)CombatStatusTasks::FendOff(kTaskAddress, runtime);
    }

    void Notify(std::uint32_t actor_address, std::uint32_t target_address) {
        class Runtime final : public IActorManagerAttackEventRuntime {
        public:
            Impl& owner;
            std::uint32_t actor_address, target_address;
            std::uint32_t actor_id;
            Runtime(Impl& p, std::uint32_t a, std::uint32_t t)
                : owner(p), actor_address(a), target_address(t),
                  actor_id(a >= kActorAddressBase
                      ? (a - kActorAddressBase) / kAddressStride : 0u) {
                if (actor_id == 0u || ActorAddress(actor_id) != actor_address ||
                    !owner.registry.Contains(actor_id))
                    throw std::invalid_argument("Combat FendOff source address identity");
            }
            std::uint32_t ReadWord(std::uint32_t address) override {
                if (address == actor_address + 800u)
                    return owner.Property(actor_id).PropertyRoot();
                throw std::out_of_range("Combat FendOff property address");
            }
            void Dispatch(std::string_view event,
                          std::span<const std::uint32_t> payload,
                          std::uint32_t mode) override {
                if (event != "ae_fend_offed" || mode != 1u || payload.size() != 2u ||
                    payload[0] != actor_address + 716u || payload[1] != target_address)
                    throw std::invalid_argument("Combat FendOff event payload");
                const auto target_id = (target_address - kActorAddressBase) / kAddressStride;
                if (!target_id || ActorAddress(target_id) != target_address ||
                    !owner.registry.Contains(target_id))
                    throw std::invalid_argument("Combat FendOff target address identity");
                (void)owner.stats.DispatchActorEvent(event, actor_id, target_id);
            }
            void InvokeProperty(std::uint32_t property, std::uint32_t slot,
                                std::uint32_t receiver, std::uint32_t first,
                                std::uint32_t second) override {
                auto& chain=owner.Property(actor_id);
                if (property != chain.PropertyRoot() || slot != 60u ||
                    receiver != actor_address || first != target_address || second != 0u)
                    throw std::invalid_argument("Combat FendOff property callback");
                const std::array arguments{chain.ActorImage(),target_address};
                (void)chain.Forward60(actor_id,arguments);
            }
        } runtime(*this, actor_address, target_address);
        ActorManagerAttackEvents::FendOffed(actor_address, target_address, runtime);
    }

    void Prepare(std::uint32_t actor) {
        const auto actor_address = ActorAddress(actor);
        class Runtime final : public IActorPrepareStateRuntime {
        public:
            Impl& owner;
            std::uint32_t actor_address;
            Runtime(Impl& p, std::uint32_t a) : owner(p), actor_address(a) {}
            std::uint32_t ReadWord(std::uint32_t address) override {
                if (address == kTaskAddress + 60u) return actor_address;
                throw std::out_of_range("Combat prepare task word");
            }
            void SetPrepareState(std::uint32_t actor_address,
                                 std::uint32_t state) override {
                if (actor_address != this->actor_address || state != 1u)
                    throw std::invalid_argument("Combat prepare state callback");
                const auto actor=(actor_address - kActorAddressBase) / kAddressStride;
                if (owner.prepare_motion) { owner.prepare_motion(actor,state); return; }
                auto& playback = owner.Playback(
                    actor);
                if (!playback.SelectCaseInsensitive(CombatGlobalStrings::kDefaultAnimation))
                    throw std::logic_error("Combat model lacks original prepare animation");
                owner.StateChanged(actor,state);
            }
        } runtime(*this, actor_address);
        (void)ChangeToPrepareActionTask::Process(kTaskAddress, runtime);
    }

};

CombatReactionOwner::CombatReactionOwner(CombatActorRegistry& registry,
    CombatSkillExecution& execution, CombatActorActionEvents& events,
    ICombatActorEventDispatcher& stats, PlaybackResolver playback, PrepareMotion prepare)
    : impl_(std::make_unique<Impl>(registry, execution, events, stats, std::move(playback),std::move(prepare))) {}

CombatReactionOwner::~CombatReactionOwner()=default;
void CombatReactionOwner::BeginFendOff(std::uint32_t actor, std::uint32_t target) {
    auto& p = *impl_; p.Live();
    if (p.actions.contains(actor)) throw std::logic_error("Combat FendOff already active for actor");
    if (!p.registry.Contains(actor) || !p.registry.Contains(target))
        throw std::out_of_range("unknown Combat FendOff participant");
    auto actor_lease = p.registry.Retain(actor);
    auto target_lease = p.registry.Retain(target);
    auto [it, inserted] = p.actions.try_emplace(actor, target,
        std::move(actor_lease), std::move(target_lease));
    if (!inserted) throw std::logic_error("Combat FendOff action ownership collision");
    try {
        (void)p.Playback(target).SelectCaseInsensitive(
            CombatGlobalStrings::kFendOffAnimation);
    } catch (...) {
        p.actions.erase(it);
        throw;
    }
}

void CombatReactionOwner::ProcessFendOffImpact(std::uint32_t actor) {
    auto& p=*impl_;p.Live();
    const auto found=p.actions.find(actor);
    if(found==p.actions.end())throw std::out_of_range("unknown Combat FendOff action");
    if(found->second.busy || found->second.hit)
        throw std::logic_error("Combat FendOff impact already active or processed");
    found->second.hit=true;found->second.busy=true;
    struct Reset final{bool& value;~Reset(){value=false;}} reset{found->second.busy};
    p.RunFendOffTask(actor,found->second.target);
}

void CombatReactionOwner::ProcessFendOffImpact(std::uint32_t actor,std::uint32_t target) {
    auto& p=*impl_;p.Live();
    auto source_lease=p.registry.Retain(actor);
    auto target_lease=p.registry.Retain(target);
    p.RunFendOffTask(actor,target);
}

void CombatReactionOwner::EndFendOff(std::uint32_t actor) {
    auto& p = *impl_; p.Live();
    const auto found = p.actions.find(actor);
    if (found == p.actions.end()) throw std::out_of_range("unknown Combat FendOff action");
    if (found->second.busy) throw std::logic_error("cannot retire an active FendOff callback");
    p.actions.erase(found);
}

void CombatReactionOwner::PrepareAction(std::uint32_t actor) {
    impl_->Live(); impl_->Prepare(actor);
}

void CombatReactionOwner::FendOffed(std::uint32_t actor, std::uint32_t target) {
    auto& p = *impl_; p.Live();
    if (!p.registry.Contains(actor) || !p.registry.Contains(target))
        throw std::out_of_range("unknown Combat FendOff notification participant");
    p.Notify(ActorAddress(actor), ActorAddress(target));
}

void CombatReactionOwner::Close() {
    auto& p = *impl_; if (p.closed) return;
    if (!p.actions.empty()) throw std::logic_error("Combat FendOff actions remain active");
    p.closed = true;
}

std::size_t CombatReactionOwner::ActiveCount() const noexcept {
    return impl_->actions.size();
}

} // namespace pal4::portable
