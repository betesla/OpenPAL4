#pragma once
#include <memory>
namespace pal4::portable {class RenderBackend;class IChapterCombatGraphicsServices;}
namespace pal4::sdl_game {
std::unique_ptr<portable::IChapterCombatGraphicsServices> CreateLibrwCombatGraphicsServices(portable::RenderBackend&);
}
