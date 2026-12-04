#include "core/characters/player_manager_metadata_save.h"

#include <stdexcept>

namespace pal4::portable {

PlayerManagerMetadataSaveState CapturePlayerManagerMetadata(
    const PlayerRoster& players,
    const std::array<std::uint32_t, 4>& valid_words) {
    if (!players.Prepared())
        throw std::logic_error("PlayerManager metadata requires prepared players");
    const auto leading = players.Leader();
    if (leading >= players.Slots().size())
        throw std::logic_error("PlayerManager leader is outside the roster");
    const auto& leader = players.Slots()[leading];
    PlayerManagerMetadataSaveState state;
    state.leading = leading;
    state.leader_position = leader.position;
    state.leader_rotation = leader.rotation;
    state.valid_words = valid_words;
    state.camera_auto_seek = leader.auto_seek ? 1u : 0u;
    return state;
}

void RestorePlayerManagerNavigation(
    PlayerRoster& players, const PlayerManagerMetadataSaveState& state,
    const std::function<void(std::uint32_t)>& bind_actor,
    const std::function<void(std::uint32_t, std::string_view)>& select_action) {
    if (state.leading >= 4u)
        throw std::invalid_argument("P_MGR leader index is outside the roster");
    players.SetLeader(static_cast<std::int32_t>(state.leading), bind_actor,
                      select_action);
    players.SetPosition(state.leading, state.leader_position);
    players.SetRotation(state.leading, state.leader_rotation);
    players.SetAutoSeek(state.camera_auto_seek != 0u);
}

}  // namespace pal4::portable
