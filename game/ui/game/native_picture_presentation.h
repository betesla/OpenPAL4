#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include "ui/game/dialog_assets.h"
namespace pal4 {
class INativeUiPresentation;class NativeGameDatabase;class NativeEventHandlerArray;
// Source preview/view controllers borrow ordinary views and resource services.
// Owns logical control IDs and input activities; creates no legacy windows.
class NativePicturePresentation final {
    class State;std::shared_ptr<State> state_;
public:
    NativePicturePresentation(INativeUiPresentation&,const NativeGameDatabase&,
        NativeEventHandlerArray&,portable::UiReader,std::function<void()> close);
    ~NativePicturePresentation();
    void SetVisible(bool);
    std::uint32_t FrameAddress()const noexcept;
    bool OwnsActivity(std::uint32_t)const noexcept;
    std::uint32_t Callback(std::uint32_t,std::uint32_t);
    std::uint8_t Predicate(std::uint32_t,std::uint32_t,std::uint32_t);
};
}
