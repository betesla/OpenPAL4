#pragma once
#include <cstdint>
#include <memory>

namespace pal4 {
namespace portable {class ControlPageView;}
// Source quickCombat layout adapter. Battle scheduling, result and rewards stay
// with the combat service; this owner contains no fallback gameplay behavior.
class NativeQuickCombatWindow final {
public:
    explicit NativeQuickCombatWindow(std::shared_ptr<portable::ControlPageView>);
    ~NativeQuickCombatWindow();
    NativeQuickCombatWindow(const NativeQuickCombatWindow&) = delete;
    NativeQuickCombatWindow& operator=(const NativeQuickCombatWindow&) = delete;
    void SetVisible(bool);
    bool Visible() const;
    std::shared_ptr<portable::ControlPageView> View() const;
    std::uint32_t Address() const;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
