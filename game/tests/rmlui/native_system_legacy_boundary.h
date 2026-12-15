#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
namespace pal4::rmlui::test {
inline bool SystemLegacyLayoutAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");const auto wm=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto& c:source.ControlTree("SystemSetting")){detail::NativeString name(module,"SystemSetting/"+c.name);if(detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,name.Data()))return false;}return true;
}
// Independent original SystemSetting.xml at 800x600, ancestor offsets/max sizes included.
// ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline const std::map<std::string,std::array<float,4>>& SystemSourceRectangles(){static const std::map<std::string,std::array<float,4>> source{
    {"Root",{0,0,800,536}},
    {"SaveWindow0",{42,2,640,524}},
    {"SaveWindowzhong",{43,40,639,387}},
    {"SaveWindowxia",{42,428,640,12}},
    {"SaveWindow2",{55,439,613,17}},
    {"SaveWindow1",{43,432,640,94}},
    {"ImgDataMask",{119,433,119,88}},
    {"StaticDataMask",{157,476,42,17}},
    {"anniuxiatiao",{43,503,639,7}},
    {"anniushangtiao",{43,453,639,7}},
    {"BtnData0",{45,456,64,51}},
    {"BtnData1",{109,456,64,51}},
    {"BtnData2",{171,456,64,51}},
    {"BtnData4",{297,456,64,51}},
    {"BtnData5",{360,456,64,51}},
    {"BtnData6",{423,456,64,51}},
    {"BtnData7",{486,456,64,51}},
    {"BtnData8",{550,456,64,51}},
    {"BtnData9",{614,456,64,51}},
    {"BtnData3",{234,456,64,51}},
    {"List",{42,38,636,393}},
    {"cucunyouxi",{0,0,51,236}},
    {"kuang",{720,163,80,374}},
    {"BtnSaveData",{743,187,52,52}},
    {"BtnLoadData",{729,278,52,52}},
    {"BtnSystemSetting",{744,360,52,52}},
    {"BtnExit",{732,437,60,60}},
    {"SettingWindow2",{41,259,641,227}},
    {"SaveWindowshang12",{42,259,640,38}},
    {"StaticInfo8",{431,298,230,23}},
    {"StaticInfo9",{431,322,230,23}},
    {"StaticInfo10",{431,346,230,23}},
    {"StaticInfo11",{431,370,230,23}},
    {"StaticInfo12",{431,394,230,23}},
    {"StaticInfo13",{431,418,230,23}},
    {"StaticInfo14",{431,441,230,23}},
    {"StaticInfo1",{131,298,220,23}},
    {"StaticInfo2",{131,322,220,23}},
    {"StaticInfo3",{131,346,220,23}},
    {"StaticInfo4",{131,370,220,23}},
    {"StaticInfo5",{131,394,220,23}},
    {"StaticInfo6",{131,418,220,23}},
    {"StaticInfo7",{131,441,220,23}},
    {"xia3",{42,297,641,178}},
    {"SettingWindow1",{41,126,642,135}},
    {"xia2",{42,164,640,95}},
    {"BtnSeq1",{153,169,79,32}},
    {"BtnSeq2",{234,169,79,32}},
    {"BtnSeq3",{315,169,79,32}},
    {"BtnAuto1",{153,210,79,32}},
    {"BtnAuto2",{234,210,79,32}},
    {"BtnAuto3",{315,210,79,32}},
    {"BtnClip1",{503,169,79,32}},
    {"BtnClip2",{584,169,79,32}},
    {"BtnIntro2",{584,210,79,32}},
    {"BtnIntro1",{503,210,79,32}},
    {"SaveWindowshang11",{42,126,640,38}},
    {"SettingWindow0",{41,0,643,126}},
    {"xia",{42,39,641,87}},
    {"ScroolAudio2",{255,76,323,38}},
    {"ScroolAudio1",{254,38,323,38}},
    {"zi",{110,36,61,75}},
    {"Savewindowblanknew",{9,0,700,39}},
};return source;}
}
