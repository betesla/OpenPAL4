#pragma once
#include <cstdint>
#include <memory>
namespace pal4 {
class NativeCeguiUiSession;
class NativeEventHandlerArray;
class DialogManagerState;
// Borrows the actual MainWindow controls and activity owner. Shares the game
// visibility/navigation algorithms; no original EXE member is invoked.
class NativeMainMenuNavigation final {
public:
    NativeMainMenuNavigation(NativeCeguiUiSession&,NativeEventHandlerArray&,
        DialogManagerState&,std::uint32_t manager);
    ~NativeMainMenuNavigation();
    void SynchronizeVisibility();
    void RethrowEventError();
    bool OwnsActivity(std::uint32_t) const noexcept;
    std::uint32_t Callback(std::uint32_t member,std::uint32_t slot);
    std::uint8_t Predicate(std::uint32_t member,std::uint32_t slot,std::uint32_t event);
    std::uint32_t SelectedIndex() const noexcept;
    std::uint32_t Button(std::uint32_t index) const;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
