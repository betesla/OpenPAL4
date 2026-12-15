#pragma once
#include "native_source_layout_absence.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/dialog_assets.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <map>
namespace pal4::rmlui::test {
using HudSourceOracle=std::map<std::string,std::array<float,4>>;
inline bool HudLegacyLayoutsAbsent(NativeCeguiUiSession& ui){
    if(LegacyUiObjectsAbsent(ui))return true;
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto wm=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto layout:{"portrait","minimap"})for(const auto& c:source.ControlTree(layout)){
        pal4::detail::NativeString name(module,std::string(layout)+"/"+c.name);
        if(pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,name.Data()))return false;
    }
    return true;
}
inline HudSourceOracle OriginalHudGeometry(NativeCeguiUiSession& ui){
    HudSourceOracle result;const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto wm=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});
    for(const auto layout:{"portrait","minimap"})for(const auto& c:source.ControlTree(layout)){
        const auto full=std::string(layout)+"/"+c.name;pal4::detail::NativeString name(module,full);
        const auto w=pal4::detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(wm,name.Data());
        std::array<float,4> r{};pal4::detail::Export<void* (__thiscall*)(const void*,void*)>(module,"?getUnclippedPixelRect@Window@CEGUI@@QBE?AVRect@2@XZ")(w,r.data());
        result.emplace(full,std::array<float,4>{r[2],r[0],r[3]-r[2],r[1]-r[0]});
    }
    return result;
}
}
