#include "ui/game/quantity_spinner.h"
#include <utility>

namespace pal4::portable {
QuantitySpinner::QuantitySpinner(Callbacks callbacks)
    : callbacks_(std::move(callbacks)) {}

void QuantitySpinner::SetRange(std::int32_t minimum, std::int32_t maximum) {
    // Preserve ListboxSpinnerItem::SetRange, including its direction gate.
    state_.maximum = maximum;
    state_.minimum = minimum;
    SetValue(state_.value);
}
void QuantitySpinner::SetValue(std::int32_t value) {
    UpdateNumericSpinnerValue(value, *this);
}
void QuantitySpinner::Click(SpinnerDirection direction) {
    const auto delta = direction == SpinnerDirection::increase ? 1u : 0xffffffffu;
    SetValue(std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(state_.value) + delta));
    // The original selects the row even when the directional value gate rejects
    // the update. Mouse hit testing may suppress a disabled button upstream.
    if (callbacks_.select) callbacks_.select();
}
bool QuantitySpinner::Disabled(SpinnerDirection direction) {
    return !(direction == SpinnerDirection::increase
        ? state_.increase_enabled : state_.decrease_enabled);
}
void QuantitySpinner::Enabled(SpinnerDirection direction, bool enabled) {
    (direction == SpinnerDirection::increase
        ? state_.increase_enabled : state_.decrease_enabled) = enabled;
}
void QuantitySpinner::Changed() {
    if (callbacks_.changed) callbacks_.changed();
}
}
