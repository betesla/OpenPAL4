#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>

namespace pal4 {
class INativeUiPresentation;
class NativeEventHandlerArray;
class NativeGameDatabase;
// Native activity ownership for the shared Introduction controller. The actual
// input members live in this object; no CEGUI windows or copied activity buffer.
class NativeIntroductionPresentation final {
public:
    NativeIntroductionPresentation(INativeUiPresentation&,const NativeGameDatabase&,
                                  NativeEventHandlerArray&,std::function<void()> close);
    ~NativeIntroductionPresentation();
    void SetVisible(bool);
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t member,std::uint32_t slot);
    std::uint8_t Predicate(std::uint32_t member,std::uint32_t slot,std::uint32_t event);
    std::uint32_t FrameAddress() const noexcept;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
