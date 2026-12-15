#pragma once
#include "ui/game/native_quick_combat_window.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/control_page_view.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::rmlui::test {
// Explicit presentation fixture in a real loaded player. It does not enter
// Quick gameplay or supply missing battle services/results.
template<class Capture>
void VerifyNativeQuickCombatView(INativeUiPresentation& presentation,
    const std::filesystem::path& output,Capture capture) {
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    const auto hud=presentation.SceneHud(),map=presentation.Minimap();
    const bool hud_visible=hud&&hud->Presented(),map_visible=map&&map->Presented();
    struct Restore {
        std::shared_ptr<portable::ControlPageView> hud,map;bool h,m;
        ~Restore(){if(hud)hud->SetPresented(h);if(map)map->SetPresented(m);}
    } restore{hud,map,hud_visible,map_visible};
    if(hud)hud->SetPresented(false);
    if(map)map->SetPresented(false);
    auto view=presentation.CreateQuickCombat();
    const auto address_check=[&](const NativeQuickCombatWindow& window){
        check(window.Address()!=0u&&*reinterpret_cast<const unsigned*>(window.Address()+36u)==0u,
              "ordinary Quick view has no legacy root");
    };
    {
        NativeQuickCombatWindow window(view);address_check(window);
        check(!window.Visible(),"Quick view begins hidden");
        window.SetVisible(true);
        check(view->Rectangle("PanelCombat")==std::array<float,4>{299,172,232,140}&&
              view->Rectangle("tianhe1")==std::array<float,4>{321,196,185,98},
              "Quick panel and animation use source XML geometry");
        capture(output/"quick-view-frame0.rgba");
        presentation.AdvanceTime(.21f);capture(output/"quick-view-frame1.rgba");
        presentation.AdvanceTime(.2f);capture(output/"quick-view-frame2.rgba");
        window.SetVisible(false);
        check(!view->Presented()&&!view->Snapshot().document_open,"Quick close retires document");
        window.SetVisible(true);capture(output/"quick-view-reopened.rgba");
        check(window.Visible(),"Quick document reopens");
    }
    check(!view->Presented()&&!view->Snapshot().document_open,"Quick owner destruction closes view");
    view.reset();
    auto replacement=presentation.CreateQuickCombat();
    {NativeQuickCombatWindow window(replacement);window.SetVisible(true);address_check(window);
     capture(output/"quick-view-recreated.rgba");}
    check(!replacement->Presented(),"replacement Quick owner retires");
    std::ofstream report(output/"gameplay.json");
    report<<"{\"status\":\"passed\",\"scope\":\"actual player Quick Combat presentation component\","
              "\"source_geometry_verified\":true,\"legacy_root_absent\":true,\"hud_hidden\":true,"
              "\"close_reopen_recreate\":true,\"presentation_fixture\":true,\"actual_quick_combat\":false,"
              "\"all_ui_migrated\":false}";
    check(bool(report),"Quick view evidence written");
}
}
