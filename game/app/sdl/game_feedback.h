#pragma once

#include "feedback_snapshot.h"
#include "feedback_upload.h"
#include "ui/rmlui/feedback_view.h"
#include <filesystem>
#include <future>

namespace pal4::sdl_game {

// Lives on the game thread. Only an immutable snapshot and encoded draft go
// to the upload worker; it never accesses SDL events, RmlUi, or game state.
class GameFeedback {
public:
    GameFeedback(Rml::Context& context,std::filesystem::path profile);
    bool HandleEvent(const SDL_Event& event,SDL_Window* window);
    void Tick();
    void RequestControllerCapture() { view_.RequestCapture(); }
    bool TakeCaptureRequest();
    bool IsOpen() const;
    void Draw(int width,int height);
    void Open(const FeedbackSnapshot& snapshot,std::vector<std::uint8_t> rgba,int width,int height);

private:
    FeedbackView view_;
    std::filesystem::path profile_;
    std::string testerId_,nickname_,context_,reportId_,lastDraft_;
    std::shared_ptr<const std::vector<std::uint8_t>> pixels_;
    int width_{},height_{};
    std::future<FeedbackUploadResult> upload_;

    void LoadProfile();
    bool SaveProfile() const;
    void Submit(FeedbackSubmission submission);
};
}
