#pragma once
#include "ui/game/dialog_assets.h"
#include <cstdint>
#include <iosfwd>
#include <memory>

namespace Rml {class Context;}
union SDL_Event;
struct SDL_Window;
namespace pal4::mods {
class CombatRateControl final {
    struct Impl;
    std::unique_ptr<Impl> state_;
public:
    CombatRateControl(Rml::Context&,const std::string& root,portable::UiReader,std::ostream&);
    ~CombatRateControl();
    void sync(bool combat);
    bool event(const SDL_Event&,SDL_Window*,std::uint64_t now);
    void adjust(unsigned& steps,float& seconds);
    void draw(std::uint64_t now);
};
}
