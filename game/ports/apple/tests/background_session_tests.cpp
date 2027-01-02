#include "../../../app/sdl/background_session.h"
#include <cassert>

int main() {
    pal4::sdl_game::BackgroundSession session;
    int writes{};
    auto save = [&] { ++writes; return true; };

    // UIKit scene and SDL app callbacks can arrive together.
    assert(session.Suspend(save, false));
    assert(!session.Suspend(save, false));
    assert(session.Inactive() && writes == 1);
    assert(session.Resume());
    assert(!session.Resume() && !session.Inactive());
    assert(session.Suspend([] { return false; }, false));
    assert(!session.Suspend(save, false) && writes == 2);
    assert(session.Resume());

    // A native Android request can precede SDL pause by an entire frame.
    session.Request(save);
    assert(session.Suspend(save, false) && writes == 3);
    assert(session.Resume());
    assert(session.Suspend(save, true) && writes == 4);
    assert(session.Resume());

    // Mac focus loss followed by minimization does not stop rendering.
    session.LoseFocus(save);
    session.LoseFocus(save);
    assert(!session.Inactive() && writes == 5);
    session.GainFocus();
    session.LoseFocus(save);
    assert(!session.Inactive() && writes == 6);
    session.Request(save); // Quit while unfocused refreshes the checkpoint.
    assert(writes == 7);
}
