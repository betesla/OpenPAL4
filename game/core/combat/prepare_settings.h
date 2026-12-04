#pragma once

#include "core/combat/combat_prepare_playback_services.h"

namespace pal4::portable {
class ChapterCombatConfigurationBinding;
class ChapterCombatScripts;

// Exposes the live camera/ground-camera text views consumed by
// ActorManagerCombatPrepare without publishing native string pointers.
class ChapterCombatPrepareSettings final : public ICombatPrepareSettings {
public:
    ChapterCombatPrepareSettings(ChapterCombatScripts&,
        ChapterCombatConfigurationBinding&);

    [[nodiscard]] bool Available() const noexcept override;
    [[nodiscard]] std::uint32_t ReadWord(std::uint32_t offset) override;
    [[nodiscard]] std::optional<std::string> ResolveEffectName(
        std::uint32_t logical_name) override;

private:
    [[nodiscard]] std::string ReadText(std::uint32_t record_offset);

    ChapterCombatScripts& scripts_;
    ChapterCombatConfigurationBinding& binding_;
};
} // namespace pal4::portable
