#pragma once
#include "ui/game/native_selector_navigation_layout.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {
class NativeCeguiUiSession;
class NativeGameDatabase;class NativeControlPageBinding;
// Original TradeSelectWindow controls and callback ownership. Availability,
// global input and game actions are composed by the selector controller.
class NativeShopSelectorLayout final : public INativeSelectorNavigationLayout {
public:
    using Handler = std::function<bool(std::uint32_t method,std::uint32_t event)>;
    NativeShopSelectorLayout(NativeCeguiUiSession&,const std::filesystem::path&,
        const NativeGameDatabase&,Handler,std::shared_ptr<portable::ControlPageView> view={});
    ~NativeShopSelectorLayout();
    NativeShopSelectorLayout(const NativeShopSelectorLayout&)=delete;
    NativeShopSelectorLayout& operator=(const NativeShopSelectorLayout&)=delete;
    std::uint32_t FrameAddress() const noexcept;
    // DLL root only; modern control words contain ordinary adapter IDs.
    std::uint32_t RootAddress() const noexcept;
    std::uint32_t InputRootIdentity()const noexcept override;
    std::uint32_t ImageSize()const noexcept override{return 0xc8u;}
    bool AcceptsInputWindow(std::uint32_t)const noexcept override;
    std::uint32_t& Word(std::uint32_t offset);
    std::shared_ptr<NativeControlPageBinding> ViewBinding()const;
    std::shared_ptr<portable::ControlPageView> ControlView()const override;
    std::string_view ControlName(std::uint32_t)const override;
    void ActivateControl(std::uint32_t)override;
    void BindParent(bool attach,std::uint32_t parent=0u);
    void SetupMouseHandlers(std::uint32_t window);
    void SetShopId(std::string_view);
    void SetTaskScript(std::string_view);
    std::string_view ShopId() const noexcept;
    std::string_view TaskScript() const noexcept;
    bool InCallback() const noexcept;
    void RethrowEventError();
    void Close();
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
