#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
#include <cmath>
namespace pal4::rmlui::test {
inline bool SelectorLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("RoleSelectorWindow")){detail::NativeString name(module,"RoleSelectorWindow/"+c.name);if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data()))return false;}return true;
}
// Independent original XML rectangles at 800x600, ancestor offsets/max sizes included.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& SelectorSourceRectangles(){static const std::map<std::string,std::array<float,4>> source{
    {"Root",{0,0,800,600}},
    {"RoleSelector",{13,69,673,400}},
    {"PanelRole3",{517,86,166,336}},
    {"ImgRole3",{537,105,126,283}},
    {"StaticRoleState3",{522,311,154,76}},
    {"StaticHp3",{566,313,80,14}},
    {"StaticRage3",{566,338,80,14}},
    {"StaticMp3",{566,363,80,14}},
    {"hei19",{555,329,102,2}},
    {"hei2023",{555,354,102,2}},
    {"hei20242527",{555,379,102,2}},
    {"ImgHp3",{555,329,102,2}},
    {"ImgRage3",{555,354,102,2}},
    {"ImgMp3",{555,379,102,2}},
    {"PanelRole2",{351,86,166,336}},
    {"ImgRole2",{371,105,126,283}},
    {"StaticRoleState2",{356,311,154,76}},
    {"StaticHp2",{400,313,80,14}},
    {"StaticRage2",{400,338,80,14}},
    {"StaticMp2",{400,363,80,14}},
    {"hei18",{389,329,102,2}},
    {"hei2022",{389,354,102,2}},
    {"hei20242526",{389,379,102,2}},
    {"ImgHp2",{389,329,102,2}},
    {"ImgRage2",{389,354,102,2}},
    {"ImgMp2",{389,379,102,2}},
    {"PanelRole0",{19,86,166,336}},
    {"ImgRole0",{39,105,126,283}},
    {"StaticRoleState0",{25,311,154,76}},
    {"StaticHp0",{69,313,80,14}},
    {"StaticRage0",{69,338,80,14}},
    {"StaticMp0",{69,363,80,14}},
    {"hei",{58,329,102,2}},
    {"hei20",{58,354,102,2}},
    {"hei2024",{58,379,102,2}},
    {"ImgHp0",{58,329,102,2}},
    {"ImgRage0",{58,354,102,2}},
    {"ImgMp0",{58,379,102,2}},
    {"PanelRole1",{185,86,166,336}},
    {"ImgRole1",{205,105,126,283}},
    {"StaticRoleState1",{190,311,154,76}},
    {"StaticHp1",{234,313,80,14}},
    {"StaticRage1",{234,338,80,14}},
    {"StaticMp1",{234,363,80,14}},
    {"hei17",{223,329,102,2}},
    {"hei2021",{223,354,102,2}},
    {"hei202425",{223,379,102,2}},
    {"ImgHp1",{223,329,102,2}},
    {"ImgRage1",{223,354,102,2}},
    {"ImgMp1",{223,379,102,2}},
    {"PanelClose",{282,411,129,54}},
    {"BtnClose",{328,418,40,40}},
    {"BtnRole1",{202,126,129,257}},
    {"BtnRole2",{368,126,129,257}},
    {"BtnRole3",{534,126,129,257}},
    {"BtnRole0",{36,126,129,257}},
};return source;}
inline std::array<float,4> SelectorSourceBox(const std::string& name,unsigned count,float ratio=1.f){
    const auto& source=SelectorSourceRectangles();auto r=source.at(name);const auto first=count<=2?1u:0u;
    if(!name.empty()&&name.back()>='0'&&name.back()<='3'){const auto i=unsigned(name.back()-'0');const auto slot=first+i;if(slot<4){const auto prefix=name.starts_with("BtnRole")?"BtnRole":"PanelRole";r[0]+=source.at(std::string(prefix)+std::to_string(slot))[0]-source.at(std::string(prefix)+std::to_string(i))[0];}}
    if((name=="PanelClose"||name=="BtnClose")&&count){const auto first_x=source.at("PanelRole"+std::to_string(first))[0],last_x=source.at("PanelRole"+std::to_string(first+count-1))[0];const auto x=std::floor((last_x+166-first_x)*.5f+first_x-129*.5f-13+.5f)+13;r[0]+=x-source.at("PanelClose")[0];}
    if(name.starts_with("ImgHp")||name.starts_with("ImgMp")||name.starts_with("ImgRage"))r[2]=std::floor(r[2]*ratio+.5f);
    return r;
}
}
