#include "core/combat/prepare_settings.h"

#include "core/combat/configuration_binding.h"
#include "core/combat/scripts.h"

#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kCameraNameToken = 0xf1000001u;
constexpr std::uint32_t kGroundCameraNameToken = 0xf1000002u;
}

ChapterCombatPrepareSettings::ChapterCombatPrepareSettings(
    ChapterCombatScripts& scripts, ChapterCombatConfigurationBinding& binding)
    : scripts_(scripts), binding_(binding) {}

bool ChapterCombatPrepareSettings::Available() const noexcept {
    return binding_.IsBound();
}

std::string ChapterCombatPrepareSettings::ReadText(std::uint32_t record_offset) {
    if (!Available())
        throw std::logic_error("Combat prepare configuration is not live");
    if (record_offset != 468u && record_offset != 484u)
        throw std::out_of_range("Combat prepare text record is not owned");
    auto& configuration = scripts_.Configuration();
    const auto combat = configuration.CombatSystem();
    if (combat > std::numeric_limits<std::uint32_t>::max() - record_offset)
        throw std::overflow_error("Combat prepare text address overflow");
    return configuration.ReadTextProperty(combat + record_offset).value;
}

std::uint32_t ChapterCombatPrepareSettings::ReadWord(std::uint32_t offset) {
    if (!Available())
        throw std::logic_error("Combat prepare configuration is not live");
    switch (offset) {
    case 472u: return ReadText(468u).empty() ? 0u : kCameraNameToken;
    case 476u: {
        const auto text = ReadText(468u);
        if (text.size() > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("Combat camera name is too long");
        return static_cast<std::uint32_t>(text.size());
    }
    case 488u: return ReadText(484u).empty() ? 0u : kGroundCameraNameToken;
    case 492u: {
        const auto text = ReadText(484u);
        if (text.size() > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("Combat ground-camera name is too long");
        return static_cast<std::uint32_t>(text.size());
    }
    default: throw std::out_of_range("Combat prepare setting offset is not owned");
    }
}

std::optional<std::string> ChapterCombatPrepareSettings::ResolveEffectName(
    std::uint32_t logical_name) {
    switch (logical_name) {
    case kCameraNameToken: return ReadText(468u);
    case kGroundCameraNameToken: return ReadText(484u);
    default: return std::nullopt;
    }
}
} // namespace pal4::portable
