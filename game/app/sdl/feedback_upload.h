#pragma once
#include <string>
#include <string_view>

namespace pal4::sdl_game {
struct FeedbackUploadResult { bool ok; std::string message; };
// Blocking network operation: invoke only on a worker thread. On success message is reportId.
FeedbackUploadResult UploadGameFeedback(std::string_view body);
// Returns a feedback-specific device-derived UUID, or empty when unavailable.
std::string FeedbackDeviceId();
#ifdef PAL4_OHOS
// Notifies the ArkTS UI layer when the in-game feedback form opens/closes.
void NotifyHarmonyFeedbackState(bool open);
// Atomically notifies the ArkTS UI layer of virtual-control visibility bits:
// 1 = menu/modal, 2 = movie, 4 = combat, 8 = dialogue,
// 16 = story fast-forward, 32 = game speed > 1.
void NotifyHarmonyUiState(int mask);
// [PAL4_OHOS 路线] 消费 ArkTS 播片跳过按钮的原生原子请求（一次消费即清除）。
bool ConsumeHarmonyMovieSkip() noexcept;
// [PAL4_OHOS 路线] 齿轮页游戏加速档位：1（不加速）/2/4/8，仅影响正常游戏与播片速度。
unsigned HarmonyGameSpeed() noexcept;
// [PAL4_OHOS 路线] 顶部「对话加速」开关：仅剧情对话 10× 自动翻页，不影响正常游戏。
bool HarmonyStoryFastForward() noexcept;
#endif
}
