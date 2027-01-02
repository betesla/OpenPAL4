#include "../../app/sdl/desktop_panel.h"
#include "../../app/sdl/desktop_panel_settings.h"
#include "../../app/sdl/story_speed_hint.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void Check(bool result,const char* message) {
    if(!result)throw std::runtime_error(message);
}
}

int main() {
    using namespace pal4::sdl_game;
    Check(DesktopPanelShortcut(SDLK_F10,KMOD_NONE,false,false),"F10 must open panel");
    Check(DesktopPanelShortcut(SDLK_F10,KMOD_CAPS,true,false),"F10 must close panel with Caps Lock");
    for(auto mod:{KMOD_LCTRL,KMOD_RCTRL,KMOD_LALT,KMOD_RALT,KMOD_GUI,KMOD_SHIFT})
        Check(!DesktopPanelShortcut(SDLK_F10,mod,true,false),"shortcut intercepted");
    Check(DesktopPanelShortcut(SDLK_ESCAPE,0,true,false) &&
          !DesktopPanelShortcut(SDLK_ESCAPE,0,false,false),"escape must only close an open panel");
    Check(!DesktopPanelShortcut(SDLK_F10,0,false,true),"movie input intercepted");

    DesktopPanelSettings prefs;
    Check(!prefs.debug && !prefs.speed && !prefs.advance,"debug and auto play default to off");
    prefs.debug=prefs.speed=prefs.fps=true;
    prefs.position=.8f;prefs.height=.1f;
    std::stringstream session;
    prefs.Write(session);
    const auto saved=DesktopPanelSettings::Read(session);
    Check(!saved.debug && saved.speed && !saved.advance && saved.fps && !saved.graph &&
          saved.position==prefs.position && saved.height==prefs.height,
          "only presentation and independent story preferences may survive a restart");
    for(const char* bad:{"","PAL4Panel2 1 1 1 1 0 .5","PAL4Panel1 1 1 1 1 1",
                         "PAL4Panel1 1 1 1 1 0 2","PAL4Panel1 1 1 1 1 -2 .5"}){
        std::istringstream input(bad);
        const auto restored=DesktopPanelSettings::Read(input);
        Check(!restored.fps && !restored.speed && !restored.debug && restored.height==.35f,
              "invalid preferences must restore defaults");
    }
    StorySpeedHint hint;
    Check(hint.Opacity(1.)==1 && hint.Opacity(3.)==0,"story speed hint timeout");
    hint.Reveal(4.);
    Check(hint.Opacity(4.1)==1,"story speed hint must be recoverable");
    std::cout<<"Desktop panel shortcuts, preferences and story hint passed\n";
}
