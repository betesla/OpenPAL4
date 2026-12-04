#pragma once
#include "core/combat/native_combat_end_sequence.h"
#include "ui/game/native_quick_combat_window.h"
#include "core/combat/native_combat_system_image.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::test {
inline void VerifyNativeCombatQuickUi(NativeCombatEndSequence& sequence,
    NativeCombatSystemImage& image,std::shared_ptr<portable::ControlPageView> view,
    const std::filesystem::path& output){
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    check(!image.Mode()&&image.State()==7u,"Quick UI fixture retains original pre-ready request state7");
    const auto state=image.State();
    NativeQuickCombatWindow quick(std::move(view));
    (void)sequence.CloseUi();image.Mode()=1u;
    struct Cleanup {
        NativeCombatEndSequence& sequence;NativeCombatSystemImage& image;NativeQuickCombatWindow& quick;
        ~Cleanup(){quick.SetVisible(false);try{sequence.BindQuickFrame(nullptr);}catch(...){}image.Mode()=0u;}
    } cleanup{sequence,image,quick};
    sequence.BindQuickFrame(&quick);
    check(sequence.ShowUi()==1u&&quick.Visible(),"original quick Show reaches actual RmlUi frame owner");
    bool rejected{};try{sequence.BindQuickFrame(nullptr);}catch(const std::logic_error&){rejected=true;}
    check(rejected,"visible Quick owner cannot be unbound");
    check(sequence.CloseUi()==1u&&!quick.Visible(),"original quick Close hides actual frame");
    check(sequence.ShowUi()==1u&&quick.Visible(),"original quick Show reopens same frame");
    (void)sequence.CloseUi();sequence.BindQuickFrame(nullptr);image.Mode()=0u;
    check(sequence.ShowUi()==1u&&image.State()==state,"normal UI can resume without changing battle scheduler");
    std::ofstream report(output/"quick-combat-ui-events.json");
    report<<"{\"status\":\"passed\",\"original_show_close\":true,\"reopened\":true,"
        "\"actual_rmlui_owner\":true,\"normal_ui_restored\":true,\"direct_ui_mode_fixture\":true,"
        "\"actual_quick_combat\":false,\"framebuffer_verified\":false,\"startup_state\":"<<state<<",\"all_ui_migrated\":false}";
    check(bool(report),"Quick UI event receipt written");
}
}
