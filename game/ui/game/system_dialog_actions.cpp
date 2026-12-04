#include "ui/game/system_dialog_actions.h"
#include "ui/game/system_dialog_visibility.h"

namespace pal4 {
namespace {

template <typename Hide>
std::uint8_t HandleKey(const std::uint32_t frame,
                       const std::uint32_t event,
                       ISystemDialogActionsRuntime& runtime,
                       Hide hide) {
    struct Input final:ISystemDialogInput {
        std::uint32_t frame,scrollbar{};ISystemDialogActionsRuntime& runtime;Hide& hide;
        Input(std::uint32_t f,ISystemDialogActionsRuntime& r,Hide& h):frame(f),runtime(r),hide(h){}
        void Close() override{hide();}
        float ScrollPosition() override {
            scrollbar=runtime.ReadWord(runtime.ReadWord(frame+40u)+1256u);
            return runtime.ReadFloat(scrollbar+1216u);
        }
        void SetScrollPosition(float value) override{runtime.SetScrollPosition(scrollbar,value);}
    } input(frame,runtime,hide);
    return SystemDialogActions::HandleInput(runtime.ReadWord(event+16u),input);
}

}  // namespace

bool SystemDialogActions::HandleInput(std::uint32_t key,ISystemDialogInput& input) {
    if(key==1u || key==28u){input.Close();return true;}
    if(key!=200u && key!=208u)return false;
    const auto position=input.ScrollPosition();
    input.SetScrollPosition(position+(key==200u?-10.0f:10.0f));return true;
}

std::uint8_t SystemDialogActions::OnOkClick(
    const std::uint32_t frame, const std::uint32_t event,
    ISystemDialogActionsRuntime& runtime) {
    (void)event;
    runtime.UpdateVisibility(frame, 0u, 0u, 0u);
    return 1u;
}

std::uint8_t SystemDialogActions::OnOkClick(
    const std::uint32_t frame, const std::uint32_t event,
    ISystemDialogVisibilityRuntime& visibility) {
    (void)event;
    SystemDialogVisibility::Update(frame, 0u, "", 0u, visibility);
    return 1u;
}

std::uint32_t SystemDialogActions::VirtualCall(
    const std::uint32_t object, ISystemDialogActionsRuntime& runtime) {
    const auto vtable = runtime.ReadWord(object);
    return runtime.CallVirtual(object, runtime.ReadWord(vtable + 24u));
}

std::uint8_t SystemDialogActions::HandleKeyInput(
    const std::uint32_t frame, const std::uint32_t event,
    ISystemDialogActionsRuntime& runtime) {
    return HandleKey(frame, event, runtime, [&]() {
        runtime.UpdateVisibility(frame, 0u, 0u, 0u);
    });
}

std::uint8_t SystemDialogActions::HandleKeyInput(
    const std::uint32_t frame, const std::uint32_t event,
    ISystemDialogActionsRuntime& runtime,
    ISystemDialogVisibilityRuntime& visibility) {
    return HandleKey(frame, event, runtime, [&]() {
        SystemDialogVisibility::Update(frame, 0u, "", 0u, visibility);
    });
}

}  // namespace pal4
