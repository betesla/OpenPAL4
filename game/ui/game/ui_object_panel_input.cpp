#include "ui/game/ui_object_panel_input.h"
namespace pal4 {
bool UiObjectPanelInput::Handle(std::uint32_t code, IUiObjectPanelInput& input) {
    if (code == 1u) { input.HidePanel(); return true; }
    if (code == 200u || code == 208u) {
        const float position = input.ScrollPosition();
        input.SetScrollPosition(position + (code == 200u ? -10.f : 10.f));
        return true;
    }
    return false;
}
}
