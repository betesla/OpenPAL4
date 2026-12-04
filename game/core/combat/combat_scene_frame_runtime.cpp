#include "core/combat/combat_scene_frame_runtime.h"

#include <stdexcept>
#include <limits>

namespace pal4::portable {

CombatSceneFrameRuntime::CombatSceneFrameRuntime(
    const std::uint32_t combat_system_token, CombatSystemFrameState& state,
    ICombatSceneFrameWordSource& frame_source,
    ICombatArenaFrameProcessor& arena)
    : combat_system_token_(combat_system_token),
      arena_manager_token_(arena.ManagerToken()), state_(state),
      frame_source_(frame_source), arena_(arena) {
    if (combat_system_token_ == 0u ||
        combat_system_token_ > std::numeric_limits<std::uint32_t>::max() - 508u ||
        arena_manager_token_ == 0u || combat_system_token_ == arena_manager_token_ ||
        combat_system_token_ + 508u == arena_manager_token_)
        throw std::invalid_argument("invalid combat or arena owner token");
}

void CombatSceneFrameRuntime::BindFrame(const std::uint32_t frame_token) {
    if (frame_token_ != 0u)
        throw std::logic_error("combat frame is already bound");
    if (frame_token == 0u || frame_token == combat_system_token_ ||
        frame_token == combat_system_token_ + 508u ||
        frame_token == arena_manager_token_)
        throw std::invalid_argument("invalid combat frame token");
    frame_token_ = frame_token;
}

void CombatSceneFrameRuntime::ClearFrame() noexcept { frame_token_ = 0u; }

std::uint32_t CombatSceneFrameRuntime::ReadWord(const std::uint32_t address) {
    if (frame_token_ != 0u && address == frame_token_)
        return frame_source_.ReadFrameWord(frame_token_);
    if (address == combat_system_token_ + 508u)
        return state_.phase;
    throw std::out_of_range("combat scene frame read is outside bound owners");
}

std::uint32_t CombatSceneFrameRuntime::CombatSystem() {
    return combat_system_token_;
}

bool CombatSceneFrameRuntime::IsCombatSystemInactive(
    const std::uint32_t system) {
    if (system != combat_system_token_)
        throw std::invalid_argument("foreign combat system token");
    return state_.inactive != 0u;
}

std::uint32_t CombatSceneFrameRuntime::ArenaManager() {
    return arena_manager_token_;
}

void CombatSceneFrameRuntime::ProcessArenaFrame(
    const std::uint32_t manager, const std::uint32_t frame_value) {
    if (manager != arena_manager_token_ ||
        arena_.ManagerToken() != arena_manager_token_)
        throw std::invalid_argument("foreign arena manager token");
    arena_.ProcessFrame(manager, frame_value);
}

}  // namespace pal4::portable
