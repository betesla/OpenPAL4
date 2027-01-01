#pragma once
#include <memory>
#include <string>
#include "ui/game/dialog_assets.h"
namespace Rml {class Context;}
namespace pal4::portable {struct ChapterHost;}
union SDL_Event;
namespace pal4::mods {
class GhostClient final {
    struct Connection;
    std::unique_ptr<Connection> live_;
public:
    GhostClient(Rml::Context&,const std::string&,portable::UiReader);
    ~GhostClient();
    bool Event(const SDL_Event&);
    void Tick(portable::ChapterHost&,bool visible);
    void Draw();
};
}
