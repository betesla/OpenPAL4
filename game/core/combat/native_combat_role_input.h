#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace pal4 {
class NativeCombatRoleStateElements;
class NativeCombatPlayerManager;
class NativeScriptEventRouter;
// Synchronous Role intent adapter. Borrows the encounter services; Close must
// precede their retirement. The optional output action must be a real service.
class NativeCombatRoleInput final {
public:
    NativeCombatRoleInput(NativeCombatRoleStateElements&,std::span<const std::uint32_t,131>,
        NativeCombatPlayerManager&,NativeScriptEventRouter&,std::function<void()> toggle_output={});
    ~NativeCombatRoleInput();
    NativeCombatRoleInput(const NativeCombatRoleInput&)=delete;
    NativeCombatRoleInput& operator=(const NativeCombatRoleInput&)=delete;
    void Close();
private:
    class Impl;std::shared_ptr<Impl> impl_;
};
// Typed command used by Role pointer input. No layout, actor eligibility or
// replacement algorithm belongs here; the original event consumers own them.
void DispatchNativeCombatRoleSubstitution(NativeCombatPlayerManager&,
    NativeScriptEventRouter&,std::uint32_t actor);
}
