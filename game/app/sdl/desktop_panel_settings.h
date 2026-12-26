#pragma once
#include <cmath>
#include <istream>
#include <locale>
#include <ostream>
#include <string>

namespace pal4::sdl_game {
// macOS uses the launcher preferences. Windows and Linux persist only the
// presentation and story controls, never cheats or queued player actions.
struct DesktopPanelSettings {
    bool fps{}, graph{}, advance{}, speed{}, debug{};
    float position{}, height=.35f;

    static DesktopPanelSettings Read(std::istream& in) {
        in.imbue(std::locale::classic());
        DesktopPanelSettings result;
        std::string magic;
        if(!(in>>magic>>result.fps>>result.graph>>result.advance>>result.speed
              >>result.position>>result.height) || magic!="PAL4Panel1" ||
           !std::isfinite(result.position) || !std::isfinite(result.height) ||
           result.position<0 || result.position>1 || result.height<.05f || result.height>.95f)
            return {};
        return result;
    }
    void Write(std::ostream& out) const {
        out.imbue(std::locale::classic());
        out<<"PAL4Panel1 "<<fps<<' '<<graph<<' '<<advance<<' '<<speed<<' '
           <<position<<' '<<height<<'\n';
    }
};
}
