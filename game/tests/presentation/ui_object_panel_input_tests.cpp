#include "ui/game/ui_object_panel_input.h"
#include <stdexcept>
#include <vector>
#include <iostream>
namespace {
void Check(bool value, const char* why) { if (!value) throw std::runtime_error(why); }
struct Input final : pal4::IUiObjectPanelInput {
    float position{}; bool fail{}; std::vector<int> calls;
    void HidePanel() override { calls.push_back(1); }
    float ScrollPosition() override { calls.push_back(2); return position; }
    void SetScrollPosition(float value) override {
        calls.push_back(3); if (fail) throw std::runtime_error("view failure"); position = value;
    }
};
}
int main() {
    Input input;
    Check(pal4::UiObjectPanelInput::Handle(1, input) && input.calls == std::vector<int>{1}, "panel Escape only hides its own layer");
    input.calls.clear();
    Check(pal4::UiObjectPanelInput::Handle(200, input) && input.position == -10 && input.calls == std::vector<int>({2,3}), "Up preserves negative source request; view owns clamp");
    input.calls.clear(); input.position = 37.5f;
    Check(pal4::UiObjectPanelInput::Handle(208, input) && input.position == 47.5f && input.calls == std::vector<int>({2,3}), "Down reads actual position before adding source ten");
    input.calls.clear();
    for (unsigned code : {28u,203u,205u,57u,0u})
        Check(!pal4::UiObjectPanelInput::Handle(code,input) && input.calls.empty(), "panel leaves unrelated keys to the caller");
    input.fail = true; bool threw = false;
    try { (void)pal4::UiObjectPanelInput::Handle(208,input); } catch (const std::runtime_error&) { threw = true; }
    Check(threw && input.position == 47.5f, "view failure propagates without a second state owner");
    std::cout << "PASS original Cast panel keys and source scroll boundary\n";
}
