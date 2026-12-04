#include "core/saves/native_game_save_summary.h"
namespace pal4 {
std::optional<NativeGameSaveSummary> NativeGameSaveSummaryReader::ReadSlot(
    const std::filesystem::path& root, std::int32_t slot) {
    if (!reader_.OpenSlot(root, slot)) return std::nullopt;
    struct CloseScope { NativeGameSaveArchiveReader& reader; ~CloseScope() { reader.Close(); } } close{reader_};
    const auto marker = reader_.ReadMarker();
    if (!marker) return std::nullopt;
    NativeGameSaveSummary summary;
    summary.marker = *marker;
    if (!reader_.ReadHeader(summary.header)) return std::nullopt;
    return summary;
}
} // namespace pal4
