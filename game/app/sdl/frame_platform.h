#pragma once
#include <memory>
#include <cstdint>
#include <vector>
struct SDL_Window;
union SDL_Event;
namespace pal4::sdl_game {
// Player-loop frame boundary. Implementations own their intermediate target;
// the SDL window and graphics context outlive this object.
class FramePlatform {
public:
    virtual ~FramePlatform()=default;
    virtual int RenderWidth() const=0;
    virtual int RenderHeight() const=0;
    virtual void Bind() const=0;
    virtual void BeginFrame() const=0;
    virtual void Present() const=0;
    virtual bool ReadyToPresent() const noexcept { return true; }
    virtual std::vector<std::uint8_t> CaptureRgba() const=0;
    // Called inside an active scene frame when its owner will submit before the
    // outer player loop asks for pixels. Immediate-context backends need no work.
    virtual void RequestCapture() {}
    // Retain the last presented Scene frame for synchronous state transitions.
    // This is separate from one-shot diagnostic screenshots.
    [[nodiscard]] virtual bool RetainSceneFrame() { return false; }
    virtual std::vector<std::uint8_t> LatestSceneRgba() const { return CaptureRgba(); }
    virtual void HandleEvent(const SDL_Event&) {}
};
}
