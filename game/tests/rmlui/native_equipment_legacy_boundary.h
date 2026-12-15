#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
#include <string>
namespace pal4::rmlui::test {
inline bool EquipmentLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("EquipmentWindow")){
        detail::NativeString name(module,"EquipmentWindow/"+c.name);
        if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;
    }return true;
}
// Independent original XML reference at 800x600, including ancestor offsets.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& EquipmentSourceRectangles(){
    static const std::map<std::string,std::array<float,4>> source{
        {"List",{379,35,304,135}},
        {"StaticRoleName",{484,9,92,18}},
        {"BtnLeftArrow",{378,2,28,34}},
        {"BtnRightArrow",{652,2,28,34}},
        {"StaticDescription",{387,196,292,73}},
        {"StaticProperty",{387,299,292,73}},
        {"StaticLevel",{23,396,18,76}},
        {"BtnEquipmentClass0",{724,221,65,65}},
        {"BtnEquipmentClass1",{724,276,65,65}},
        {"BtnEquipmentClass2",{724,330,65,65}},
        {"BtnEquipmentClass3",{724,388,65,65}},
        {"BtnEquipmentClass4",{724,445,65,65}},
        {"BtnEquipmentClass5",{724,165,65,65}},
        {"ImageRoleEquip1",{378,401,138,24}},
        {"ImageRoleEquip2",{377,442,138,24}},
        {"ImageRoleEquip3",{540,442,138,24}},
        {"ImageRoleEquip4",{540,401,138,24}},
        {"ImageRoleEquip5",{378,482,138,24}},
        {"ImageRoleEquip6",{540,482,138,24}},
        {"StaticAttr1",{189,392,72,23}},
        {"StaticAttr2",{189,417,72,23}},
        {"StaticAttr3",{189,442,72,23}},
        {"StaticAttr4",{189,467,72,23}},
        {"StaticAttr5",{189,492,72,23}},
        {"StaticAttr6",{283,391,72,23}},
        {"StaticAttr7",{283,417,72,23}},
        {"StaticAttr8",{283,442,72,23}},
        {"StaticAttr9",{283,468,72,23}},
        {"StaticAttr10",{283,493,72,23}},
    };return source;
}
}
