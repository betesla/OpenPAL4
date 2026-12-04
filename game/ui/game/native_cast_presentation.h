#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {
class INativeUiPresentation;
class NativeGameDatabase;
class NativeEventHandlerArray;
// Source CastWindow presentation. The database owns credits/site text; the
// adapter owns navigation/activity and borrows an ordinary view, never a DLL UI.
class NativeCastPresentation final {
    class State;
    std::shared_ptr<State> state_;
public:
    NativeCastPresentation(INativeUiPresentation&, const NativeGameDatabase&,
        NativeEventHandlerArray&, std::function<void()> close);
    ~NativeCastPresentation();
    void SetVisible(bool);
    std::uint32_t FrameAddress() const noexcept;
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t, std::uint32_t);
    std::uint8_t Predicate(std::uint32_t, std::uint32_t, std::uint32_t);
};
}
