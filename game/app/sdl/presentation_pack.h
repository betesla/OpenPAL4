#pragma once
#include "core/mods/ui_system.h"
#include <memory>
namespace Rml {class Context;}
namespace pal4::sdl_game {
struct PackLayers {
    virtual ~PackLayers()=default;
    virtual bool tick(bool show)=0;
    virtual bool pointer(float x,float y,bool down,const mods::ui::Action&)=0;
};
std::unique_ptr<PackLayers> MakePackLayers(Rml::Context&);
}
