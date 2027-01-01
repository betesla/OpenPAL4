#pragma once
#include <filesystem>
#include <string_view>
namespace Rml { class Context; }
namespace pal4::sdl_game { class ModUi; }
namespace pal4::portable { struct ChapterHost; }

namespace pal4::mods::preview {
// Android snapshots are read-only by default. A shaderc-capable debug
// session may explicitly opt into signed post-only replacements at start.
#if defined(PAL4_ANDROID_MODS) && defined(PAL4_ANDROID_MOD_RENDER)
bool SignedPostEnabled() noexcept;
#endif
// Run, reset, capture and commit all execute on the game thread.
bool Start(const std::filesystem::path& saves, bool automated);
enum class Control { advance, wait, reset };
Control Poll();
bool Sample(const portable::ChapterHost&, bool ready, unsigned steps, double seconds);
std::filesystem::path CapturePath();
void Presented(const portable::ChapterHost&, const sdl_game::ModUi&, Rml::Context&, int width,int height);
void Unavailable();
bool TakeReset();
}
