#include "core/combat/combat_prepare_playback_services.h"

#include "core/characters/actor_manager_combat_prepare.h"

#include <stdexcept>
#include <utility>

namespace pal4::portable {

CombatPreparePlaybackServices::CombatPreparePlaybackServices(
    std::uint32_t manager, EffectPlayback& effects, GameplayCrtRandom& random,
    ICombatPrepareSettings& settings)
    : manager_(manager), effects_(effects), random_(random), settings_(settings) {
    if (!manager_)
        throw std::invalid_argument("Combat prepare playback requires a logical manager token");
}

bool CombatPreparePlaybackServices::Available() const noexcept {
    return settings_.Available();
}

CombatPreparePlaybackServices::~CombatPreparePlaybackServices() { UnbindCompletion(); }

void CombatPreparePlaybackServices::BindCompletion(CombatPrepareEventOwner& owner) {
    effects_.BindFinishListener(this, [&owner](EffectPlayback::Handle effect, std::int32_t count) {
        (void)owner.EffectEnded({effect.id, effect.system}, static_cast<std::uint32_t>(count));
    });
}

void CombatPreparePlaybackServices::UnbindCompletion() noexcept {
    effects_.UnbindFinishListener(this);
}

std::uint32_t CombatPreparePlaybackServices::ReadCombatWord(
    std::uint32_t offset) {
    if (offset != 472u && offset != 476u && offset != 488u && offset != 492u)
        throw std::out_of_range("Combat prepare setting offset is not owned");
    if (!settings_.Available())
        throw std::logic_error("Combat prepare setting owner is unavailable");
    return settings_.ReadWord(offset);
}

pal4::ActorManagerEffectHandle CombatPreparePlaybackServices::CreateEffect(
    std::uint32_t manager, std::uint32_t name, std::uint32_t position,
    std::uint32_t mode, std::uint32_t flags) {
    if (manager != manager_ || position != pal4::ActorManagerCombatPrepare::kPosition ||
        mode != 1u || flags != 0u)
        throw std::invalid_argument("Combat prepare effect creation parameters differ");

    std::string resource;
    if (const auto literal = LiteralName(name)) {
        resource.assign(*literal);
    } else {
        if (!settings_.Available())
            throw std::logic_error("Combat prepare custom effect name owner is unavailable");
        auto resolved = settings_.ResolveEffectName(name);
        if (!resolved)
            throw std::out_of_range("Combat prepare custom effect name token is unknown");
        resource = std::move(*resolved);
    }
    if (resource.empty())
        throw std::logic_error("Combat prepare selected the original empty effect name");

    const auto handle = effects_.CreateAt(resource, {0.0f, 1.0f, 1.0f}, 1, false);
    if (!handle.system || handle.id == 0xffffffffu || !effects_.Contains(handle))
        throw std::runtime_error("Combat prepare effect did not enter the selected Combat group");
    return {handle.id, handle.system};
}

void CombatPreparePlaybackServices::ResetTemporaryEffect(
    pal4::ActorManagerEffectHandle& handle) {
    handle = {0xffffffffu, 0u};
}

std::uint32_t CombatPreparePlaybackServices::CreateText(
    std::uint32_t literal) {
    if (!LiteralName(literal))
        throw std::out_of_range("Combat prepare text literal is not original-backed");
    // These are immutable original effect-name literals, used as IDs rather
    // than as host addresses. No string allocation or pointer payload is needed.
    return literal;
}

void CombatPreparePlaybackServices::ReleaseText(std::uint32_t text) {
    if (!LiteralName(text))
        throw std::out_of_range("Combat prepare text token is not original-backed");
}

std::uint32_t CombatPreparePlaybackServices::RandomIndex(std::uint32_t count) {
    if (!count) throw std::invalid_argument("Combat prepare random range is empty");
    return static_cast<std::uint32_t>(random_.Next15(CrtRandomSite::game)) % count;
}

bool CombatPreparePlaybackServices::EffectStillActive(
    const pal4::ActorManagerEffectHandle handle) {
    if (!handle.owner || handle.id == 0xffffffffu) return false;
    return effects_.Contains({handle.id, handle.owner});
}

std::optional<std::string_view> CombatPreparePlaybackServices::LiteralName(
    const std::uint32_t literal) noexcept {
    switch (literal) {
    case pal4::ActorManagerCombatPrepare::kEmptyText: return std::string_view{};
    case 0x8b6784u: return "CA9";
    case 0x8b677cu: return "CA10";
    case 0x8b6774u: return "CA11";
    case 0x8b6770u: return "CA1";
    case 0x8b676cu: return "CA2";
    case 0x8b6768u: return "CA3";
    case 0x8b6764u: return "CA4";
    case 0x8b6760u: return "CA5";
    case 0x8b6788u: return "CA47";
    default: return std::nullopt;
    }
}

} // namespace pal4::portable
