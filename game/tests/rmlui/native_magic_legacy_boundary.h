#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <map>
#include <array>
#include <string>
namespace pal4::rmlui::test {
inline bool MagicLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("MagicWindow")){
        detail::NativeString name(module,"magicWindow/"+c.name);
        if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;
    }
    return true;
}
// Independent reference from magicWindow.xml at 800x600, including parent offsets.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& MagicSourceRectangles(){
    static const std::map<std::string,std::array<float,4>> source{
        {"BtnStunt",{724,165,65,65}},
        {"BtnMagicWater",{724,221,65,65}},
        {"BtnMagicFire",{724,276,65,65}},
        {"BtnMagicThunder",{724,332,65,65}},
        {"BtnMagicAir",{724,388,65,65}},
        {"BtnMagicEarth",{724,445,65,65}},
        {"StaticMagicName0",{415,66,100,24}},
        {"StaticMagicName1",{415,95,100,24}},
        {"StaticMagicName2",{415,124,100,24}},
        {"StaticMagicName3",{415,153,100,24}},
        {"StaticMagicName4",{415,182,100,24}},
        {"StaticMagicName5",{415,211,100,24}},
        {"BtnMagicPoint0",{546,65,110,23}},
        {"BtnMagicPoint1",{547,94,110,23}},
        {"BtnMagicPoint2",{547,124,110,23}},
        {"BtnMagicPoint3",{547,153,110,23}},
        {"BtnMagicPoint4",{547,182,110,23}},
        {"BtnMagicPoint5",{547,211,110,23}},
        {"BtnStunt0",{423,66,213,22}},
        {"BtnStunt1",{423,95,213,22}},
        {"BtnStunt2",{423,124,213,22}},
        {"BtnStunt3",{423,153,213,22}},
        {"BtnStunt4",{423,182,213,22}},
        {"BtnStunt5",{423,211,213,22}},
        {"BtnStunt6",{423,240,213,22}},
        {"BtnLeft",{378,2,28,34}},
        {"BtnRight",{652,2,28,34}},
        {"EditInfo",{387,289,292,99}},
        {"EditProp",{387,420,292,73}},
    };return source;
}
inline const std::array<std::array<float,2>,7>& MagicSourceStuntSizes(){
    static const std::array<std::array<float,2>,7> source{{
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
        {0.563492063f,0.0924369748f},
    }};return source;
}
}
