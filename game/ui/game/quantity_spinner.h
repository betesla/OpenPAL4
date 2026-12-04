#pragma once
#include "ui/game/numeric_spinner_value.h"
#include <functional>
#include <string>

namespace pal4::portable {
struct QuantitySpinnerState {
    std::int32_t value{}, minimum{}, maximum{};
    bool decrease_enabled{true}, increase_enabled{true}, dimmed{};
    std::string text;
};

// Callbacks are synchronous. The page controller owns row identity and repeat
// timers; the UI backend owns pointer capture, geometry, images and rendering.
// No inventory, price, legacy window identity or event address crosses this API.
class QuantitySpinner final : private INumericSpinnerValueRuntime {
public:
    struct Callbacks {
        std::function<void()> changed;
        std::function<void()> select;
    };
    explicit QuantitySpinner(Callbacks callbacks = {});
    const QuantitySpinnerState& State() const noexcept { return state_; }
    void SetRange(std::int32_t minimum, std::int32_t maximum);
    void SetValue(std::int32_t);
    void Click(SpinnerDirection);
    // As in the original list item, this is appearance metadata. The update
    // operation applies the button override after the synchronous callback.
    void SetDimmed(bool dimmed) noexcept { state_.dimmed = dimmed; }
private:
    QuantitySpinnerState state_;
    Callbacks callbacks_;
    std::int32_t Current() override { return state_.value; }
    void Current(std::int32_t value) override { state_.value = value; }
    std::int32_t Minimum() override { return state_.minimum; }
    std::int32_t Maximum() override { return state_.maximum; }
    bool HasButton(SpinnerDirection) override { return true; }
    bool Disabled(SpinnerDirection direction) override;
    void Enabled(SpinnerDirection direction, bool enabled) override;
    void ItemText(const std::string& text) override { state_.text = text; }
    void ValueText(const std::string&) override {}
    void Changed() override;
    bool ItemDisabled() override { return state_.dimmed; }
};
}
