#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {
namespace portable {class ControlPageView;}
class NativeUiFrameUpdate;
enum class NativeStatusWindowKind {click,repeat};
// Native record/callback ownership around the recovered window rules. No game
// stats, effects or result policy belong to the injected ordinary view.
class NativeStatusWindow final {
public:
    class Runtime;
    NativeStatusWindow(NativeStatusWindowKind,std::shared_ptr<portable::ControlPageView>,
        NativeUiFrameUpdate&,std::uint32_t manager,std::function<void(bool)> scene_ui);
    ~NativeStatusWindow();
    void SetVisible(bool);
    bool Visible()const;
    void ConfirmGamepad();
    bool PositionInRange();
    float Progress()const;
    std::uint32_t Address()const;
private:
    std::unique_ptr<Runtime> runtime_;
};
}
