#include "core/combat/configuration_binding.h"

#include <stdexcept>

namespace pal4::portable {

ChapterCombatConfigurationBinding::ChapterCombatConfigurationBinding(
    NativeScriptCombatConfig& configuration)
    : configuration_(configuration) {}

void ChapterCombatConfigurationBinding::Bind(ICombatConfigurationState& owner) {
    if (owner_)
        throw std::logic_error("Combat System configuration tail already bound");
    configuration_.Bind(owner);
    owner_ = &owner;
}

void ChapterCombatConfigurationBinding::Unbind(ICombatConfigurationState& owner) {
    if (owner_ != &owner)
        throw std::logic_error("Combat System configuration tail owner mismatch");

    // Preserve any values the live System tail changed before returning to
    // process-owned script storage.
    const auto snapshot = owner.Snapshot();
    configuration_.Unbind();
    configuration_.ApplyConfiguration(snapshot);
    owner_ = nullptr;
}

void ChapterCombatConfigurationBinding::Unbind() {
    if (!owner_) return;
    Unbind(*owner_);
}

bool ChapterCombatConfigurationBinding::IsBound() const noexcept {
    return owner_ != nullptr;
}

void ChapterCombatConfigurationBinding::SetCombatProperty110(std::uint32_t value) {
    configuration_.SetCombatProperty110(value);
}

}  // namespace pal4::portable
