#pragma once

#include "core/combat/combat_scene_frame.h"
#include "core/combat/combat_system_update.h"

#include <cstdint>

namespace pal4::portable {

// Optional capability used by the lifecycle bridge for scoped frame tokens.
// Legacy runtimes can continue implementing only ICombatSceneFrameRuntime.
class ICombatSceneFrameBinding {
public:
    virtual ~ICombatSceneFrameBinding() = default;
    virtual void BindFrame(std::uint32_t frame_token) = 0;
    virtual void ClearFrame() noexcept = 0;
};

// Resolves the one frame token passed to the original 0x58af70 routine.
// Implementations must reject tokens that are not live frame objects.
class ICombatSceneFrameWordSource {
public:
    virtual ~ICombatSceneFrameWordSource() = default;
    [[nodiscard]] virtual std::uint32_t ReadFrameWord(
        std::uint32_t frame_token) = 0;
};

// The application owns this service and its manager. Processing is delegated
// to the existing arena frame owner, which must outlive this adapter.
class ICombatArenaFrameProcessor {
public:
    virtual ~ICombatArenaFrameProcessor() = default;
    [[nodiscard]] virtual std::uint32_t ManagerToken() const = 0;
    virtual void ProcessFrame(std::uint32_t manager_token,
                              std::uint32_t frame_value) = 0;
};

// Address adapter for the reconstructed 0x58af70 algorithm. Scheduler state,
// frame data and arena processing remain borrowed from their live owners.
class CombatSceneFrameRuntime final : public ICombatSceneFrameRuntime,
                                      public ICombatSceneFrameBinding {
public:
    CombatSceneFrameRuntime(std::uint32_t combat_system_token,
                            CombatSystemFrameState& state,
                            ICombatSceneFrameWordSource& frame_source,
                            ICombatArenaFrameProcessor& arena);

    // Bind the original frame token immediately before Render. Tokens cannot
    // alias the combat system or arena manager.
    void BindFrame(std::uint32_t frame_token) override;
    void ClearFrame() noexcept override;

    [[nodiscard]] std::uint32_t ReadWord(std::uint32_t address) override;
    [[nodiscard]] std::uint32_t CombatSystem() override;
    [[nodiscard]] bool IsCombatSystemInactive(
        std::uint32_t system) override;
    [[nodiscard]] std::uint32_t ArenaManager() override;
    void ProcessArenaFrame(std::uint32_t manager,
                           std::uint32_t frame_value) override;

private:
    std::uint32_t combat_system_token_;
    std::uint32_t arena_manager_token_;
    std::uint32_t frame_token_{};
    CombatSystemFrameState& state_;
    ICombatSceneFrameWordSource& frame_source_;
    ICombatArenaFrameProcessor& arena_;
};

}  // namespace pal4::portable
