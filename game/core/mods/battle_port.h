#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pal4 {
struct CombatSystemFrameState;
namespace mods {
enum class BattleInput { Command, Skill, Target, Guard, Escape, Confirm, Cancel, Swap };
// 0..7 retain their built-in meanings; 8..63 are opaque service commands.
// A local binding is available only while a signed director owns combat.
struct BattleBindings {
    std::map<std::string,BattleInput,std::less<>> commands;
    bool gamepad{true};
};
struct BattleLabel {
    std::string text;
    int x,y,width,height;
    BattleInput input{};
    bool button{};
};
struct BattlePort {
    virtual ~BattlePort()=default;
    virtual bool advance(CombatSystemFrameState&,float delta)=0;
    virtual bool visible() const noexcept=0;
    virtual const std::vector<BattleLabel>& labels() const noexcept=0;
    virtual void input(BattleInput) noexcept=0;
    virtual const BattleBindings* bindings() const noexcept { return nullptr; }
};
// No VM dependency for standalone, original combat or headless targets.
inline thread_local BattlePort* battlePort{};
}
}
