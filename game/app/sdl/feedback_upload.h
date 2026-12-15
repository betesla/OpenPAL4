#pragma once
#include <string>
#include <string_view>

namespace pal4::sdl_game {
struct FeedbackUploadResult { bool ok; std::string message; };
// Blocking network operation: invoke only on a worker thread. On success message is reportId.
FeedbackUploadResult UploadGameFeedback(std::string_view body);
// Returns a feedback-specific device-derived UUID, or empty when unavailable.
std::string FeedbackDeviceId();
}
