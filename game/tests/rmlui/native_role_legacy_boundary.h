#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
namespace pal4::rmlui::test {
inline bool RoleLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("RoleStateWindow")){
        detail::NativeString name(module,"roleStateWindow/"+c.name);
        if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;
    }
    return true;
}
// Independent 800x600 reference from original roleStateWindow.xml UnifiedAreaRect.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& RoleSourceRectangles(){
    static const std::map<std::string,std::array<float,4>> source{
        {"RolePanel1",{37,0,160,315}},
        {"RoleLevel1",{158,29,18,71}},
        {"RoleWater1",{122,323,29,17}},
        {"RoleFire1",{158,351,29,17}},
        {"RoleThunder1",{147,396,29,17}},
        {"RoleWind1",{101,395,29,17}},
        {"RoleDust1",{90,352,29,17}},
        {"jing1",{84,229,80,14}},
        {"shen1",{84,279,80,14}},
        {"qi1",{84,254,80,14}},
        {"ImgHp1",{74,245,102,3}},
        {"ImgMp1",{74,295,102,3}},
        {"ImgRage1",{74,270,102,3}},
        {"xiakuang1",{37,315,160,199}},
        {"ImgCurtain1",{37,0,160,50}},
        {"baise1",{46,21,138,480}},
        {"RoleName1",{48,4,133,18}},
        {"RolePanel2",{198,0,160,315}},
        {"RoleLevel2",{319,29,18,71}},
        {"RoleWater2",{283,323,29,17}},
        {"RoleFire2",{319,351,29,17}},
        {"RoleThunder2",{308,396,29,17}},
        {"RoleWind2",{262,395,29,17}},
        {"RoleDust2",{251,352,29,17}},
        {"jing2",{245,229,80,14}},
        {"shen2",{245,279,80,14}},
        {"qi2",{245,254,80,14}},
        {"ImgHp2",{235,245,102,3}},
        {"ImgMp2",{235,295,102,3}},
        {"ImgRage2",{235,270,102,3}},
        {"xiakuang2",{198,315,160,199}},
        {"ImgCurtain2",{198,0,160,50}},
        {"baise2",{208,21,138,480}},
        {"RoleName2",{209,4,133,18}},
        {"RolePanel3",{359,0,160,315}},
        {"RoleLevel3",{480,29,18,71}},
        {"RoleWater3",{444,323,29,17}},
        {"RoleFire3",{480,351,29,17}},
        {"RoleThunder3",{469,396,29,17}},
        {"RoleWind3",{423,395,29,17}},
        {"RoleDust3",{412,352,29,17}},
        {"jing3",{406,229,80,14}},
        {"shen3",{406,279,80,14}},
        {"qi3",{406,254,80,14}},
        {"ImgHp3",{396,245,102,3}},
        {"ImgMp3",{396,295,102,3}},
        {"ImgRage3",{396,270,102,3}},
        {"xiakuang3",{359,315,160,199}},
        {"ImgCurtain3",{359,0,160,50}},
        {"baise3",{368,21,138,480}},
        {"RoleName3",{370,4,133,18}},
        {"RolePanel4",{520,0,160,315}},
        {"RoleLevel4",{641,29,18,71}},
        {"RoleWater4",{605,323,29,17}},
        {"RoleFire4",{641,351,29,17}},
        {"RoleThunder4",{630,396,29,17}},
        {"RoleWind4",{584,395,29,17}},
        {"RoleDust4",{573,352,29,17}},
        {"jing4",{567,229,80,14}},
        {"shen4",{567,279,80,14}},
        {"qi4",{567,254,80,14}},
        {"ImgHp4",{557,245,102,3}},
        {"ImgMp4",{557,295,102,3}},
        {"ImgRage4",{557,270,102,3}},
        {"xiakuang4",{520,315,160,199}},
        {"ImgCurtain4",{520,0,160,50}},
        {"baise4",{529,21,138,480}},
        {"RoleName4",{531,4,133,18}},
    };
    return source;
}
}
