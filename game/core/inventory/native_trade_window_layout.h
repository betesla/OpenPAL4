#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {
class NativeCeguiUiSession;class NativeControlListBinding;
// Original TradeWindow constructor/control/event composition. Data, effects,
// activity and transaction controllers borrow this image and retire first.
class NativeTradeWindowLayout final {
public:
    using Handler=std::function<bool(std::uint32_t method,std::uint32_t event)>;
    using Retire=std::function<void()>;
    NativeTradeWindowLayout(NativeCeguiUiSession&,const std::filesystem::path&,
        std::uint32_t manager,Handler,Retire,std::shared_ptr<NativeControlListBinding> view={});
    ~NativeTradeWindowLayout();
    NativeTradeWindowLayout(const NativeTradeWindowLayout&)=delete;
    NativeTradeWindowLayout& operator=(const NativeTradeWindowLayout&)=delete;
    std::uint32_t FrameAddress()const noexcept;
    // DLL-only address; zero for an ordinary view.
    std::uint32_t RootAddress()const noexcept;
    bool IsLive()const noexcept;
    std::uint32_t ResolveImage(std::string_view set,std::string_view name);
    std::uint32_t& Word(std::uint32_t offset);
    bool Event(std::uint32_t key,const std::array<std::uint32_t,2>& payload);
    void BindParent(bool,std::uint32_t parent=0u);
    std::shared_ptr<NativeControlListBinding> ViewBinding()const;
    void ActivateControl(std::uint32_t window);
    // Original valid row assignments notify even when the row is unchanged.
    void HoverListRow(std::int32_t row,bool ensure_visible=false);
    bool InCallback()const noexcept;
    void RethrowEventError();
    void Close();
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
