#pragma once

#include "core/saves/native_game_save_archive_buffer.h"
#include "core/saves/native_game_save_archive_reader.h"
#include "core/characters/player.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

namespace pal4::portable {

// The trailing P_MGR document only. The four PR_SERIALIZE_FLAG role sections
// are owned and persisted by the player-role adapters, not this metadata codec.
struct PlayerManagerMetadataSaveState {
    std::uint32_t leading{};
    std::array<float, 3> leader_position{};
    std::array<float, 3> leader_rotation{};
    std::array<std::uint32_t, 4> valid_words{};
    std::uint32_t camera_auto_seek{};

    bool operator==(const PlayerManagerMetadataSaveState&) const = default;
};

// Valid0..Valid3 have no PlayerRoster owner, so callers must provide their
// actual manager values instead of receiving synthetic defaults.
[[nodiscard]] PlayerManagerMetadataSaveState CapturePlayerManagerMetadata(
    const PlayerRoster& players,
    const std::array<std::uint32_t, 4>& valid_words);

// Reads/writes one P_MGR XML document at the caller's existing archive cursor.
// These functions do not read/write the P_MGR marker or the four role sections.
[[nodiscard]] PlayerManagerMetadataSaveState ReadPlayerManagerMetadata(
    NativeGameSaveArchiveReader& input);
void WritePlayerManagerMetadata(
    NativeGameSaveArchiveBuffer& output,
    const PlayerManagerMetadataSaveState& state);

// Restores the PlayerRoster-owned navigation fields. The Valid words remain in
// the staged state for a separate manager owner; this does not restore them.
void RestorePlayerManagerNavigation(
    PlayerRoster& players, const PlayerManagerMetadataSaveState& state,
    const std::function<void(std::uint32_t)>& bind_actor,
    const std::function<void(std::uint32_t, std::string_view)>& select_action = {});

}  // namespace pal4::portable
