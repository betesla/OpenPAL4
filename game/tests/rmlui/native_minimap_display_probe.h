#pragma once

#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_widget_images.h"
#include "ui/game/native_control_page_binding.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace pal4::rmlui::test {
// Component evidence only. No scene action, map renderer or game owner is faked.
template<class Render>
void ProbeMinimapDisplay(NativeCeguiUiSession& ui, HMODULE dll,
    const std::shared_ptr<NativeControlPageBinding>& portrait,
    const std::filesystem::path& output, Render render) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    // The loaded original minimap is still visible at (0,0) in this fixture.
    const auto original_pixels=render();
    auto page=ui.UiPresentation()->CreateMinimap();
    check(page==ui.UiPresentation()->Minimap()&&page==ui.UiPresentation()->CreateMinimap(),"minimap factory lifetime");
    auto map=std::make_shared<NativeControlPageBinding>("minimap/",page,[&ui](auto member){return ui.ReadUiResource(member);});
    const auto manager=detail::Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto get=detail::Export<void* (__thiscall*)(void*,const void*)>(dll,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z");
    const auto rect=detail::Export<void* (__thiscall*)(const void*,void*)>(dll,"?getUnclippedPixelRect@Window@CEGUI@@QBE?AVRect@2@XZ");
    page->SetPresented(true);
    const auto require_hit=[&](const auto& view,std::string_view name){
        const auto r=view->Rectangle(name);bool hit{};
        for(float y=r[1]+1;y<r[1]+r[3]&&!hit;y+=2)for(float x=r[0]+1;x<r[0]+r[2];x+=2)
            if(view->HitControl(x,y)==name){hit=true;break;}
        check(hit,"independent HUD documents intercepted another page's button");
    };
    require_hit(portrait->view,"BtnRun");require_hit(page,"BtnMinimap");
    std::ofstream geometry(output/"minimap-geometry.json");geometry<<'[';
    unsigned count{};bool equal=true;
    for(const char* name:{"Root","zhujiemian","ImgMinimap","zhuoxia1","zuoxia1","StaticScene","BtnMinimap","dituanniudi1","BtnSkill","BtnMarker"}) {
        detail::NativeString source(dll,std::string("minimap/")+name);
        const auto window=reinterpret_cast<std::uint32_t>(get(manager,source.Data()));map->RegisterWindow(window,name);
        // CEGUI 0.4 Rect storage is top,bottom,left,right.
        std::array<float,4> raw{};rect(reinterpret_cast<const void*>(window),raw.data());
        const std::array<float,4> old{raw[2],raw[0],raw[3]-raw[2],raw[1]-raw[0]};
        const auto modern=page->Rectangle(name);
        if(count++)geometry<<',';
        geometry<<"{\"control\":\""<<name<<"\",\"source\":["<<old[0]<<','<<old[1]<<','<<old[2]<<','<<old[3]<<"],\"view\":["<<modern[0]<<','<<modern[1]<<','<<modern[2]<<','<<modern[3]<<"]}";
        for(unsigned i=0;i<4;++i)equal=equal&&std::abs(old[i]-modern[i])<.025f;
    }
    geometry<<']';geometry.close();check(bool(geometry),"minimap geometry diagnostic");
    check(equal,"minimap source geometry differs (see minimap-geometry.json)");

    {
    NativeCeguiWidgetImages source(dll),images(dll,portrait,map);
    const auto run=ui.SceneHudRunButtonAddress(),skill=map->Window("BtnSkill"),legacy=map->Window("BtnMinimap");
    using State=MinimapButtonImageState;
    const auto old_run=source.ButtonImage(run,"Self",State::Highlight);
    const auto old_skill=source.ButtonImage(skill,"Self",State::Highlight);
    const auto old_legacy=source.ButtonImage(legacy,"Self",State::Highlight);
    const auto a=images.Image("zhujiemian0","pao2"),b=images.Image("zhujiemian0","zou2");
    images.SetButtonImage(run,"Self",State::Highlight,a);
    images.SetButtonImage(skill,"Self",State::Highlight,b);
    check(images.ButtonImage(run,"Self",State::Highlight)==a&&images.ButtonImage(skill,"Self",State::Highlight)==b,"two-page image identity routing");
    check(source.ButtonImage(run,"Self",State::Highlight)==old_run&&source.ButtonImage(skill,"Self",State::Highlight)==old_skill,"two-page values wrote legacy widgets");
    check(portrait->view->Snapshot().controls.at("BtnRun").button_image_overrides[1]!=page->Snapshot().controls.at("BtnSkill").button_image_overrides[1],"two-page skin values aliased");
    images.ApplyButtonColor(skill,{.2f,.4f,.6f,.8f});images.RequestRedraw(skill);
    check(page->Snapshot().controls.at("BtnSkill").image_colour==std::array<float,4>{.2f,.4f,.6f,.8f},"secondary image colour routing");
    // No CEGUI module is available to this resource path. The fixture still
    // owns real old widgets solely as an independent no-write oracle.
    {
        NativeCeguiWidgetImages ordinary(nullptr,portrait,map);
        const auto set=ordinary.Imageset("zhujiemian0");
        const auto first=ordinary.Image(set,"pao2"),second=ordinary.Image(set,"zou2");
        check(first!=second&&first!=a&&second!=b,"ordinary images alias old DLL resources");
        check(NativeCeguiWidgetImages(nullptr,portrait,map).Image("zhujiemian0","pao2")==first,"ordinary source image identity lost across adapters");
        const auto before_run=portrait->view->Snapshot().controls.at("BtnRun").button_image_overrides[1];
        const auto before_skill=page->Snapshot().controls.at("BtnSkill").button_image_overrides[1];
        ordinary.SetButtonImage(run,"Self",State::Highlight,first);
        ordinary.SetButtonImage(skill,"Self",State::Highlight,second);
        check(ordinary.ButtonImage(run,"Self",State::Highlight)==first&&ordinary.ButtonImage(skill,"Self",State::Highlight)==second,"ordinary two-page image routing");
        check(portrait->view->Snapshot().controls.at("BtnRun").button_image_overrides[1]==before_run&&page->Snapshot().controls.at("BtnSkill").button_image_overrides[1]==before_skill,"ordinary source resources differ from original images");
        check(source.ButtonImage(run,"Self",State::Highlight)==old_run&&source.ButtonImage(skill,"Self",State::Highlight)==old_skill,"ordinary source resources wrote old controls");
        bool unbound{};try{NativeCeguiWidgetImages(nullptr,portrait).SetButtonImage(legacy,"Self",State::Highlight,first);}catch(const std::logic_error&){unbound=true;}
        check(unbound,"ordinary resource ID reached an unbound old widget");
        images.SetButtonImage(run,"Self",State::Highlight,a);images.SetButtonImage(skill,"Self",State::Highlight,b);
    }
    // A window without a selected binding retains the original DLL path.
    NativeCeguiWidgetImages mixed(dll,portrait);
    mixed.SetButtonImage(legacy,"Self",State::Highlight,a);
    check(source.ButtonImage(legacy,"Self",State::Highlight)==a,"unbound image route lost original consumer");
    mixed.SetButtonImage(legacy,"Self",State::Highlight,old_legacy);
    auto duplicate=std::make_shared<NativeControlPageBinding>("portrait/",portrait->view,[&ui](auto member){return ui.ReadUiResource(member);});
    duplicate->RegisterWindow(run,"BtnRun");bool rejected{};
    try{NativeCeguiWidgetImages(dll,portrait,duplicate).RequestRedraw(run);}catch(const std::logic_error&){rejected=true;}
    check(rejected,"ambiguous page image ownership accepted");
    NativeCeguiWidgetImages(dll,portrait,portrait).RequestRedraw(run);
    }
    check(ui.SetMinimapLayoutVisible(false),"hide legacy minimap before modern framebuffer");
    check(!detail::Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(
        reinterpret_cast<const void*>(ui.MinimapRootAddress()),false),"legacy minimap still presented in component");
    page->SetText("StaticScene","Minimap source layout");
    page->SetPosition("Root",{0,397});
    require_hit(portrait->view,"BtnRun");require_hit(page,"BtnMinimap");
    const auto pixels=render();
    const auto lit=[](const auto& image,unsigned x,unsigned y){const auto i=(y*800+x)*4;return image[i]||image[i+1]||image[i+2];};
    unsigned top_columns{},left_rows{};
    for(unsigned x=0;x<176;++x){bool old{},modern{};for(unsigned y=0;y<11;++y){old=old||lit(original_pixels,x,y);modern=modern||lit(pixels,x,y+397);}if(old){++top_columns;check(modern,"minimap top frame did not span original source columns");}}
    for(unsigned y=11;y<144;++y){bool old{},modern{};for(unsigned x=0;x<13;++x){old=old||lit(original_pixels,x,y);modern=modern||lit(pixels,x,y+397);}if(old){++left_rows;check(modern,"minimap left frame did not span original source rows");}}
    check(top_columns>=160&&left_rows>=120,"original minimap frame coverage oracle missing");
    std::ofstream capture(output/"hud-minimap-display.rgba",std::ios::binary);
    capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());capture.close();
    check(bool(capture)&&pixels.size()==800*600*4,"minimap actual framebuffer");
    const auto before=page->Snapshot();page->SetPresented(false);
    check(!page->Snapshot().document_open,"minimap document not released");page->SetPresented(true);
    check(page->Snapshot().controls.at("BtnSkill").button_image_overrides==before.controls.at("BtnSkill").button_image_overrides,"minimap skin lost on reopen");
    check(render()==pixels,"minimap reopen framebuffer differs");
    page->SetPresented(false);map.reset();page.reset();
    check(!ui.UiPresentation()->Minimap(),"minimap factory retains retired owner");
    std::ofstream receipt(output/"minimap-display.json");
    receipt<<"{\"source_geometry_controls\":"<<count<<",\"source_geometry_equal\":true,\"source_frame_top_columns\":"<<top_columns<<",\"source_frame_left_rows\":"<<left_rows<<",\"source_frame_coverage\":true,\"null_module_source_resources\":true,\"stable_source_resource_ids\":true,\"unbound_source_resource_rejected\":true,\"dual_image_routing\":true,\"legacy_route\":true,\"duplicate_owner_rejected\":true,\"close_reopen\":true,\"game_minimap_enabled\":false}";
    check(bool(receipt),"minimap display receipt");
}
} // namespace pal4::rmlui::test
