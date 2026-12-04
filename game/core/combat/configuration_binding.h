#pragma once

#include "core/scripting/native_script_combat_config.h"

#include <cstdint>

namespace pal4::portable {

// Bridges the process-owned script configuration to a platform's actual
// Combat System tail owner. The owner is borrowed and must be unbound before
// its storage is retired.
class ChapterCombatConfigurationBinding final {
public:
    explicit ChapterCombatConfigurationBinding(NativeScriptCombatConfig&);
    ChapterCombatConfigurationBinding(const ChapterCombatConfigurationBinding&) = delete;
    ChapterCombatConfigurationBinding& operator=(const ChapterCombatConfigurationBinding&) = delete;

    void Bind(ICombatConfigurationState& owner);
    void Unbind(ICombatConfigurationState& owner);
    void Unbind();
    [[nodiscard]] bool IsBound() const noexcept;
    [[nodiscard]] bool UsesConfiguration(const ICombatConfigurationState& configuration) const noexcept {
        return &configuration_ == &configuration;
    }
    void SetCombatProperty110(std::uint32_t value);

private:
    NativeScriptCombatConfig& configuration_;
    ICombatConfigurationState* owner_{};
};

}  // namespace pal4::portable
