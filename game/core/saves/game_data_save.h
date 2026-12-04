#pragma once
#include "core/saves/native_game_save_archive_buffer.h"
#include "core/saves/native_game_save_archive_reader.h"
#include <array>

namespace pal4::portable {
// Decoded GA_SERIALIZE_FLAG section, not a complete gameplay snapshot.
// ElapsedTime is the total encoded value; the game owner splits its running
// counter/base on restore. MovieFlag merging belongs to that owner as well.
struct GameDataSaveState {
    std::uint32_t elapsed_time{},mvar{},movie_flags{};
    std::array<std::uint32_t,71> entries{};
    std::array<std::uint32_t,4> tutorial_words{};
    bool operator==(const GameDataSaveState&) const=default;
};
// Reads from the current subsystem boundary. Returns only after the entire
// section validates; a malformed section throws and must abort the full load.
// Stream consumption follows the original sequential, nontransactional load.
GameDataSaveState ReadGameDataSaveSection(pal4::NativeGameSaveArchiveReader& input);
void WriteGameDataSaveSection(pal4::NativeGameSaveArchiveBuffer& output,
                              const GameDataSaveState& state);
} // namespace pal4::portable
