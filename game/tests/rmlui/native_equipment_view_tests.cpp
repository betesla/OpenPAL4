#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/inventory_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>
#include "native_equipment_alpha_validation.h"
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new Equipment component directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Equipment component");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Equipment filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"Equipment original resource binding");
    {
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
        auto view=pal4::rmlui::CreateEquipmentView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);});
        unsigned actions{},categories{},hovers{},controls{};std::string activated_control;int category=-1;
        view->BindInput([&](const auto& event){using Kind=pal4::portable::InventoryPointerEvent::Kind;if(event.kind==Kind::activate)++actions;if(event.kind==Kind::category){++categories;category=event.index;}if(event.kind==Kind::hover)++hovers;if(event.kind==Kind::control_activate){++controls;activated_control=event.control;}});
        std::vector<pal4::portable::InventoryRow> rows;for(unsigned i=0;i<20;++i)rows.push_back({i+100,"Equipment","45",i==1||i==2,i==0||i==2});
        view->SetVisible("BtnLeftArrow",false);view->SetVisible("BtnRightArrow",false);
        view->SetText("StaticDescription","Original description, <dc1>red text</dc1> and wrapping.");
        view->SetText("StaticProperty","Effect text");
        for(unsigned i=1;i<=10;++i)view->SetText("StaticAttr"+std::to_string(i),std::to_string(i*13));
        for(unsigned i=1;i<=6;++i)view->SetText("ImageRoleEquip"+std::to_string(i),"Slot "+std::to_string(i));
        for(unsigned i=0;i<4;++i)view->SetVisible("ImgRole"+std::to_string(i),i==0);
        view->SetText("StaticLevel","45");view->SetFont("StaticLevel","Level_font");view->SetFormatting("StaticLevel",2,2);
        view->SetRows(rows);view->SetPresented(true);view->SetHover(0,false);
        auto s=view->Snapshot();Check(s.rows.size()==20&&s.area==std::array<float,4>{28,137,2,272}&&s.columns==std::array<float,2>{182,106}&&s.row_height==27&&s.page_size==109&&s.maximum==431,"Equipment original DLL geometry");
        const auto r=view->Rectangle("List");Check(r==std::array<float,4>{379,35,304,135},"Equipment source list placement");
        const auto draw=[&](const char* name){Check(frame.Begin(),"Equipment component frame");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Equipment framebuffer");std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());return pixels;};
        EquipmentAlphaValidation(*view,[&](auto member){return ui.ReadUiResource(member);},output);
        const auto baseline=draw("visible.rgba");
        // Actual player names must remain separate from the equipment-type
        // icon at the left of each 138x24 source button. The component used to
        // test only callbacks/placeholder strings and missed this overlap.
        for(unsigned i=1;i<=6;++i)view->SetText("ImageRoleEquip"+std::to_string(i),"");
        const auto empty_slots=draw("empty-slot-names.rgba");
        const char* names[]{"黯辰剑","青铜冠","出岫","魅影护腰","掠珠冠","魅影护腰"};
        for(unsigned i=1;i<=6;++i)view->SetText("ImageRoleEquip"+std::to_string(i),names[i-1]);
        const auto named_slots=draw("chinese-slot-names.rgba");
        for(unsigned i=1;i<=6;++i){
            const auto box=view->Rectangle("ImageRoleEquip"+std::to_string(i));
            Check(box[2]==138&&box[3]==24,"Equipment source slot extent");
            bool name_drawn{};
            for(int y=int(box[1]);y<int(box[1]+box[3]);++y)
                for(int x=int(box[0]);x<int(box[0]+box[2]);++x){
                    const auto offset=std::size_t((y*800+x)*4);
                    const bool changed=!std::equal(empty_slots.begin()+offset,empty_slots.begin()+offset+4,named_slots.begin()+offset);
                    if(x<int(box[0]+box[3]))Check(!changed,"Equipment item-name ink overlaps left type icon");
                    else name_drawn|=changed;
                }
            Check(name_drawn,"Equipment Chinese slot name did not render");
        }
        for(unsigned i=1;i<=6;++i)view->SetText("ImageRoleEquip"+std::to_string(i),"Slot "+std::to_string(i));
        Check(draw("restored-slot-names.rgba")==baseline,"Equipment slot names restore real pixels");
        rows[0].equipped=false;view->SetRows(rows);view->SetHover(0,false);Check(draw("no-badge.rgba")!=baseline,"Equipment equipped badge changes real pixels");
        rows[0].equipped=true;rows[1].disabled=false;view->SetRows(rows);view->SetHover(0,false);Check(draw("enabled-row.rgba")!=baseline,"Equipment disabled colour changes real pixels");
        rows[1].disabled=true;view->SetRows(rows);view->SetHover(0,false);
        view->SetText("StaticLevel","99");Check(draw("level-change.rgba")!=baseline,"Equipment bitmap level changes real pixels");view->SetText("StaticLevel","45");
        for(unsigned i=1;i<=10;++i){const auto name="StaticAttr"+std::to_string(i);view->SetText(name,"999");Check(draw(("attribute-"+std::to_string(i)+".rgba").c_str())!=baseline,"Equipment attribute changes real pixels");view->SetText(name,std::to_string(i*13));}
        Check(draw("restored.rgba")==baseline,"Equipment fields restore real pixels");
        view->SetImageColour("ImgRole0",{.25f,.5f,.75f,1});Check(draw("tinted.rgba")!=baseline,"Equipment tint changes real pixels");
        view->SetImageColour("ImgRole0",{1,1,1,1});Check(draw("untinted.rgba")==baseline,"Equipment tint restores real pixels");
        const auto slot=view->Rectangle("ImageRoleEquip1");
        view->PointerMove(slot[0]+slot[2]/2,slot[1]+slot[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!controls,"Equipment slot cancellation");
        view->PointerDown();view->PointerUp();Check(controls==1&&activated_control=="ImageRoleEquip1","Equipment slot semantic callback");
        view->SetEnabled("ImageRoleEquip1",false);Check(!view->IsEnabled("ImageRoleEquip1"),"Equipment slot disabled state");view->PointerMove(slot[0]+slot[2]/2,slot[1]+slot[3]/2);view->PointerDown();view->PointerUp();Check(controls==1,"Equipment disabled slot input");view->SetEnabled("ImageRoleEquip1",true);
        view->PointerMove(410,76);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!actions,"Equipment cancelled row activation");
        view->PointerDown();view->PointerUp();Check(actions==1&&view->HoveredSequence()==100&&view->Snapshot().selected==0,"Equipment actual row click sequence");
        view->PointerMove(410,105);Check(view->HoveredSequence()==101&&hovers>=2,"Equipment disabled row still inspectable");
        view->PointerDown();view->PointerUp();Check(actions==2,"Equipment disabled appearance does not impose action policy");--actions;
        view->SetHover(19,true);Check(view->Snapshot().scroll==431&&view->HoveredSequence()==119,"Equipment keyboard ensure visible");
        view->SetScroll(-50);Check(view->Snapshot().scroll==0,"Equipment scroll lower bound");view->SetScroll(900);Check(view->Snapshot().scroll==431,"Equipment scroll upper bound");
        view->SetScroll(0);view->PointerMove(667,155);view->PointerDown();view->PointerUp();Check(view->Snapshot().scroll>0&&actions==1,"Equipment scrollbar does not activate row");
        view->SetScroll(0);view->PointerMove(410,76);view->PointerDown();view->SetRows(std::span(rows).first(1));view->PointerUp();Check(actions==1&&!view->HoveredSequence(),"Equipment row rebuild invalidates press");
        const auto b=view->Rectangle("BtnEquipmentClass0");view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();Check(!categories,"Equipment cancelled category");
        view->PointerDown();view->PointerUp();Check(categories==1&&category==0,"Equipment category semantic identity");
        view->SetEnabled("BtnEquipmentClass0",false);view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(categories==1,"Equipment disabled category input");view->SetEnabled("BtnEquipmentClass0",true);
        unsigned releases{},categories_at_release{};view->BindPointerRelease([&](const auto& event){if(event.control=="BtnEquipmentClass0"){++releases;categories_at_release=categories;}});
        view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(releases==1&&categories_at_release==categories,"Equipment activation precedes captured release");
        const auto before_cancel=categories;view->PointerDown();view->PointerCancel(true);view->PointerUp();Check(releases==2&&categories==before_cancel,"Equipment explicit cancel retains only raw release");
        view->PointerDown();view->PointerCancel();view->PointerUp();Check(releases==2&&categories==before_cancel,"Equipment lost capture suppresses release");
        view->PointerDown();unsigned new_releases{};view->BindPointerRelease([&](const auto&){++new_releases;});view->PointerUp();Check(!new_releases,"Equipment stale release reached replacement owner");
        view->PointerMove(b[0]+b[2]/2,b[1]+b[3]/2);view->PointerDown();view->PointerUp();Check(new_releases==1,"Equipment replacement receives fresh release");view->BindPointerRelease({});
        view->SetRows(rows);view->SetHover(0,false);view->PointerMove(799,599);view->SetPresented(false);Check(!view->Snapshot().document_open,"Equipment closes its document");
        view->SetPresented(true);Check(draw("reopened.rgba")==baseline,"Equipment exact reopen pixels");
        view->SetRows({});view->SetText("StaticDescription","");view->SetText("StaticProperty","");Check(!view->HoveredSequence()&&view->Snapshot().rows.empty()&&view->Snapshot().scroll==0,"Equipment empty list reset");
        view->SetPresented(false);view->BindInput({});view.reset();
    }
    ui.Stop();Check(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"Equipment normal UI stop");
    std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","scope":"Equipment presentation component","source_geometry":true,"row_sequence_and_hover":true,"category_identity":true,"disabled_and_cancel":true,"scroll_and_capture":true,"rebuild_invalidates_press":true,"empty_list_reset":true,"reopen_pixel_restoration":true,"normal_ui_stop":true,"equipment_badge_and_disabled_rows":true,"rich_attribute_panels":true,"bitmap_level":true,"image_tint_pixels":true,"slot_callbacks":true,"source_release_order":true,"cancel_raw_release":true,"release_owner_replacement":true,"precise_alpha_hit":true,"actual_gameplay_actions":false,"original_visual_parity":false,"all_ui_migrated":false})";Check(bool(report),"Equipment component receipt");
}
}
int CppMain(int argc,char** argv)try{Check(argc==4,"usage: equipment-tests GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Equipment presentation component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
int main(int argc,char** argv){SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);__try{return CppMain(argc,argv);}__except(EXCEPTION_EXECUTE_HANDLER){std::cerr<<"Equipment component DLL exception "<<std::hex<<GetExceptionCode()<<'\n';return 2;}}
