#include "app/sdl/story_auto_advance.h"
#include <stdexcept>

int main() {
    pal4::sdl_game::StoryAutoAdvance advance;
    pal4::portable::DialogPageStatus page{1,2,0,20,3,false,true};
    auto check=[](bool ok){if(!ok)throw std::runtime_error("unexpected story auto confirmation");};
    using pal4::sdl_game::StoryPanelFastForward;
    for(unsigned mask=0;mask<8;++mask){
        const bool held=mask&1, enabled=mask&2, speed=mask&4;
        check(!StoryPanelFastForward(false,held,enabled,speed)); // movement or modal
        check(StoryPanelFastForward(true,held,enabled,speed)==(held || mask==6));
    }
    check(!advance.Update(page,false,8.f)); // typing
    page.finished=true;
    check(!advance.Update(page,true,5.f)); // final page waits for voice
    check(advance.Update(page,false,.01f));
    check(!advance.Update(page,false,5.f)); // exactly once
    ++page.id;
    page.last=false;
    check(!advance.Update(page,true,.2f));
    check(advance.Update(page,true,2.f)); // recording spans pages
    ++page.page;
    page.last=true;
    check(!advance.Update(page,false,1.f));
    advance.Reset(); // disabled, modal or manual input
    check(!advance.Update(page,false,1.f));
    ++page.generation;
    check(!advance.Update(page,false,1.f)); // reloaded at the same script id
    check(advance.Update(page,false,1.f));
}
