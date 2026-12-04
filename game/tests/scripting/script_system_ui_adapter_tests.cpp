#include "core/session/game_services.h"
#include "core/scripting/script_system_ui_adapter.h"
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace pal4::portable;
namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct Owner final : IScriptSystemUiOwner {
    std::vector<unsigned> calls;
    bool fail_entry{}, fail_event{};
    void EnterSystem(std::uint32_t state, std::uint32_t flags) override {
        Check(state == 2 && flags == 0, "wrong state operands");
        calls.push_back(1);
        if (fail_entry) throw std::runtime_error("entry failed");
    }
    void DispatchSystemEvent(std::uint32_t descriptor, std::uint32_t selector,
                             std::uint32_t reserved) override {
        Check(descriptor == 0x8a80b8u && reserved == 0, "wrong event operands");
        calls.push_back(selector + 10);
        if (fail_event) throw std::runtime_error("event failed");
    }
};
}
int main() {
    try {
        Owner owner; ScriptSystemUiAdapter adapter(owner);
        for (int i = 0; i <= 6; ++i) {
            owner.calls.clear(); adapter.Open(i);
            Check(owner.calls == std::vector<unsigned>{1u, static_cast<unsigned>(i + 11)}, "entry/event order or selector");
        }
        for (int i : {-1, 7, std::numeric_limits<int>::max()}) { owner.calls.clear(); adapter.Open(i); Check(owner.calls.empty(), "invalid index had effects"); }
        owner.fail_entry = true; owner.calls.clear();
        try { adapter.Open(3); throw std::logic_error("entry failure swallowed"); }
        catch (const std::runtime_error& e) { Check(std::string(e.what()) == "entry failed", "entry error changed"); }
        Check(owner.calls == std::vector<unsigned>{1u}, "event after failed entry");
        owner.fail_entry = false; owner.fail_event = true; owner.calls.clear();
        try { adapter.Open(3); throw std::logic_error("event failure swallowed"); }
        catch (const std::runtime_error& e) { Check(std::string(e.what()) == "event failed", "event error changed"); }
        owner.fail_event = false;

        std::ostringstream trace; GameServices services(trace);
        ScriptCall call{158, 0, {std::int32_t{3}}}; ScriptRequest request{{}, call};
        bool rejected = false; try { (void)services.Invoke(request); } catch (const std::runtime_error&) { rejected = true; }
        Check(rejected, "unbound service succeeded");
        for (int i : {-1, 7, std::numeric_limits<int>::max()}) {
            call.arguments = {std::int32_t{i}};
            const auto invalid = services.Invoke(request);
            Check(!invalid.suspend && std::holds_alternative<std::monostate>(invalid.value), "invalid unbound index did not return normally");
        }
        call.arguments = {std::int32_t{3}};
        services.open_system_ui = [&adapter](std::int32_t index) { adapter.Open(index); };
        owner.calls.clear(); const auto response = services.Invoke(request);
        Check(!response.suspend && std::holds_alternative<std::monostate>(response.value), "service introduced a wait or value");
        Check(owner.calls == std::vector<unsigned>{1u, 14u}, "service did not dispatch Magic selector");
        for (int i : {-1, 7, std::numeric_limits<int>::max()}) {
            call.arguments = {std::int32_t{i}}; owner.calls.clear();
            (void)services.Invoke(request); Check(owner.calls.empty(), "invalid bound index had effects");
        }
        call.arguments = {std::int32_t{3}};
        owner.fail_event = true; rejected = false;
        try { (void)services.Invoke(request); } catch (const std::runtime_error& e) { rejected = std::string(e.what()) == "event failed"; }
        Check(rejected, "service swallowed owner exception"); owner.fail_event = false;
        call.arguments.clear(); rejected = false;
        try { (void)services.Invoke(request); } catch (const std::runtime_error&) { rejected = true; }
        Check(rejected, "invalid arguments accepted");
        std::cout << "script System open adapter passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
