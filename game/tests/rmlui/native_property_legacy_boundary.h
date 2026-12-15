#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
#include <string>
namespace pal4::rmlui::test {
inline bool PropertyLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("PropertyWindow")){
        detail::NativeString name(module,"PropertyWindow/"+c.name);
        if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;
    }return true;
}
// Independent original XML reference at 800x600, including ancestor offsets.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& PropertySourceRectangles(){
    static const std::map<std::string,std::array<float,4>> source{
        {"Root",{0,0,800,536}},
        {"NewProp",{724,165,65,65}},
        {"PropCure",{724,221,65,65}},
        {"Attack",{724,276,65,65}},
        {"Auxiliary",{724,332,65,65}},
        {"PropMaterial",{724,388,65,65}},
        {"PropScenario",{724,445,65,65}},
        {"PropertyWindow",{338,0,379,240}},
        {"shang",{338,0,379,37}},
        {"biatou",{378,6,302,27}},
        {"PropertyText",{484,9,92,20}},
        {"PropertyLeftArrowButton",{378,2,28,34}},
        {"PropertyRightArrowButton",{652,2,28,34}},
        {"zhong",{338,221,379,15}},
        {"zhongkuang",{369,36,321,185}},
        {"PropertyList",{377,35,306,189}},
        {"PropertyWindow2",{369,236,321,131}},
        {"PropertyDescription",{387,250,292,99}},
        {"PropertyWindow3",{369,366,321,105}},
        {"PropertyProp",{387,381,292,73}},
        {"PropertyClassImage",{0,0,51,236}},
    };return source;
}
}
