#pragma once
#include <bit>
#include <cstdint>
#include <string>

namespace pal4 {
enum class SpinnerDirection { decrease, increase };

// The value operation shared by the original window adapter and modern views.
// Accessors deliberately preserve the original read/write/callback ordering;
// a callback may inspect or modify the owner before its disabled override.
class INumericSpinnerValueRuntime {
public:
    virtual ~INumericSpinnerValueRuntime() = default;
    virtual std::int32_t Current() = 0;
    virtual void Current(std::int32_t) = 0;
    virtual std::int32_t Minimum() = 0;
    virtual std::int32_t Maximum() = 0;
    virtual bool HasButton(SpinnerDirection) = 0;
    virtual bool Disabled(SpinnerDirection) = 0;
    virtual void Enabled(SpinnerDirection, bool) = 0;
    virtual void ItemText(const std::string&) = 0;
    virtual void ValueText(const std::string&) = 0;
    virtual void Changed() = 0;
    virtual bool ItemDisabled() = 0;
};

// Original NumericSpinner::UpdateValue (0x4B1550), with window identities and
// object offsets confined to its caller's adapter. This is the sole algorithm.
inline void UpdateNumericSpinnerValue(std::int32_t value,
                                     INumericSpinnerValueRuntime& runtime) {
    const auto difference = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(value) -
        static_cast<std::uint32_t>(runtime.Current()));
    const auto direction = difference > 0 ? SpinnerDirection::increase
                                         : SpinnerDirection::decrease;
    if (runtime.HasButton(direction) && runtime.Disabled(direction)) return;

    const auto maximum = runtime.Maximum();
    runtime.Current(value);
    if (value > maximum) runtime.Current(maximum);
    const auto minimum = runtime.Minimum();
    if (runtime.Current() < minimum) runtime.Current(minimum);
    const auto result = runtime.Current();
    const auto text = std::to_string(result);
    runtime.ItemText(text);
    runtime.ValueText(text);
    if (runtime.HasButton(SpinnerDirection::decrease))
        runtime.Enabled(SpinnerDirection::decrease, result != minimum);
    if (runtime.HasButton(SpinnerDirection::increase))
        runtime.Enabled(SpinnerDirection::increase, result != maximum);
    runtime.Changed();
    if (runtime.ItemDisabled()) {
        if (runtime.HasButton(SpinnerDirection::increase))
            runtime.Enabled(SpinnerDirection::increase, false);
        if (runtime.HasButton(SpinnerDirection::decrease))
            runtime.Enabled(SpinnerDirection::decrease, false);
    }
}
}
