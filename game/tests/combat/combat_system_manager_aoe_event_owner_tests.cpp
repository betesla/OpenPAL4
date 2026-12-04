#include "core/combat/combat_system_manager_aoe_event_owner.h"
#include "core/combat/combat_system_manager_aoe_runtime.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using pal4::portable::CombatSystemManagerAoEEventOwner;

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

class Services final : public pal4::ISystemManagerAoERuntime,
                       public pal4::portable::ICombatSystemManagerAoEPayloadContext {
public:
    static constexpr std::uint32_t manager = 0x1000u;
    static constexpr std::uint32_t array = 0x2000u;
    static constexpr std::uint32_t payload = 0x7000u;
    std::array<std::uint32_t, 2> actors{0x4000u, 0x4004u};
    std::array<float, 2> rates{2.0f, 1.0f};
    std::array<float, 2> properties{};
    std::array<std::uint32_t, 2> groups{1u, 2u};
    std::vector<std::string> order;
    std::vector<std::uint32_t> released_order;
    std::array<std::uint32_t, 3> random{250u, 500u, 500u};
    std::size_t random_index{};
    std::uint32_t resolved_group{};
    unsigned slot4_calls{};
    bool payload_active{};
    bool payload_ended{};

    void BeginPreparePayload(std::uint32_t token) override {
        Check(!payload_active && token == payload, "invalid StartType payload context begin");
        payload_active = true;
        order.emplace_back("bind-start-type");
    }
    void EndPreparePayload() noexcept override {
        payload_active = false;
        payload_ended = true;
    }

    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address == manager + 112u) return array;
        if (address == manager + 116u) return array + 8u;
        if (address == payload) {
            Check(payload_active, "StartType token read outside its scoped context");
            order.emplace_back("resolve-start-type");
            resolved_group = 1u;
            return resolved_group;
        }
        if (address >= array && address < array + 8u && !(address & 3u))
            return actors[(address - array) / 4u];
        throw std::out_of_range("foreign logical SystemManager word");
    }

    float ObjectRate(std::uint32_t object) override {
        order.emplace_back("object-rate");
        return rates.at(object == actors[0] ? 0u : 1u);
    }
    void SetObjectProperty(std::uint32_t object, float value) override {
        order.emplace_back("set-object-property");
        properties.at(object == actors[0] ? 0u : 1u) = value;
    }
    float GameDbFloat(std::uint32_t index) override {
        if (index == 24u) return 0.25f;
        if (index == 25u) return 0.75f;
        throw std::out_of_range("unexpected AoE GameDB float");
    }
    std::uint32_t RandomNumber() override {
        if (random_index >= random.size()) throw std::out_of_range("AoE RNG exhausted");
        return random[random_index++];
    }
    std::uint32_t ObjectGroup(std::uint32_t object) override {
        return groups.at(object == actors[0] ? 0u : 1u);
    }
    void FinalizeManager(std::uint32_t owner) override {
        Check(owner == manager, "AoE finalized a foreign manager");
        order.emplace_back("finalize-manager");
        InvokeManagerSlot4(owner);
    }
    std::uint32_t ReleaseOrdered(const std::vector<std::uint32_t>& objects) override {
        released_order = objects;
        order.emplace_back("release-ordered");
        return 0u;
    }
    std::uint32_t InvokeManagerSlot4(std::uint32_t owner) override {
        Check(owner == manager, "AoE invoked a foreign manager slot");
        ++slot4_calls;
        order.emplace_back("manager-slot4");
        return 0u;
    }
};

void ModeThreeAoECallbacksOwnTheSharedFirstPhase() {
    pal4::NativeScriptEventRouter router;
    const auto prepare_key = router.Key("combat_prepare");
    const auto start_key = router.Key("combat_start");
    Services services;
    CombatSystemManagerAoEEventOwner owner(Services::manager, router, services);

    Check(owner.Bound() && owner.PrepareSubscription() && owner.StartSubscription(),
          "mode-3 AoE subscriptions were not installed");
    Check(router.SubscriptionMatches(owner.PrepareSubscription(), "combat_prepare", 3u) &&
              router.SubscriptionMatches(owner.StartSubscription(), "combat_start", 3u) &&
              !router.SubscriptionMatches(owner.PrepareSubscription(), "combat_prepare", 1u) &&
              !router.SubscriptionMatches(owner.StartSubscription(), "combat_start", 1u),
          "AoE owner claimed a mode-1 subscription");

    // The real mode-1 prepare consumer may synchronously dispatch combat_start.
    // This fixture only establishes router order and nested delivery; it is not
    // a production mode-1 callback or a Ready dependency.
    const auto prepare_consumer = router.Subscribe(prepare_key, 1u,
        [&](std::uint32_t) {
            services.order.emplace_back("prepare-mode1");
            (void)router.Dispatch(start_key, 0u);
        });
    Check(router.Dispatch(prepare_key, Services::payload) == 2u,
          "combat_prepare did not reach both the lower-mode callback and AoE owner");
    Check(services.order.size() >= 6u &&
              services.order[0] == "prepare-mode1" &&
              services.order[1] == "manager-slot4" &&
              services.order[2] == "bind-start-type" &&
              services.order[3] == "object-rate" &&
              services.payload_ended && !services.payload_active,
          "mode order or nested combat_start callback differs from the source router");
    Check(services.resolved_group == 1u,
          "combat_prepare payload was not resolved as the original StartType");
    Check(services.slot4_calls == 2u,
          "nested combat_start and AoE finalization did not each invoke manager slot +4");
    Check(services.random_index == services.random.size() &&
              services.released_order == std::vector<std::uint32_t>{services.actors[0], services.actors[1]} &&
              services.properties[0] == 64.0f && services.properties[1] > 0.0f,
          "shared SystemManagerAoE did not resolve the group payload, distribute values and finalize");

    Check(router.Unsubscribe(prepare_consumer), "mode-1 test observer did not retire");
    services.order.clear();
    Check(router.Dispatch(start_key, 0u) == 1u && services.slot4_calls == 3u &&
              services.order == std::vector<std::string>{"manager-slot4"},
          "mode-3 combat_start owner depends on the mode-1 no-op handler");

    owner.Close();
    Check(!owner.Bound() && router.SubscriptionCount() == 0u,
          "AoE owner did not retire both actual mode-3 subscriptions");
    Check(router.Dispatch(prepare_key, Services::payload) == 0u,
          "closed AoE owner still receives combat_prepare");
}
}

int main() {
    try {
        ModeThreeAoECallbacksOwnTheSharedFirstPhase();
        std::cout << "Combat SystemManager AoE event owner contract passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
