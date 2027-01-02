#pragma once
#include <SDL.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace Rml {
class Context;
}
namespace pal4::sdl_game {
struct FeedbackMarker {
    float x{}, y{};
    std::string label;
};
struct FeedbackSubmission {
    std::string nickname, comment;
    std::vector<FeedbackMarker> markers;
};
class FeedbackView final {
  public:
    explicit FeedbackView(Rml::Context &);
    ~FeedbackView();
    FeedbackView(const FeedbackView &) = delete;
    FeedbackView &operator=(const FeedbackView &) = delete;
    bool HandleEvent(const SDL_Event &, SDL_Window *);
    void RequestCapture();
    bool TakeCaptureRequest();
    void Open(std::shared_ptr<const std::vector<std::uint8_t>>, int width, int height, std::string summary,
              std::string nickname);
    void Draw(int width, int height);
    std::optional<FeedbackSubmission> TakeSubmit();
    int TakeEditField(); // 1: nickname, 2: comment, 3: selected marker note; zero if unchanged
    const std::string &FieldText(int field) const;
    bool TakeNicknameChange();
    void SetFieldText(int field, std::string value);
    void SetUploading(bool);
    void SetResult(std::string);
    bool IsOpen() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::sdl_game
