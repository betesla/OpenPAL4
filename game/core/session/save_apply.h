#pragma once
#include "core/session/game_session.h"
#include "core/saves/game_save_snapshot.h"
namespace pal4::portable {
// Separate stages preserve the original GameSaveReader RNG transitions.
void ApplyChapterSaveGameData(ChapterHost&,const GameSaveSnapshot&);
void ApplyChapterSaveInventory(ChapterHost&,const GameSaveSnapshot&);
[[nodiscard]] PlayerManagerMetadataSaveState ApplyChapterSavePlayers(ChapterHost&,const GameSaveSnapshot&);
}
