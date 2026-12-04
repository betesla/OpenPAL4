#pragma once
#include "core/session/modern_gamepad_input.h"
#include <functional>
#include <string_view>
namespace pal4 {
class NativeCeguiUiSession;
class NativeModernGamepadUi final {
public:
    explicit NativeModernGamepadUi(NativeCeguiUiSession& ui):ui_(ui){}
    modern::Context Query(bool gameplay,bool system,bool combat);
    void Dispatch(const modern::Output&,const std::function<void(unsigned,bool)>& key);
    bool Visible(std::string_view);
    void BindCombatCenter(std::function<void()> callback){combat_center_=std::move(callback);}
private:
    std::uint32_t Find(std::string_view);
    bool Available(std::string_view);
    bool Click(std::string_view);
    bool Role(bool next);
    void Page(bool main,int delta,const std::function<void(unsigned,bool)>& key);
    NativeCeguiUiSession& ui_;
    modern::Context context_{};
    bool menu_confirm_{}; // Own the Enter release after a menu A press changes pages.
    int main_page_{-1},sub_page_{};
    std::function<void()> combat_center_;
};
}
