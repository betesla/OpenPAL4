#include "core/combat/combat_start_input_callback_provider.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pal4::portable;

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

template <class Action>
void Reject(Action&& action) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    Check(rejected, "invalid combat input callback operation was accepted");
}

struct Hover final : ICombatStartHoverInputOwner {
    bool available{true};
    bool installed{};
    bool closed{};
    CombatPointerRayInput received{};
    std::vector<std::string>& order;

    explicit Hover(std::vector<std::string>& events) : order(events) {}
    bool Available() const noexcept override { return available && !closed; }
    void Install() override {
        Check(Available() && !installed, "hover install precondition failed");
        installed = true;
        order.emplace_back("hover-install");
    }
    bool Installed() const noexcept override { return installed && !closed; }
    void Close() override {
        Check(installed, "hover close without installation");
        installed = false;
        closed = true;
        order.emplace_back("hover-close");
    }
    std::uint32_t DispatchHover(const CombatPointerRayInput& input) override {
        Check(Installed(), "hover dispatch outside installation");
        received = input;
        return 0x36u;
    }
};

struct Hook final : ICombatPointerCommandDispatchHook {
    bool available{true};
    bool installed{};
    bool fail_after_install{};
    ICombatStartHoverInputOwner* hover{};
    Callback callback;
    Callback saved_callback;
    std::vector<std::string>& order;

    explicit Hook(std::vector<std::string>& events) : order(events) {}
    bool Available() const noexcept override { return available; }
    void Install(Callback value) override {
        Check(Available() && !installed && bool(value), "platform hook install precondition failed");
        Check(hover && hover->Installed(), "platform hook installed before hover callback");
        callback = std::move(value);
        saved_callback = callback;
        installed = true;
        order.emplace_back("hook-install");
        if (fail_after_install) throw std::runtime_error("simulated partial hook install");
    }
    bool Installed() const noexcept override { return installed; }
    void Uninstall() override {
        Check(installed, "platform hook uninstall without installation");
        Check(hover && hover->Installed(), "hover callback closed before platform hook");
        installed = false;
        callback = {};
        order.emplace_back("hook-close");
    }
    std::uint32_t Dispatch(const CombatPointerRayInput& input) {
        if (!installed || !callback) throw std::logic_error("platform hook is not installed");
        return callback(input);
    }
};

CombatPointerRayInput Sample() {
    return {{0.25f, 0.75f}, {1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};
}

void InstallsDispatchesAndRestores() {
    std::vector<std::string> order;
    Hover hover(order);
    Hook hook(order);
    hook.hover = &hover;
    CombatStartInputCallbackProvider provider(hover, hook);

    Check(provider.Available() && !provider.Installed(),
          "live host hook and hover owner should make Ready callback available");
    provider.Install();
    Check(provider.Installed() && provider.Available() && order ==
              (std::vector<std::string>{"hover-install", "hook-install"}),
          "Ready callback must install hover before its platform event hook");

    const auto input = Sample();
    Check(hook.Dispatch(input) == 0x36u && hover.received.normalized_screen == input.normalized_screen &&
              hover.received.ray_start == input.ray_start &&
              hover.received.ray_end == input.ray_end,
          "platform pointer and active-camera ray must reach CombatTargetInputOwner");

    const auto retained = hook.saved_callback;
    provider.Close();
    Check(!provider.Installed() && order ==
              (std::vector<std::string>{"hover-install", "hook-install", "hook-close", "hover-close"}),
          "close must detach platform dispatch before restoring the render callback");
    Reject([&] { static_cast<void>(retained(input)); });
    provider.Close();
}

void UnavailableAndFailureRollback() {
    std::vector<std::string> order;
    Hover hover(order);
    Hook hook(order);
    hook.hover = &hover;
    CombatStartInputCallbackProvider provider(hover, hook);

    hook.available = false;
    Check(!provider.Available(), "missing platform command hook must block Ready");
    Reject([&] { provider.Install(); });
    hook.available = true;
    hook.fail_after_install = true;
    Reject([&] { provider.Install(); });
    Check(!hook.Installed() && !hover.Installed() &&
              order == (std::vector<std::string>{"hover-install", "hook-install",
                                                 "hook-close", "hover-close"}),
          "partial platform hook install must restore both callback layers");
    Check(!provider.Available(), "failed install provider is retired fail-closed");
}

void InputOwnerUnavailabilityBlocksReady() {
    std::vector<std::string> order;
    Hover hover(order);
    Hook hook(order);
    hook.hover = &hover;
    CombatStartInputCallbackProvider provider(hover, hook);
    hover.available = false;
    Check(!provider.Available(), "missing CombatTargetInputOwner must block Ready");
}
}  // namespace

int main() {
    try {
        InstallsDispatchesAndRestores();
        UnavailableAndFailureRollback();
        InputOwnerUnavailabilityBlocksReady();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "CombatStart input callback provider lifecycle passed\n";
}
