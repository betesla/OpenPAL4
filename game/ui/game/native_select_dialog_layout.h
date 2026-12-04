#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
namespace pal4 {
namespace portable {class ControlPageView;}
class NativeCeguiUiSession;
class NativeEventHandlerArray;
// Owns original SelectDialog rules and reusable rows through an ordinary view.
// Consumers without modern presentation retain the explicit DLL adapter.
class NativeSelectDialogLayout final {
public:
    NativeSelectDialogLayout(NativeCeguiUiSession&, const std::filesystem::path&,
                            NativeEventHandlerArray&, std::uint32_t manager);
    ~NativeSelectDialogLayout();
    std::uint32_t FrameAddress() const noexcept;
    // DLL root only; zero for the ordinary view. Window() returns adapter IDs
    // on that path, which must never be dereferenced as DLL pointers.
    std::uint32_t RootAddress() const noexcept;
    std::shared_ptr<portable::ControlPageView> Presentation() const;
    std::uint32_t Window(std::uint32_t offset) const;
    void AddItem(std::string_view game_text);
    void SetDefaultSelection(std::int32_t);
    std::int32_t LastSelection() const;
    void Show(std::string_view question);
    bool Visible() const noexcept;
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t, std::uint32_t);
    std::uint8_t Predicate(std::uint32_t, std::uint32_t, std::uint32_t);
    void RethrowEventError();
    void Close();
private:
    class Impl; std::unique_ptr<Impl> impl_;
};
}
