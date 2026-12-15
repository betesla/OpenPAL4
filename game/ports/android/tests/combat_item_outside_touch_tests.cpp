#include "../combat_item_outside_touch.h"
#include <cassert>

int main(){
    using Gesture=pal4::android::CombatItemOutsideTouch;
    using Release=Gesture::Release;
    Gesture tap;
    assert(!tap.Down(false,100,100)); // Panel clicks remain in the selector.
    assert(tap.Up(false,100,100)==Release::none);
    assert(tap.Down(true,50,50));
    assert(tap.Up(true,56,54)==Release::dismiss);
    assert(tap.Down(true,50,50));
    assert(tap.Move(true,70,50)); // Swipe out and back is not a tap.
    assert(tap.Up(true,50,50)==Release::consumed);
    assert(tap.Down(true,50,50));
    assert(tap.Move(false,51,51)); // Crossing the panel edge cancels.
    assert(tap.Up(true,50,50)==Release::consumed);
    assert(tap.Down(true,50,50));
    tap.Invalidate(); // Picker closed/replaced mid-gesture.
    assert(tap.Up(true,50,50)==Release::consumed);
    assert(tap.Down(true,50,50));
    tap.Reset(); // Focus loss.
    assert(tap.Up(true,50,50)==Release::none);
}
