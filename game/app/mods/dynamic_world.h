#pragma once
#include <string_view>
#include <cstdint>
namespace pal4::portable {struct ChapterHost;struct ArenaResources;}
namespace pal4::mods {
// Called only on staged, unpublished scene resources before monster ownership.
void StageWorldSpawns(portable::ChapterHost&,portable::ArenaResources&);
// Called by the real field encounter handoff and each chapter frame.
void WorldSpawnEncounter(std::string_view name,std::uint64_t combatSequence);
void TickWorldSpawns(portable::ChapterHost&);
void ResetWorldSpawns() noexcept;
}
