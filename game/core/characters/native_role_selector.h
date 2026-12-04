#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4 {
namespace portable {class RoleSelectorView;}
class NativeCeguiUiSession;
class NativeEventHandlerArray;
struct PlayerManagerObjectState;
// Owns source identities or the legacy layout, four cards, modal navigation and
// copied choice callbacks. UI/player/activity owners outlive Close.
class NativeRoleSelector final {
public:
    using Choice=std::function<void(std::uint32_t role,std::uint32_t context)>;
    NativeRoleSelector(NativeCeguiUiSession&,const std::filesystem::path&,
        PlayerManagerObjectState&,NativeEventHandlerArray&,std::uint32_t manager);
    ~NativeRoleSelector();
    NativeRoleSelector(const NativeRoleSelector&)=delete;
    NativeRoleSelector& operator=(const NativeRoleSelector&)=delete;
    void Show(std::uint32_t context,Choice);
    void Hide();
    void Refresh();
    std::shared_ptr<portable::RoleSelectorView> Presentation() const;
    void Close();
    void RethrowEventError();
    bool Visible()const noexcept;
    std::uint32_t FrameAddress()const noexcept;
    std::uint32_t LegacyRootAddress()const noexcept;
    // Modern values are local identities, never DLL control pointers.
    std::uint32_t CardButton(std::uint32_t card)const;
    std::uint32_t CardRole(std::uint32_t card)const;
    std::uint32_t VisibleCardCount()const noexcept;
    std::uint64_t SelectionGeneration()const noexcept;
private:
    class Impl;
    std::shared_ptr<Impl> impl_;
};
}
