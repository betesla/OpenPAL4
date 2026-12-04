#include "ui/game/select_dialog.h"

#include <cstdint>
#include <string>

namespace pal4 {

std::uint32_t SelectDialog::CreateButton(
    const std::uint32_t object,
    ISelectDialogButtonRuntime& runtime) {
    const auto id = runtime.NextButtonId();
    const auto answer_template = runtime.ReadWord(object + 148u);
    const auto button = runtime.CreateWindow(
        "OiramLook/Button", "SelectDialogBtn_" +
                        std::to_string(static_cast<std::int32_t>(id)));
    runtime.CopyButtonAppearance(button, answer_template);

    const auto panel = runtime.CreateWindow(
        "OiramLook/StaticImage", "SelectDialogPanel_" +
                             std::to_string(
                                 static_cast<std::int32_t>(id)));
    const auto body = runtime.ReadWord(object + 140u);
    runtime.CopyPanelAppearance(panel, body);
    runtime.AddChild(panel, button);
    constexpr std::uint32_t kRelativeMetrics = 1u;
    runtime.SetMetricPosition(
        button, kRelativeMetrics,
        runtime.GetMetricPosition(answer_template,
                                  kRelativeMetrics));
    runtime.SetMetricHeight(
        button, kRelativeMetrics,
        runtime.GetMetricHeight(answer_template,
                                kRelativeMetrics));
    runtime.SetMetricWidth(
        button, kRelativeMetrics,
        runtime.GetMetricWidth(answer_template,
                               kRelativeMetrics));

    const auto allocation = runtime.AllocateCallback(0x18u);
    if (allocation != 0u) {
        runtime.InitializeClickCallback(allocation, object,
                                         kClickCallback);
    }
    const auto subscription = runtime.SubscribeClicked(button, allocation);
    if (subscription != 0u) {
        const auto references = runtime.ReadWord(subscription + 4u) - 1u;
        runtime.WriteWord(subscription + 4u, references);
        if (references == 0u) runtime.DestroyWindowOwner(subscription, 1u);
    }
    return panel;
}

}  // namespace pal4
