#include "ui/game/quantity_spinner.h"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using pal4::portable::QuantitySpinner;
using Direction = pal4::SpinnerDirection;
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
void RangeAndClick() {
    std::vector<std::string> events;
    QuantitySpinner* owner{};
    QuantitySpinner spinner({[&] {
        Check(owner->State().text == std::to_string(owner->State().value),
              "changed sees complete text and value synchronously");
        events.emplace_back("changed");
    }, [&] { events.emplace_back("selected"); }});
    owner = &spinner;
    Check(spinner.State().value == 0 && spinner.State().text.empty() &&
          spinner.State().increase_enabled && spinner.State().decrease_enabled,
          "new row has original pool reset state");
    spinner.SetRange(0, 3);
    Check(events == std::vector<std::string>{"changed"} &&
          !spinner.State().decrease_enabled && spinner.State().increase_enabled,
          "range initialization publishes minimum button state");
    events.clear();
    spinner.Click(Direction::increase);
    Check(spinner.State().value == 1 &&
          events == (std::vector<std::string>{"changed", "selected"}),
          "click changes value before selecting row");
    spinner.SetValue(100);
    Check(spinner.State().value == 3 && !spinner.State().increase_enabled,
          "upper bound clamps and disables increase");
    events.clear();
    spinner.Click(Direction::increase);
    Check(spinner.State().value == 3 &&
          events == std::vector<std::string>{"selected"},
          "blocked increment still selects without changed callback");
    spinner.SetValue(-100);
    Check(spinner.State().value == 0 && !spinner.State().decrease_enabled,
          "lower bound clamps and disables decrease");
    events.clear();
    spinner.SetValue(0);
    Check(events.empty(), "unchanged value uses decrease gate at minimum");
    // Preserve a non-obvious original behavior instead of repairing it in UI:
    // range changes do not reset already-disabled direction buttons first.
    spinner.SetRange(2, 5);
    Check(spinner.State().minimum == 2 && spinner.State().maximum == 5 &&
          spinner.State().value == 0 && events.empty(),
          "range update keeps original disabled-direction early return");
    spinner.SetValue(3);
    Check(spinner.State().value == 3 && spinner.State().decrease_enabled,
          "enabled direction recovers after range change");
}
void CallbackOrdering() {
    QuantitySpinner* owner{};
    unsigned changed{}, selected{};
    bool inspect{}, fail{};
    QuantitySpinner spinner({[&] {
        ++changed;
        if (inspect) {
            Check(owner->State().value == 1 && owner->State().decrease_enabled &&
                  owner->State().increase_enabled,
                  "callback sees buttons before disabled appearance override");
            owner->SetDimmed(true);
        }
        if (fail) throw std::runtime_error("quantity callback failure");
    }, [&] { ++selected; }});
    owner = &spinner;
    spinner.SetRange(0, 3);
    inspect = true;
    spinner.Click(Direction::increase);
    Check(selected == 1 && !spinner.State().increase_enabled &&
          !spinner.State().decrease_enabled,
          "callback's dimmed mutation applies after callback returns");
    const auto before = changed;
    spinner.SetValue(2);
    Check(changed == before && spinner.State().value == 1,
          "disabled override prevents subsequent numeric mutation");

    inspect = false;
    QuantitySpinner throwing({[&] { if (fail) throw std::runtime_error("quantity callback failure"); },
                              [&] { ++selected; }});
    throwing.SetRange(0, 3);
    fail = true;
    bool caught{};
    try { throwing.Click(Direction::increase); }
    catch (const std::runtime_error& e) {
        caught = std::string(e.what()) == "quantity callback failure";
    }
    Check(caught && throwing.State().value == 1 && selected == 1,
          "callback exception propagates after value publication before select");
    fail = false;
    throwing.Click(Direction::increase);
    Check(throwing.State().value == 2 && selected == 2,
          "owner remains usable after callback exception");
}
void SignedWrap() {
    constexpr auto low = std::numeric_limits<std::int32_t>::min();
    constexpr auto high = std::numeric_limits<std::int32_t>::max();
    QuantitySpinner spinner;
    spinner.SetRange(low, high);
    spinner.SetValue(high);
    spinner.Click(Direction::increase);
    Check(spinner.State().value == high,
          "32-bit max increment wraps but direction gate blocks the update");
    spinner.SetValue(low);
    // low - high wraps to +1, so the disabled increase direction rejects it.
    Check(spinner.State().value == high,
          "signed subtraction wrap chooses original disabled direction");
    QuantitySpinner negative;
    negative.SetRange(low, high);
    negative.SetValue(low);
    negative.Click(Direction::decrease);
    Check(negative.State().value == low,
          "32-bit minimum decrement preserves disabled-direction behavior");
}
}
int main() try {
    RangeAndClick();
    CallbackOrdering();
    SignedWrap();
    std::cout << "quantity spinner bounds, synchronous callbacks, exceptions and signed wrap passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
