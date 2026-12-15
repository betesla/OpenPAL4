#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "native_smith_legacy_boundary.h"
#include "core/inventory/native_smith_window_layout.h"
#include "core/inventory/native_smith_window_lists.h"
#include "ui/game/native_smith_view_binding.h"
#include "core/inventory/native_inventory_session.h"
#include "core/inventory/native_inventory_prescriptions.h"
#include "core/inventory/native_prescription_record_catalog.h"
#include "core/resources/native_game_database.h"
#include "core/characters/native_player_inventory_state_runtime.h"
#include "core/inventory/native_inventory_equipment_mutation.h"
#include "core/inventory/native_crafting_requirements.h"
#include "core/base/game_text_conversion.h"
#include "core/characters/player_manager_object.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/control_page_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    Check(!std::filesystem::exists(out),"new Smith component output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Smith component");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"Smith filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Smith original UI services");
    {pal4::NativeGameDatabase db;Check(db.Load(root),"Smith actual database");pal4::NativePrescriptionRecordCatalog recipes(db);
    pal4::NativeInventorySession inventory;inventory.BindDatabase(db);inventory.Start();inventory.Reset();inventory.BindItemObserver([](unsigned){});
    pal4::NativeInventoryPrescriptions learned(inventory,recipes);pal4::NativeBaseObjectMemory memory;pal4::PlayerManagerObjectState players{};
    pal4::NativePlayerInventoryStateRuntime conditions(players,memory,inventory);pal4::NativeCraftingRequirements requirements(recipes,inventory);
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    auto page=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"SmithWindow");
    std::shared_ptr<pal4::NativeSmithViewBinding> binding;
    std::unique_ptr<pal4::NativeSmithWindowLists> lists;
    pal4::NativeSmithWindowLayout layout(ui,root,[&](unsigned,unsigned method,unsigned){return lists&&lists->FromDllHover(method);},[&](auto& layout){
        binding=layout.Presentation();
        lists=std::make_unique<pal4::NativeSmithWindowLists>(layout,inventory,recipes,db,conditions,binding);lists->Reset();
    },[&]{if(lists){lists->Close();lists.reset();}},page);
    Check(layout.IsLive()&&!layout.RootAddress()&&pal4::rmlui::test::SmithLegacyLayoutAbsent(ui),"Smith modern component creates no source DLL controls");
    const auto left=layout.Word(0x40u),right=layout.Word(0x44u);
    Check(!binding->RowCount(right)&&!lists->OwnedItemCount(),"empty acquired list remains empty");
    page->SetVisible("WindowEquipment",true);page->SetVisible("WindowEquipmentInfo",true);page->SetVisible("WindowEquipmentAttr",true);
    page->SetVisible("WindowPrescription",true);page->SetVisible("WindowPrescriptionInfo",true);page->SetVisible("WindowPrescriptionAttr",true);
    page->SetVisible("ImgDisusedMask",false);page->SetPresented(true);
    unsigned actions{},hovered{};page->BindInput([&](const auto& event){if(event.control=="ListPrescription"){if(event.kind==pal4::portable::ControlPointerEvent::Kind::activate)++actions;else ++hovered;}});
    const auto draw=[&](const std::string& name){Check(frame.Begin(),"Smith component frame");host.Draw([&]{page->Draw(0);});auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"Smith pixels");std::ofstream f(out/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"Smith capture");return pixels;};
    draw("empty");for(const auto& r:recipes.Records())learned.Add(r[0]);
    std::ofstream metrics(out/"list-metrics.json");metrics<<'[';
    unsigned total_rows{};
    for(unsigned mode=0;mode<3;++mode){lists->Load(mode);const auto state=binding->Snapshot(right);const unsigned cols=mode?2:3;
        Check(state.rows.size()==unsigned(learned.Count(mode))&&state.columns.size()==cols,"actual acquired Smith recipe rows and modes");
        Check(state.area==std::array<float,4>{28,191,2,274}&&state.page_size==163,"Smith source DLL list geometry");
        Check(state.column_widths==(mode?std::vector<float>{153,121}:std::vector<float>{153,60,60}),"Smith source column widths");
        for(unsigned row=0;row<state.rows.size();++row){const auto key=learned.At(mode,row),record=recipes.Address(key);const auto& value=state.rows[row];
            Check(value.key==key&&value.cells.size()==cols,"Smith learned ID is preserved");
            Check(value.cells[0].text==*pal4::ConvertGameTextToUtf8(recipes.Text(inventory.ReadDword(record+8u))),"actual recipe UTF8 name");
            if(mode)Check(value.cells[1].text==std::to_string(static_cast<int>(inventory.ReadDword(record+(mode==1?0x6c:0x70)))),"actual recipe requirement");
            for(const auto& c:value.cells)Check(c.dimmed==!requirements.AreMet(key),"original requirements drive every cell appearance");
            Check(state.heights[row]==27,"Smith source row height");
        }
        if(mode)metrics<<',';metrics<<"{\"mode\":"<<mode<<",\"rows\":"<<state.rows.size()<<",\"columns\":"<<cols<<'}';total_rows+=unsigned(state.rows.size());
        const auto base=draw("mode-"+std::to_string(mode));
        const auto first=recipes.Address(learned.At(mode,0));
        for(unsigned n=0;n<4;++n){const auto amount=inventory.ReadDword(first+0xa8u+n*4u),item=inventory.ReadDword(first+0x98u+n*4u);
            if(static_cast<int>(amount)>0){if(inventory.PropertyAddress(item))inventory.AddItem(item,static_cast<int>(amount));else for(unsigned i=0;i<amount;++i)inventory.ProcessEquipment(inventory.Address()+0x7cu,item);}}
        lists->RefreshPrescriptionAvailability();Check(requirements.AreMet(learned.At(mode,0)),"original materials satisfy actual recipe");
        for(const auto& c:binding->Snapshot(right).rows[0].cells)Check(!c.dimmed,"original material update enables every cell");
        Check(draw("mode-materials-"+std::to_string(mode))!=base,"Smith availability changes actual pixels");
        inventory.Reset();for(const auto& r:recipes.Records())learned.Add(r[0]);lists->RefreshPrescriptionAvailability();
        Check(draw("mode-materials-restored-"+std::to_string(mode))==base,"Smith original material shortage restores pixels");

        const auto rect=page->Rectangle("ListPrescription");page->PointerMove(rect[0]+30,rect[1]+35);page->PointerDown();page->PointerCancel();page->PointerUp();Check(!actions,"Smith cancelled row");
        page->PointerMove(rect[0]+30,rect[1]+35);page->PointerDown();page->PointerUp();Check(actions==1,"Smith synchronous row activation");actions=0;
        page->SetListHover("ListPrescription",int(state.rows.size())-1,true);const auto old=binding->Snapshot(right);
        lists->RefreshPrescriptionAvailability();const auto after=binding->Snapshot(right);Check(after.hover==old.hover&&after.scroll==old.scroll&&after.selected==old.selected,"availability preserves hover selection scroll");
        page->SetListHover("ListPrescription",0);page->SetListScroll("ListPrescription",0);page->PointerMove(799,599);page->PointerCancel();
        const auto restored=draw("mode-restored-"+std::to_string(mode));page->SetPresented(false);Check(!page->Snapshot().document_open,"Smith document release");page->SetPresented(true);Check(draw("mode-reopened-"+std::to_string(mode))==restored,"Smith reopen exact pixels");
        inventory.Reset();for(const auto& r:recipes.Records())learned.Add(r[0]);
    }
    metrics<<']';Check(bool(metrics),"Smith mode metrics");
    // Actual equipment instances enter the original Smith equipment-list code.
    lists->Load(0);unsigned definition{};
    for(const auto& row:db.Tables().at("Equip").rows){const auto key=std::get<unsigned>(row[0]);const auto item=inventory.EquipmentDefinitionAddress(key);if(item&&inventory.ReadDword(item+0x94u)==0){definition=key;break;}}
    Check(definition!=0,"Smith equipment definition");std::array<unsigned,2> sequences{};
    for(unsigned i=0;i<2;++i){const auto item=inventory.ProcessEquipment(inventory.Address()+0x7cu,definition);sequences[i]=inventory.ReadDword(item+0x190u);}
    const auto player=reinterpret_cast<unsigned>(&players.slots[0]);memory.WriteDword(player+0xb08u,1);memory.WriteDword(player+0x920u,sequences[0]);
    lists->LoadEquipment(0);auto equipment=binding->Snapshot(left);Check(equipment.rows.size()==2&&equipment.column_widths==std::vector<float>{153,121},"Smith real equipment instances");
    for(unsigned i=0;i<2;++i)Check(equipment.rows[i].key==sequences[i]&&equipment.rows[i].cells[0].equipped==(i==0),"Smith instance and worn identities");
    const auto with_icon=draw("equipment");auto cells=equipment.rows;cells[0].cells[0].equipped=false;page->SetListRows("ListEquipment",cells,true);Check(draw("equipment-no-icon")!=with_icon,"Smith worn icon actual pixels");page->SetListRows("ListEquipment",equipment.rows,true);Check(draw("equipment-restored")==with_icon,"Smith worn icon restores pixels");
    // Read the view directly: a binding Snapshot() would itself Flush and hide
    // a missing publication at the production list adapter boundary.
    lists->Load(1);lists->LoadEquipment(0);pal4::NativeInventoryEquipmentMutation mutation(inventory);
    mutation.WriteScalar(sequences[0],0x184,3);lists->RefreshEquipmentAvailability();Check(!page->ListSnapshot("ListEquipment").rows[0].dimmed,"Smith availability publishes enabled appearance without binding read");
    mutation.WriteScalar(sequences[0],0x184,0);lists->RefreshEquipmentAvailability();Check(page->ListSnapshot("ListEquipment").rows[0].dimmed,"Smith depleted availability publishes before drawing");
    page->SetPresented(false);page->BindInput({});layout.Close();Check(!layout.IsLive()&&!layout.RootAddress()&&pal4::rmlui::test::SmithLegacyLayoutAbsent(ui),"Smith retired component has no legacy controls or live root");Check(!binding->OwnedItems(),"Smith value cell retirement");binding.reset();page.reset();inventory.Reset();
    std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"scope\":\"original Smith list controllers with RmlUi view\",\"recipe_rows\":"<<total_rows<<",\"legacy_layout_absent\":true,\"source_geometry\":true,\"original_requirements\":true,\"availability_pixels\":true,\"instance_identity\":true,\"worn_icon_pixels\":true,\"cancel_and_synchronous_row\":true,\"availability_preserves_state\":true,\"availability_published_without_binding_read\":true,\"document_release_reopen\":true,\"actual_game_actions\":false,\"complete_smith_page\":false,\"original_visual_parity\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Smith normal UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: smith-list-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Smith list controller component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
