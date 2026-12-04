#include "core/combat/combat_prepare_event_owner.h"

#include "core/scripting/native_script_event_router.h"
#include "core/characters/actor_manager_effect_events.h"
#include "core/objects/object_memory.h"

#include <bit>
#include <exception>
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {

class CombatPrepareEventOwner::Impl final :
    public pal4::IActorManagerCombatPrepareRuntime {
    std::uint32_t combat;
    std::uint32_t manager;
    std::uint32_t router_token;
    CombatSystemFrameState& frame;
    pal4::NativeScriptEventRouter& router;
    std::uint32_t combat_start_subscription;
    ICombatPrepareServices& services;
    std::map<std::uint32_t, std::int32_t> commands;
    std::uint32_t next_payload{0x70000000u};
    std::uint32_t prepare_subscription{};
    bool busy{}, closed{}, waiting_effect{};
    pal4::ActorManagerEffectHandle prepare_effect{0xffffffffu,0u};
    ObjectMemory* manager_memory{};

public:
    Impl(std::uint32_t system, std::uint32_t actor_manager,
         std::uint32_t router_handle, CombatSystemFrameState& state,
         pal4::NativeScriptEventRouter& events,
         std::uint32_t start_subscription, ICombatPrepareServices& prepare_services)
        : combat(system), manager(actor_manager), router_token(router_handle),
          frame(state), router(events),
          combat_start_subscription(start_subscription), services(prepare_services) {
        if (!combat || !manager || !router_token || !combat_start_subscription)
            throw std::invalid_argument("Combat prepare event requires logical owners");
        if (!router.SubscriptionMatches(combat_start_subscription,
                                        "combat_start", 3u))
            throw std::logic_error("Combat prepare requires the live mode-3 SystemManager start consumer");
        prepare_subscription = router.Subscribe(router.Key("combat_prepare"), 1u,
            [this](std::uint32_t payload) { Handle(payload); });
    }

    ~Impl() {
        try { Close(); } catch (...) { std::terminate(); }
    }

    std::uint32_t Subscription() const noexcept { return prepare_subscription; }
    pal4::NativeScriptEventRouter& Router() noexcept { return router; }

    void BindManagerStorage(ObjectMemory& memory) {
        if(closed || busy || waiting_effect || !commands.empty() || manager_memory)
            throw std::logic_error("Combat prepare manager storage cannot be bound now");
        if(memory.ReadDword(manager+384u)!=0xffffffffu || memory.ReadDword(manager+388u)!=0u)
            throw std::logic_error("Combat prepare manager handle is already occupied");
        if(memory.ReadDword(manager+304u) || memory.ReadDword(manager+308u))
            throw std::logic_error("Combat prepare manager event slot is already occupied");
        memory.WriteDword(manager+304u,prepare_subscription);
        memory.WriteDword(manager+308u,router.Key("combat_prepare"));
        manager_memory=&memory;
    }

    pal4::ActorManagerEffectHandle PrepareEffect() const {
        return manager_memory?pal4::ActorManagerEffectHandle{manager_memory->ReadDword(manager+384u),manager_memory->ReadDword(manager+388u)}:prepare_effect;
    }

    std::uint32_t Publish(std::int32_t start_type) {
        if (closed || busy) throw std::logic_error("Combat prepare payload owner is unavailable");
        if (!next_payload) throw std::overflow_error("Combat prepare payload token space exhausted");
        const auto token = next_payload++;
        commands.emplace(token, start_type);
        return token;
    }

    void Release(std::uint32_t token) {
        if (busy || commands.erase(token) != 1u)
            throw std::logic_error("invalid Combat prepare payload retirement");
    }

    std::int32_t ResolveStartType(std::uint32_t token) const {
        const auto command = commands.find(token);
        if (closed || command == commands.end())
            throw std::invalid_argument("foreign or expired Combat prepare payload");
        return command->second;
    }

    void Close() {
        if (closed) return;
        if (busy || !commands.empty())
            throw std::logic_error("Combat prepare payloads are still borrowed");
        if(manager_memory && (manager_memory->ReadDword(manager+304u)!=prepare_subscription ||
           manager_memory->ReadDword(manager+308u)!=router.Key("combat_prepare")))
            throw std::logic_error("Combat prepare manager event slot changed");
        if (prepare_subscription && !router.Unsubscribe(prepare_subscription))
            throw std::logic_error("Combat prepare subscription was retired externally");
        if(manager_memory){manager_memory->WriteDword(manager+304u,0u);manager_memory->WriteDword(manager+308u,0u);manager_memory=nullptr;}
        prepare_subscription = 0u;
        closed = true;
    }

    std::uint32_t ReadWord(std::uint32_t address) override {
        if (const auto command = commands.find(address); command != commands.end())
            return std::bit_cast<std::uint32_t>(command->second);
        if (address == pal4::ActorManagerCombatPrepare::kCombatStartKey)
            return router.Key("combat_start");
        if (address == combat + 472u || address == combat + 476u ||
            address == combat + 488u || address == combat + 492u)
            return services.ReadCombatWord(address - combat);
        if (address == combat + 508u) return frame.phase;
        throw std::out_of_range("Combat prepare read has no portable owner");
    }

    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        if (address == manager + 384u || address == manager + 388u) {
            if(manager_memory)manager_memory->WriteDword(address,value);
            else if(address==manager+384u)prepare_effect.id=value;
            else prepare_effect.owner=value;
            return;
        }
        if (address != combat + 508u || value != 2u)
            throw std::out_of_range("Combat prepare write has no portable owner");
        frame.phase = value;
        waiting_effect = false;
    }

    std::uint32_t CombatSystem() override { return combat; }

    bool CombatInactive(std::uint32_t owner) override {
        if (owner != combat) throw std::invalid_argument("foreign Combat prepare state owner");
        return frame.inactive != 0u;
    }

    pal4::ActorManagerEffectHandle CreateEffect(
        std::uint32_t owner, std::uint32_t name, std::uint32_t position,
        std::uint32_t mode, std::uint32_t flags) override {
        RequireServices();
        if (owner != manager) throw std::invalid_argument("foreign Combat prepare manager");
        return services.CreateEffect(owner, name, position, mode, flags);
    }

    void ResetTemporaryEffect(pal4::ActorManagerEffectHandle& handle) override {
        RequireServices();
        services.ResetTemporaryEffect(handle);
    }

    std::uint32_t CreateText(std::uint32_t literal) override {
        RequireServices();
        return services.CreateText(literal);
    }

    void ReleaseText(std::uint32_t text) override {
        RequireServices();
        services.ReleaseText(text);
    }

    std::uint32_t RandomIndex(std::uint32_t count) override {
        RequireServices();
        return services.RandomIndex(count);
    }

    bool EffectStillActive(std::uint32_t handle) override {
        RequireServices();
        if (handle != manager + 384u)
            throw std::invalid_argument("foreign Combat prepare effect handle");
        waiting_effect = services.EffectStillActive(PrepareEffect());
        return waiting_effect;
    }

    std::uint32_t EventRouter() override { return router_token; }

    std::uint32_t DispatchAddress(std::uint32_t owner, std::uint32_t key,
        std::uint32_t payload, std::uint32_t mode) override {
        if (owner != router_token || key != router.Key("combat_start") ||
            mode != 1u || !commands.contains(payload) ||
            !router.SubscriptionMatches(combat_start_subscription, "combat_start", 3u))
            throw std::logic_error("Combat prepare continuation is not bound");
        return router.Dispatch("combat_start", payload);
    }

    std::uint32_t DispatchByte(std::uint32_t owner, std::uint32_t key,
        std::uint8_t payload, std::uint32_t mode) override {
        if (owner != router_token || key != router.Key("combat_start") || mode != 1u ||
            !router.SubscriptionMatches(combat_start_subscription, "combat_start", 3u))
            throw std::logic_error("Combat prepare byte continuation is not bound");
        return router.Dispatch("combat_start", payload);
    }

    bool EffectEnded(pal4::ActorManagerEffectHandle handle, std::uint32_t count) {
        if (closed || busy) throw std::logic_error("Combat prepare completion unavailable");
        const auto expected=PrepareEffect();
        if (!waiting_effect || !pal4::ActorManagerEffectEvents::CompletesCombatPreparation(
                expected.id, expected.owner, handle.id, handle.owner, count))
            return false;
        if (frame.phase != 1u || !router.SubscriptionMatches(
                combat_start_subscription, "combat_start", 3u))
            throw std::logic_error("Combat preparation effect lost its start continuation");
        waiting_effect = false;
        frame.phase = 2u;
        (void)router.Dispatch("combat_start", 0u);
        return true;
    }

private:
    void RequireServices() const {
        if (!services.Available())
            throw std::logic_error("active combat_prepare requires actual effect/text/random services");
    }

    void Handle(std::uint32_t payload) {
        if (closed || busy) throw std::logic_error("Combat prepare event reentered or closed");
        if (waiting_effect) throw std::logic_error("Combat preparation effect is still active");
        if (!commands.contains(payload))
            throw std::invalid_argument("combat_prepare received a foreign logical payload");
        if (frame.inactive == 0u && !services.Available())
            throw std::logic_error("active combat_prepare requires actual effect/text/random services");
        struct Guard final {
            bool& busy;
            explicit Guard(bool& value) : busy(value) { busy = true; }
            ~Guard() { busy = false; }
        } guard(busy);
        static_cast<void>(pal4::ActorManagerCombatPrepare::Handle(
            manager, payload, *this));
    }
};

CombatPrepareEventOwner::CombatPrepareEventOwner(
    std::uint32_t combat, std::uint32_t manager, std::uint32_t router,
    CombatSystemFrameState& frame, pal4::NativeScriptEventRouter& events,
    std::uint32_t combat_start_subscription, ICombatPrepareServices& services)
    : impl_(std::make_unique<Impl>(combat, manager, router, frame, events,
                                  combat_start_subscription, services)) {}

CombatPrepareEventOwner::~CombatPrepareEventOwner() = default;
bool CombatPrepareEventOwner::EffectEnded(pal4::ActorManagerEffectHandle handle, std::uint32_t count) {
    return impl_->EffectEnded(handle, count);
}
void CombatPrepareEventOwner::BindManagerStorage(ObjectMemory& memory){impl_->BindManagerStorage(memory);}

void CombatPrepareEventOwner::Close() { impl_->Close(); }
std::uint32_t CombatPrepareEventOwner::Subscription() const noexcept {
    return impl_->Subscription();
}
pal4::NativeScriptEventRouter& CombatPrepareEventOwner::Router() noexcept {
    return impl_->Router();
}
std::uint32_t CombatPrepareEventOwner::Publish(std::int32_t start_type) {
    return impl_->Publish(start_type);
}
void CombatPrepareEventOwner::Release(std::uint32_t token) {
    impl_->Release(token);
}

std::int32_t CombatPrepareEventOwner::ResolveStartType(std::uint32_t token) const {
    return impl_->ResolveStartType(token);
}
} // namespace pal4::portable
