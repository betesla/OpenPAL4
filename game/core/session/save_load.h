#pragma once
#include <cstdint>
#include <filesystem>
namespace pal4::portable {
struct ChapterHost;
// Cold load through the reconstructed GameSaveReader (5CCAE0). The archive is
// fully validated before any live owners are retired. No NewGame entry runs.
// Failure retires the partial session and propagates the original boundary.
void LoadChapterSave(ChapterHost&,const std::filesystem::path& game_root,std::int32_t slot);
void RestoreChapterSavedArenaCache(ChapterHost&);
}
