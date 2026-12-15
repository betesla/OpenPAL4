#pragma once
#include "native_hud_legacy_boundary.h"
#include "ui/rmlui/host/win32_ui.h"
#include "core/scene/native_scene_hud_input.h"
#include "core/characters/pal_actor_control.h"
#include <fstream>
#include <rwcore.h>
#include <cmath>
namespace pal4::rmlui::test {
template<class Frame,class Stats>
void ProbeHudSourceRetirement(const std::filesystem::path& root,const std::filesystem::path& assets,
    const std::filesystem::path& out,Frame& frame,Stats& stats,const HudSourceOracle& oracle){
    const auto check=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};
    check(oracle.size()==22,"HUD original control oracle incomplete");
    NativeCeguiUiSession ui;
    check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"source HUD session resources");
    ui.SetUiPresentation(CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"source-rmlui.log").string(),[](int){},[&](auto member){return ui.ReadUiResource(member);}));
    const auto load=[&]{if(!ui.LoadOriginalMinimapLayout(root)||!ui.LoadOriginalSceneHudLayout())throw std::runtime_error(ui.LastError());
        check(!ui.SceneHudRootAddress()&&!ui.MinimapRootAddress()&&ui.SceneHudRootIdentity()&&ui.MinimapRootIdentity()&&ui.SceneHudRootIdentity()!=ui.MinimapRootIdentity()&&HudLegacyLayoutsAbsent(ui),"source HUD created old controls or invalid identity");};
    load();check(!ui.HasSceneHudView(),"source HUD input selected before owner binding");
    auto hud=ui.UiPresentation()->SceneHud(),map=ui.UiPresentation()->Minimap();
    // CEGUI returns source rectangles even for hidden controls; make all source
    // controls measurable in this isolated geometry fixture, then recreate it.
    hud->SetPresented(true);map->SetPresented(true);
    for(const auto& [full,r]:oracle){const auto split=full.find('/');(full.starts_with("portrait/")?hud:map)->SetVisible(full.substr(split+1),true);}
    std::ofstream geometry(out/"hud-source-oracle.json");geometry<<'[';unsigned count{};
    for(const auto& [full,r]:oracle){const auto split=full.find('/');const auto value=(full.starts_with("portrait/")?hud:map)->Rectangle(full.substr(split+1));
        if(count++)geometry<<',';geometry<<"{\"control\":\""<<full<<"\",\"original\":["<<r[0]<<','<<r[1]<<','<<r[2]<<','<<r[3]<<"],\"modern\":["<<value[0]<<','<<value[1]<<','<<value[2]<<','<<value[3]<<"]}";
        for(unsigned i=0;i<4;++i)if(std::abs(r[i]-value[i])>.025f)throw std::runtime_error("source HUD original geometry differs: "+full);
    }
    geometry<<']';geometry.close();check(bool(geometry),"source HUD geometry receipt");
    hud.reset();map.reset();ui.ClearSceneHudView();check(!ui.HasSceneHudLayout()&&!ui.HasMinimapLayout()&&!ui.SceneHudRootIdentity()&&!ui.MinimapRootIdentity(),"source HUD identities survive retirement");load();
    std::vector<unsigned> events;ui.SelectSceneHudView([&](auto action){events.push_back(unsigned(action));});
    check(ui.HasSceneHudView()&&ui.ActivateSceneHudLocalWindows()&&ui.BindSceneHudParents(true)&&ui.PositionSceneHudWindows(800,600,true)&&ui.SetMinimapSceneTextUtf8("source HUD"),"source HUD presentation/geometry");
    hud=ui.UiPresentation()->SceneHud();map=ui.UiPresentation()->Minimap();
    const auto r=map->Rectangle("Root");check(std::abs(r[0])<.025f&&std::abs(r[1]-397)<.025f&&std::abs(r[2]-265)<.025f&&std::abs(r[3]-203)<.025f,"source HUD actual map parent conversion");
    PalActorControlState control;control.words[33]=0;check(ui.UpdateSceneHudMovement(control)&&ui.UpdateSceneHudStats(stats),"source HUD original display services");
    const auto box=hud->Rectangle("BtnRun");float x{},y{};bool hit{};
    for(float py=box[1]+1;py<box[1]+box[3]&&!hit;py+=2)for(float px=box[0]+1;px<box[0]+box[2];px+=2)if(hud->HitControl(px,py)=="BtnRun"){x=px;y=py;hit=true;break;}
    check(hit,"source HUD run input hit");using A=NativeSceneHudPointerAction;
    hud->PointerMove(x,y);hud->PointerDown();hud->PointerUp();check(events==std::vector<unsigned>{unsigned(A::press),unsigned(A::run),unsigned(A::release)},"source HUD synchronous input order");
    events.clear();hud->PointerMove(x,y);hud->PointerDown();check(ui.BindSceneHudParents(false),"source HUD hide during press");hud->PointerUp();check(events==std::vector<unsigned>{unsigned(A::press),unsigned(A::cancel)},"source HUD hide leaked held input");check(!hud->Snapshot().document_open&&!map->Snapshot().document_open,"source HUD hide retained documents");
    check(ui.BindSceneHudParents(true),"source HUD reattach");
    const auto draw=[&](const char* name){check(frame.Begin()&&ui.Render(),"source HUD render");const auto pixels=frame.ReadPixels();std::ofstream f(out/name,std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());check(bool(f)&&pixels.size()==800*600*4,"source HUD capture");return pixels;};
    const auto pixels=draw("source-only.rgba");check(ui.BindSceneHudParents(false)&&ui.BindSceneHudParents(true),"source HUD close/reopen");check(draw("source-only-reopened.rgba")==pixels,"source HUD reopen changes pixels");
    hud.reset();map.reset();ui.ClearSceneHudView();check(!ui.HasSceneHudView()&&!ui.HasSceneHudLayout()&&!ui.HasMinimapLayout()&&HudLegacyLayoutsAbsent(ui),"source HUD binding retirement");ui.Stop();check(ui.TextureCreates()==ui.TextureDestroys(),"source HUD textures leak");
    std::ofstream report(out/"hud-source-retirement.json");report<<"{\"status\":\"passed\",\"source_controls\":22,\"original_geometry_controls\":"<<count<<",\"all_source_controls_absent\":true,\"source_parent_conversion\":true,\"synchronous_input\":true,\"hide_cancels_input\":true,\"reopen_pixels\":true,\"identity_retirement\":true,\"normal_ui_stop\":true,\"actual_gameplay_actions\":false}";check(bool(report),"source HUD retirement report");
}
}
