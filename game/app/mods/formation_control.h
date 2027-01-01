#pragma once
#include "ui/game/dialog_assets.h"
#include <cstdint>
#include <iosfwd>
#include <memory>

namespace Rml {class Context;}
union SDL_Event;
struct SDL_Window;
namespace pal4::portable { struct ChapterHost; }
namespace pal4::sdl_game { class RmlChapterSystemPresentation; }
namespace pal4::mods {
class FormationControl final {
    struct Impl;
    std::unique_ptr<Impl> state_;
public:
    FormationControl(Rml::Context&,const std::string& root,portable::UiReader,std::ostream&);
    ~FormationControl();
    void sync(portable::ChapterHost&,bool active,sdl_game::RmlChapterSystemPresentation*);
    bool event(const SDL_Event&,SDL_Window*,std::uint64_t now);
    void draw(std::uint64_t now);
};
}
