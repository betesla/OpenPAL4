#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4 {
class NativeCeguiUiSession;
class NativeGameDatabase;
class NativeEventHandlerArray;
class NativeIntroductionWindow final {
public:
    NativeIntroductionWindow(NativeCeguiUiSession&,const std::filesystem::path&,
        const NativeGameDatabase&,NativeEventHandlerArray&,std::uint32_t manager,std::function<void()> close);
    ~NativeIntroductionWindow();
    void SetVisible(bool);
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t member,std::uint32_t slot);
    std::uint8_t Predicate(std::uint32_t member,std::uint32_t slot,std::uint32_t event);
    void RethrowEventError();
    std::uint32_t FrameAddress() const noexcept;
    std::uint32_t FrameWord(std::uint32_t offset) const;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
