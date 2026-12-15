#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
namespace pal4::rmlui::test {
inline bool PopupLegacyLayoutAbsent(NativeCeguiUiSession& ui,unsigned dynamic_count){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto present=[&](std::string_view value){detail::NativeString name(module,value);return detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data());};
    for(const auto* name:{"menuWindow/Root","menuWindow/PanelMenu","menuWindow/BtnModel"})if(present(name))return false;
    for(unsigned i=0;i<dynamic_count;++i)if(present("popItem_"+std::to_string(i)))return false;
    return true;
}
// Original menuWindow.xml: PanelMenu width76, BtnModel local {6,5,63,28}.
// Independent reference; ui.cpk SHA256 a81ae971616af98dd8550100bc9607fd2f4238a097f2ea1db55f24754bee7522.
inline std::array<float,4> PopupSourceButton(float x,float y,unsigned index){return {x+6,y+5+28*index,63,28};}
}
