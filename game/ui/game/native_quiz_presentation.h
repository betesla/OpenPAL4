#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {
class INativeUiPresentation;class NativeGameDatabase;class NativeEventHandlerArray;
struct NativeQuizServices {
    std::function<void(std::uint32_t,std::uint32_t)> completion_flag;
    std::function<void()> save_settings;
    std::function<void(std::string_view,bool)> sound;
    std::function<std::uint32_t(std::string_view,float,float,std::uint32_t,std::uint32_t)> result;
    std::function<void(std::uint32_t)> tutorial;
};
// Reuses the original question, grading and page rules through ordinary views.
// Settings, audio, tutorial and modal-result ownership remains with game services.
class NativeQuizPresentation final {
    class State;std::shared_ptr<State> state_;
public:
    NativeQuizPresentation(INativeUiPresentation&,const NativeGameDatabase&,
        NativeEventHandlerArray&,NativeQuizServices,std::function<void()> close);
    ~NativeQuizPresentation();
    void SetVisible(bool);
    std::uint32_t FrameAddress()const noexcept;
    bool OwnsActivity(std::uint32_t)const noexcept;
    std::uint32_t Callback(std::uint32_t,std::uint32_t);
    std::uint8_t Predicate(std::uint32_t,std::uint32_t,std::uint32_t);
};
}
