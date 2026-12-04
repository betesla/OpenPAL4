#include "ui/game/introduction_window_panel_events.h"

namespace pal4 {

bool IntroductionWindowPanelEvents::Handle(
    IntroductionWindowState& state, std::uint32_t member_address,
    std::uint32_t event_address,
    IIntroductionWindowPanelEventsRuntime& runtime) {
    struct Input final:IIntroductionPanelInput {
        IntroductionWindowState& state;std::uint32_t member;
        IIntroductionWindowPanelEventsRuntime& runtime;
        Input(IntroductionWindowState& s,std::uint32_t m,IIntroductionWindowPanelEventsRuntime& r):state(s),member(m),runtime(r){}
        void HidePanel() override{
            const auto manager=runtime.FrameManager();runtime.RemoveActive(manager+0x134u,member);
            IntroductionWindowVisibility::SetPanelVisibility(state,false,runtime);
        }
        bool SubVisible(std::uint32_t i) override{return runtime.IsVisible(state.Read(0x98u+i*4u));}
        bool SubDisabled(std::uint32_t i) override{return runtime.IsDisabled(state.Read(0x98u+i*4u));}
        void ActivateSub(std::uint32_t i) override{runtime.HandleMouseEvent(state.Read(0x98u+i*4u));}
        std::uint32_t scrollbar{};
        float ScrollPosition() override{scrollbar=runtime.ScrollbarOf(state.Read(0x80u));return runtime.ScrollPosition(scrollbar);}
        void SetScrollPosition(float p) override{runtime.SetScrollPosition(scrollbar,p);}
    } input(state,member_address,runtime);
    return HandleInput(runtime.ReadEventCode(event_address+0x10u),input);
}

bool IntroductionWindowPanelEvents::HandleInput(std::uint32_t event_code,IIntroductionPanelInput& input){
    switch (event_code) {
    case 1u:
        input.HidePanel();
        return true;
    case 203u:
        for (int index = 4; index >= 0; --index) {
            if (input.SubVisible(static_cast<std::uint32_t>(index)) &&
                input.SubDisabled(static_cast<std::uint32_t>(index))) {
                if (index > 0) {
                    input.ActivateSub(static_cast<std::uint32_t>(index - 1));
                }
                break;
            }
        }
        return true;
    case 205u:
        for (std::uint32_t index = 0u; index < 5u; ++index) {
            if (input.SubVisible(index) && input.SubDisabled(index)) {
                if (index + 1u < 5u) {
                    input.ActivateSub(index + 1u);
                }
                break;
            }
        }
        return true;
    case 200u:
    case 208u: {
        const auto position = input.ScrollPosition();
        const auto delta = event_code == 200u ? -10.0f : 10.0f;
        input.SetScrollPosition(position + delta);
        return true;
    }
    default:
        return false;
    }
}

}  // namespace pal4
