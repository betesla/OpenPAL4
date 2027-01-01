#pragma once
#include "core/session/modern_gamepad_mapping.h"

namespace pal4::modern {
// Timer state belongs to one device and one active view, not the global
// keyboard repeat policy. Real first edges are dispatched by the SDL router.
enum class PadView { field, system, shop, menu, combat, wheel };
struct ControllerNavigation {
    PadView current{PadView::field};
    std::array<GamepadRepeatState,8> keys{};

    template<class Pad>
    void update(PadView view, Pad& pad, GamepadDigitalAxes stick, std::uint32_t now,
                bool& up, bool& down, bool& left, bool& right,
                std::array<bool,4>& systemHeld) {
        if (current!=view) {
            current=view;
            keys={};
        }
        if (view==PadView::field) return;
        if (view!=PadView::wheel) {
            // Keep the stick held between repeats. Generating one-frame
            // pulses here lets System's analog fallback mask every repeat.
            pad.up |= stick.up;
            pad.down |= stick.down;
            pad.left |= stick.left;
            pad.right |= stick.right;
        }
        const auto due=[&](unsigned i,bool held) {
            const bool repeating=keys[i].was_pressed;
            return ConsumeGamepadRepeat(held,now,300,110,&keys[i]) && repeating;
        };
        const bool held[]{pad.up,pad.down,pad.left,pad.right};
        bool* prior[]{&up,&down,&left,&right};
        for (unsigned i=0;i<4;++i) {
            if (!due(i,held[i])) continue;
            // Allow a new edge even at low frame rates; do not drop the
            // corresponding touch or keyboard state or emit catch-up bursts.
            *prior[i]=false;
            systemHeld[i]=false;
        }
        if (view==PadView::system || view==PadView::shop) {
            pad.previous_page.pressed |= due(4,pad.previous_page.held);
            pad.next_page.pressed |= due(5,pad.next_page.held);
        }
        if (view==PadView::system) {
            pad.previous_category.pressed |= due(6,pad.previous_category.held);
            pad.next_category.pressed |= due(7,pad.next_category.held);
        }
    }
};
} // namespace pal4::modern
