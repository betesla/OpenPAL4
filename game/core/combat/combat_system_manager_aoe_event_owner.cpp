#include "core/combat/combat_system_manager_aoe_event_owner.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"

#include <stdexcept>

namespace pal4::portable {
struct CombatSystemManagerAoEEventOwner::Impl final {
    std::uint32_t manager;
    pal4::NativeScriptEventRouter& router;
    pal4::ISystemManagerAoERuntime& runtime;
    std::uint32_t prepare_subscription{}, start_subscription{};
    unsigned dispatch_depth{};
    bool closed{};

    Impl(std::uint32_t owner, pal4::NativeScriptEventRouter& events,
         pal4::ISystemManagerAoERuntime& services)
        : manager(owner), router(events), runtime(services) {
        if (!manager)
            throw std::invalid_argument("Combat SystemManager AoE requires a logical manager owner");
        const auto prepare_key = router.Key("combat_prepare");
        const auto start_key = router.Key("combat_start");
        prepare_subscription = router.Subscribe(prepare_key, 3u,
            [this](std::uint32_t payload) { Distribute(payload); });
        try {
            start_subscription = router.Subscribe(start_key, 3u,
                [this](std::uint32_t) { InvokeManager(); });
        } catch (...) {
            (void)router.Unsubscribe(prepare_subscription);
            prepare_subscription = 0u;
            throw;
        }
    }

    struct DispatchScope final {
        unsigned& depth;
        explicit DispatchScope(unsigned& value) : depth(value) { ++depth; }
        ~DispatchScope() { --depth; }
    };

    void RequireLive() const {
        if (closed)
            throw std::logic_error("Combat SystemManager AoE event owner is closed");
    }

    void Distribute(std::uint32_t payload) {
        RequireLive();
        DispatchScope scope(dispatch_depth);
        auto* payload_context = dynamic_cast<ICombatSystemManagerAoEPayloadContext*>(&runtime);
        if (payload_context) payload_context->BeginPreparePayload(payload);
        struct PayloadScope final {
            ICombatSystemManagerAoEPayloadContext* context;
            ~PayloadScope() { if (context) context->EndPreparePayload(); }
        } payload_scope{payload_context};
        // combat_prepare's mode-3 callback is the original rate-distribution
        // phase. The runtime resolves its logical payload token to StartType.
        (void)pal4::SystemManagerAoE::Distribute(manager, payload, runtime);
    }

    void InvokeManager() {
        RequireLive();
        DispatchScope scope(dispatch_depth);
        // combat_start's mode-3 callback is the original virtual-slot +4
        // dispatch. The event payload is intentionally unused by that thunk.
        (void)pal4::SystemManagerAoE::InvokeManager(manager, runtime);
    }

    void Close() {
        if (closed) return;
        if (dispatch_depth)
            throw std::logic_error("Combat SystemManager AoE cannot close during event dispatch");
        if (!router.SubscriptionMatches(prepare_subscription, "combat_prepare", 3u) ||
            !router.SubscriptionMatches(start_subscription, "combat_start", 3u))
            throw std::logic_error("Combat SystemManager AoE subscription was retired externally");
        if (!router.Unsubscribe(prepare_subscription))
            throw std::logic_error("Combat prepare AoE subscription retirement failed");
        prepare_subscription = 0u;
        if (!router.Unsubscribe(start_subscription))
            throw std::logic_error("Combat start AoE subscription retirement failed");
        start_subscription = 0u;
        closed = true;
    }
};

CombatSystemManagerAoEEventOwner::CombatSystemManagerAoEEventOwner(
    std::uint32_t manager, pal4::NativeScriptEventRouter& router,
    pal4::ISystemManagerAoERuntime& runtime)
    : impl_(std::make_unique<Impl>(manager, router, runtime)) {}

CombatSystemManagerAoEEventOwner::~CombatSystemManagerAoEEventOwner() {
    if (!impl_ || impl_->closed) return;
    try { impl_->Close(); }
    catch (...) { std::terminate(); }
}

void CombatSystemManagerAoEEventOwner::Close() { impl_->Close(); }
bool CombatSystemManagerAoEEventOwner::Bound() const noexcept {
    return impl_ && !impl_->closed && impl_->prepare_subscription && impl_->start_subscription;
}
std::uint32_t CombatSystemManagerAoEEventOwner::PrepareSubscription() const noexcept {
    return impl_ ? impl_->prepare_subscription : 0u;
}
std::uint32_t CombatSystemManagerAoEEventOwner::StartSubscription() const noexcept {
    return impl_ ? impl_->start_subscription : 0u;
}
} // namespace pal4::portable
