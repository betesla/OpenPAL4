#pragma once
#include "ui/game/control_page_view.h"
#include <functional>
#include <memory>
namespace pal4 {
class NativeCeguiUiSession;
class NativeGameDatabase;
class NativePalGameIVTextureStorage;
class DialogManagerState;
class NativeEventHandlerArray;
struct NativeHelpWindowServices {
    std::function<void()> save_settings;
    std::function<std::uint32_t()> milliseconds;
    std::function<void(std::uint32_t)> seed_random;
};
struct NativeHelpSnapshot {bool visible{},content{};std::uint32_t topic{},record{},topics{},contents{};};
// Original HelpWindow rules, immutable source records, real settings owner and
// an ordinary value view. No legacy window or DLL list item is constructed.
class NativeHelpWindow final {
public:
    NativeHelpWindow(NativeCeguiUiSession&,const NativeGameDatabase&,
        NativePalGameIVTextureStorage&,DialogManagerState&,NativeEventHandlerArray&,
        std::uint32_t manager,NativeHelpWindowServices);
    ~NativeHelpWindow();
    void Show(std::uint32_t topic);
    void SetVisible(bool);
    bool Visible()const;
    std::uint32_t FrameAddress()const;
    std::shared_ptr<portable::ControlPageView> Presentation()const;
    NativeHelpSnapshot Snapshot()const;
    bool OwnsActivity(std::uint32_t)const;
    std::uint32_t Callback(std::uint32_t,std::uint32_t);
    std::uint8_t Predicate(std::uint32_t,std::uint32_t,std::uint32_t);
    void Close();
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
