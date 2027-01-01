#pragma once
#include "ui/game/dialog_assets.h"
#include <memory>
#include <string>
union SDL_Event;
struct SDL_Window;
namespace Rml {class Context;}
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods::room {
class Panel {
    struct State;
    std::unique_ptr<State> s;
public:
    Panel(Rml::Context&,const std::string&,portable::UiReader);
    ~Panel();
    void tick(portable::ChapterHost&,bool world);
    bool event(const SDL_Event&,SDL_Window*);
    bool editing()const;
    void draw();
};
}
