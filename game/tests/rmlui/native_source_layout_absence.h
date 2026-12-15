#pragma once
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
namespace pal4::rmlui::test {
// Absence of the module proves absence of its registry only when the session
// also owns no actual System, renderer or provider. Never load a DLL to inspect
// ordinary presentation. Explicit oracle hosts still query the real registry.
inline bool LegacyUiObjectsAbsent(const NativeCeguiUiSession& ui){
    if(GetModuleHandleA("CEGUIBase.dll"))return false;
    if(ui.SystemAddress()||ui.LegacyRendererPresent()||ui.LegacyProviderAddress()||ui.HasDesktop())
        throw std::runtime_error("legacy UI ownership without its actual module");
    return true;
}
inline bool LegacyWindowAbsent(NativeCeguiUiSession& ui,std::string_view value){
    if(LegacyUiObjectsAbsent(ui))return true;
    if(!ui.SystemAddress())throw std::runtime_error("unexpected CEGUI module without reference System");
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    pal4::detail::NativeString name(module,value);
    return !pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,name.Data());
}
inline bool SourceLayoutAbsent(NativeCeguiUiSession& ui,std::string_view layout,std::string_view source_prefix={}){
    portable::DialogAssets assets([&ui](auto member){return ui.ReadUiResource(member);});
    const auto controls=assets.ControlTree(layout);
    if(controls.empty())throw std::runtime_error("source absence check needs its XML controls");
    for(const auto& c:controls)
        if(!LegacyWindowAbsent(ui,(source_prefix.empty()?std::string(layout)+"/":std::string(source_prefix))+c.name))return false;
    return true;
}
}
