#pragma once

#include "core/combat/combat_prepare_event_owner.h"
#include "core/effects/effect_playback.h"
#include "core/session/gameplay_crt_random.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace pal4::portable {

// The four original CombatSystem words are a separate live-owner capability;
// CombatSystemFrameState does not contain these settings.
class ICombatPrepareSettings {
public:
    virtual ~ICombatPrepareSettings() = default;
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t ReadWord(std::uint32_t offset) = 0;
    [[nodiscard]] virtual std::optional<std::string> ResolveEffectName(
        std::uint32_t logical_name) = 0;
};

// Bridges original 53CF20 effect/text/random calls to an explicitly selected
// Combat EffectPlayback group and the shared game CRT owner. The caller must
// advance this EffectPlayback from Combat's timed-effect phase and forward its
// matching zero-count effect completion to CombatPrepareEventOwner::EffectEnded.
// It must not be the unrelated ChapterHost scene effect group.
class CombatPreparePlaybackServices final : public ICombatPrepareServices {
public:
    CombatPreparePlaybackServices(std::uint32_t logical_actor_manager,
        EffectPlayback&, GameplayCrtRandom&, ICombatPrepareSettings&);
    ~CombatPreparePlaybackServices() override;
    CombatPreparePlaybackServices(const CombatPreparePlaybackServices&)=delete;
    CombatPreparePlaybackServices& operator=(const CombatPreparePlaybackServices&)=delete;

    // Keep the event owner alive until UnbindCompletion.
    void BindCompletion(CombatPrepareEventOwner&);
    void UnbindCompletion() noexcept;

    [[nodiscard]] bool Available() const noexcept override;
    [[nodiscard]] bool UsesEffects(const EffectPlayback& effects) const noexcept { return &effects_==&effects; }
    [[nodiscard]] std::uint32_t ReadCombatWord(std::uint32_t offset) override;
    [[nodiscard]] pal4::ActorManagerEffectHandle CreateEffect(
        std::uint32_t manager, std::uint32_t name, std::uint32_t position,
        std::uint32_t mode, std::uint32_t flags) override;
    void ResetTemporaryEffect(pal4::ActorManagerEffectHandle&) override;
    [[nodiscard]] std::uint32_t CreateText(std::uint32_t literal) override;
    void ReleaseText(std::uint32_t text) override;
    [[nodiscard]] std::uint32_t RandomIndex(std::uint32_t count) override;
    [[nodiscard]] bool EffectStillActive(
        pal4::ActorManagerEffectHandle handle) override;

private:
    [[nodiscard]] static std::optional<std::string_view> LiteralName(
        std::uint32_t literal) noexcept;

    std::uint32_t manager_;
    EffectPlayback& effects_;
    GameplayCrtRandom& random_;
    ICombatPrepareSettings& settings_;
};
} // namespace pal4::portable
