#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
namespace pal4 {
class NativeCeguiUiSession;
class NativeGameDatabase;
class NativeEventHandlerArray;
namespace portable {class ControlPageView;}
// Owns original TimerFrame rules/navigation with a replaceable ordinary view.
// Only callers without modern presentation allocate the legacy DLL layout.
class NativeInnSelectorWindow final {
public:
    NativeInnSelectorWindow(NativeCeguiUiSession&,const std::filesystem::path&,
        const NativeGameDatabase&,NativeEventHandlerArray&,std::uint32_t manager);
    ~NativeInnSelectorWindow();
    void Show(std::uint32_t expanded);
    std::uint32_t FrameAddress()const noexcept;
    // DLL root for explicit legacy consumers; zero on the ordinary view path.
    std::uint32_t RootAddress()const noexcept;
    std::shared_ptr<portable::ControlPageView> Presentation()const;
    // Adapter identity on modern paths; only legacy paths return DLL pointers.
    std::uint32_t Window(std::uint32_t offset)const;
    std::int32_t Result()const;
    bool Visible()const noexcept;
    bool OwnsActivity(std::uint32_t)const noexcept;
    std::uint32_t Callback(std::uint32_t,std::uint32_t);
    std::uint8_t Predicate(std::uint32_t,std::uint32_t,std::uint32_t);
    void RethrowError();
    void Close();
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
