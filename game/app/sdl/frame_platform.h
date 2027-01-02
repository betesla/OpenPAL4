#pragma once
#include <memory>
#include <array>
#include <stdexcept>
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
    // Screenshots may have a different extent from logical scene snapshots.
    virtual std::vector<std::uint8_t> CaptureScreenshot(int& width,int& height) const {
        width=RenderWidth();height=RenderHeight();
        return CaptureRgba();
    }
    // Called inside an active scene frame when its owner will submit before the
    // outer player loop asks for pixels. Immediate-context backends need no work.
    virtual void RequestCapture() {}
    // One-shot pre-HUD scene readback; unavailable backends fail explicitly.
    virtual bool RequestCleanCapture() { return false; }
    virtual std::array<int,2> CleanCaptureSize() const { return {}; }
    virtual std::vector<std::uint8_t> CleanCaptureRgba() const { throw std::runtime_error("clean scene capture unavailable"); }
    // Retain the last presented Scene frame for synchronous state transitions.
    // This is separate from one-shot diagnostic screenshots.
    [[nodiscard]] virtual bool RetainSceneFrame() { return false; }
    virtual std::vector<std::uint8_t> LatestSceneRgba() const { return CaptureRgba(); }
    virtual void HandleEvent(const SDL_Event&) {}
};
}
