#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
#include <string>
namespace pal4::rmlui::test {
inline bool MissionLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("MissionWindow")){
        detail::NativeString name(module,"MissionWindow/"+c.name);
        if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;
    }
    return true;
}
// Independent 800x600 reference accumulated from original MissionWindow.xml.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& MissionSourceRectangles(){
    static const std::map<std::string,std::array<float,4>> source{
        {"List",{383,35,300,461}},
        {"ListStory",{53,35,300,461}},
        {"EditDescription",{51,410,292,76}},
        {"BtnMission",{724,165,65,65}},
        {"BtnScenario",{724,221,65,65}},
        {"ImgMission",{67,156,265,191}},
        {"PanelScenario",{8,0,379,509}},
        {"PanelPicture",{39,71,322,328}},
        {"ListWindow",{338,0,379,509}},
        {"PanelDesc",{37,396,325,106}},
        {"ImgDisusedMask",{370,0,319,506}},
    };
    return source;
}
}
