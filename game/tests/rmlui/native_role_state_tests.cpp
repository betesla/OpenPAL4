#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/role_state_view.h"
#include "ui/rmlui/views/system_overlay_view.h"
#include <RmlUi/Core.h>
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new Role component directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Role device");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Role filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"Role original resource binding");
    {
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
        auto view=pal4::rmlui::CreateRoleStateView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},[]{});
        unsigned activations{};view->BindInput([&](const auto& event){if(event.kind==pal4::portable::RoleStatePointerEvent::Kind::activate)++activations;});
        for(unsigned i=1;i<=4;++i){const auto suffix=std::to_string(i);view->SetVisible("ImgCurtain"+suffix,false);view->SetVisible("RolePanel"+suffix,true);view->SetFont("RoleLevel"+suffix,"Level_font");view->SetFormatting("RoleLevel"+suffix,2,2);view->SetLevel("RoleLevel"+suffix,i%2?54:1);view->SetText("RoleName"+suffix,"caption is already an image");}
        const auto source=view->SourceWidth("ImgHp1");Check(source==102,"Role source bar width");view->SetWidth("ImgHp1",63);
        view->SetPresented(true);
        // Open decorations after the page, reproducing the reported overlap.
        auto overlay=pal4::rmlui::CreateSystemOverlayView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);});
        overlay->SetPresented(pal4::portable::SystemOverlayPanel::frame,true);
        overlay->SetPresented(pal4::portable::SystemOverlayPanel::decorator,true);
        for(const auto& [level,expected]:std::array<std::pair<int,const char*>,5>{{{1,"一"},{10,"一十"},{24,"二十四"},{40,"四十"},{99,"九十九"}}}){
            view->SetLevel("RoleLevel1",level);host.Context().Update();
            auto* owner=host.Context().GetDocument(0)->QuerySelector("[data-name='RoleLevel1']");
            Check(owner&&owner->QuerySelector("img")==nullptr,"level still renders bitmap sprites");
            Rml::ElementList digits;owner->QuerySelectorAll(digits,".level-active");std::string actual;
            for(auto* digit:digits)actual+=digit->GetInnerRML();
            Check(actual==expected,"live level glyph selection differs from actual level");
        }
        view->SetLevel("RoleLevel1",54);
        const auto draw=[&](const char* name){Check(frame.Begin(),"Role component frame");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Role framebuffer");std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(file),"Role capture");return pixels;};
        const auto baseline=draw("visible.rgba");
        view->PointerMove(67,100);Check(!view->HitControl(67,100).empty(),"Role StaticImage input target");view->PointerDown();view->PointerCancel();view->PointerUp();Check(activations==0,"Role cancelled activation");
        view->PointerDown();view->PointerUp();Check(activations==1,"Role semantic activation");
        view->PointerDown();unsigned replacement_activations{};
        view->BindInput([&](const auto& event){if(event.kind==pal4::portable::RoleStatePointerEvent::Kind::activate)++replacement_activations;});
        view->PointerMove(67,100);view->PointerUp();Check(!replacement_activations&&activations==1,"old Role press reached replacement input owner");
        view->PointerDown();view->PointerUp();Check(replacement_activations==1,"replacement Role owner did not receive fresh click");
        view->PointerMove(799,599);view->SetPresented(false);Check(!view->Snapshot().document_open,"Role closed document");view->SetPresented(true);
        Check(view->SourceWidth("ImgHp1")==102&&view->Snapshot().controls.at("ImgHp1").width==63,"Role source baseline lost after reopen");Check(draw("reopened.rgba")==baseline,"Role reopen pixels differ");
        view->SetPresented(false);view->BindInput({});view.reset();
    }
    ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"Role normal UI shutdown");
    std::ofstream receipt(output/"receipt.json");receipt<<R"({"status":"passed","scope":"RmlUi Role view component","input_owner_replacement":true,"static_image_input":true,"cancel_preserved":true,"source_bar_baseline_preserved":true,"reopen_pixel_restoration":true,"normal_ui_stop":true,"actual_gameplay_actions":false,"all_ui_migrated":false})";Check(bool(receipt),"Role component receipt");
}
}
int main(int argc,char** argv)try{Check(argc==4,"usage: role-state-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("native Role view component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
