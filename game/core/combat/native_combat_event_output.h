#pragma once
#include <cstdint>
#include <memory>
namespace pal4 {
class NativeScriptEventRouter;
namespace portable {class ControlPageView;}
// Owns the original output controller and its router subscriptions; the view
// only receives labels/text. Close before the encounter router retires.
class NativeCombatEventOutput final {
public:
    NativeCombatEventOutput(NativeScriptEventRouter&,std::shared_ptr<portable::ControlPageView>);
    ~NativeCombatEventOutput();
    NativeCombatEventOutput(const NativeCombatEventOutput&)=delete;
    NativeCombatEventOutput& operator=(const NativeCombatEventOutput&)=delete;
    void Toggle();
    void Hide();
    void Close();
    bool Visible()const noexcept;
    unsigned EntryCount()const;
    unsigned Level()const;
    unsigned SubscriptionCount()const;
    void RethrowError();
private:
    class Impl;std::shared_ptr<Impl> impl_;
};
}
