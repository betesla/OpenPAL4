#pragma once
#include <cstdint>
#include <string_view>
namespace pal4::portable {
struct ChapterHost;struct ArenaResources;
// Optional app-owned game-thread port; null retains exact original behavior.
inline thread_local void (*worldSpawnStage)(ChapterHost&,ArenaResources&){};
inline thread_local void (*worldSpawnEncounter)(std::string_view,std::uint64_t){};
}
