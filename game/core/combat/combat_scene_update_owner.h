#pragma once

#include "core/combat/combat_scene_update.h"
#include "core/combat/combat_system_update.h"

#include <optional>

namespace pal4::portable {

class ICombatSceneUpdateHost {
public:
    virtual ~ICombatSceneUpdateHost() = default;
    virtual void UpdateCombatUi(double) = 0;
    virtual void CleanupCombatScriptCache() = 0;
    // 58AFD0 writes CombatResult only for Scene return. Copy its value at
    // this boundary: the application may drain the transition after Update.
    virtual void RequestCombatTransition(std::uint32_t next_state,
                                         std::optional<bool> won) = 0;
};

class CombatSceneUpdateOwner final : public ICombatSceneUpdateServices {
public:
    CombatSceneUpdateOwner(std::uint32_t owner, std::uint32_t quick_end_seed,
                           CombatSystemFrameState&, ICombatSystemFrameUpdateServices&,
                           ICombatSceneUpdateHost&);

public:
    float FrameScale() const override;
private:
    void AdvanceCombat(float) override;
    void UpdateUI(double) override;
    std::uint32_t State() override;
    bool Alternate() override;
    std::uint32_t Result() override;
    void CleanupScriptCache() override;
    std::uint32_t ConstructXmlDocument() override;
    std::uint32_t DestroyXmlDocument(std::uint32_t) override;
    void WriteResult(std::uint32_t, std::uint32_t, bool) override;
    void Transition(std::uint32_t, std::uint32_t) override;

    struct Outcome {
        std::optional<bool> won;
    };
    void RequireOutcome(std::uint32_t) const;
    std::uint32_t owner_, quick_end_seed_;
    CombatSystemFrameState& state_;
    ICombatSystemFrameUpdateServices& frame_;
    ICombatSceneUpdateHost& host_;
    std::optional<Outcome> outcome_;
};

} // namespace pal4::portable
