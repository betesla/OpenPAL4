#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/inventory/native_trade_window_layout.h"
#include "core/inventory/native_trade_window_property_pages.h"
#include "core/inventory/native_trade_window_data.h"
#include "core/inventory/native_trade_window_repeat.h"
#include "ui/game/native_control_list_binding.h"
#include "ui/game/native_listbox_spinner_item.h"
#include "core/inventory/native_inventory_session.h"
#include "core/resources/native_game_database.h"
#include "core/inventory/native_shop_record_catalog.h"
#include "core/inventory/native_prescription_record_catalog.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/session/native_game_timer_queue.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <cmath>
namespace {
void Check(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
unsigned Word(unsigned p){return *reinterpret_cast<const unsigned*>(p);}
struct Cell {
    unsigned key{};std::string text;bool dimmed{},quantity{};int value{},minimum{},maximum{};bool left{},right{};
    bool operator==(const Cell&)const=default;
};
struct Page {
    std::string shop;unsigned profile{},category{},phase{};bool buy{};
    std::vector<std::array<Cell,4>> rows;std::string total;std::array<float,4> columns{};
};
std::string Text(HMODULE module,unsigned window){const auto text=pal4::detail::Export<const void* (__thiscall*)(const void*)>(module,"?getText@Window@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(window));return pal4::detail::Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(text);}
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;
    Check(!std::filesystem::exists(out),"new property adapter evidence directory required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden property adapter host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"property adapter filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"property original UI services");
    {
    const auto module=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");
    pal4::NativeGameDatabase db,shopdb;Check(db.Load(root)&&shopdb.Load(root,"shopdb.db"),"property actual databases");
    pal4::NativeShopRecordCatalog shops(shopdb);pal4::NativePrescriptionRecordCatalog recipes(db);
    pal4::NativePalGameIVTextureStorage game([](unsigned){throw std::logic_error("property fixture owns no dictionaries");});(void)game.Construct();
    std::vector<Page> original;unsigned cases{},compared_rows{},compared_cells{},empty{},grey{},full{},captured{};
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    for(bool modern:{false,true}){
        pal4::NativeInventorySession inventory;inventory.BindDatabase(db);Check(inventory.Start()!=0,"property actual inventory");inventory.BindItemObserver([](unsigned){});
        std::shared_ptr<pal4::portable::ControlPageView> view;
        std::shared_ptr<pal4::NativeControlListBinding> binding;
        if(modern){view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"TradeWindow");binding=std::make_shared<pal4::NativeControlListBinding>("TradeWindow/",view,[&](auto member){return ui.ReadUiResource(member);});}
        std::array<unsigned,0x224/4> manager{};
        std::unique_ptr<pal4::NativeNumericSpinnerPool> pool;
        std::unique_ptr<pal4::NativeTradeWindowPropertyPages> properties;
        std::unique_ptr<pal4::NativeTradeWindowData> data;
        std::unique_ptr<pal4::NativeTradeWindowRepeat> repeat;
        unsigned hover{},cleared{},row_clicks{};bool fail_details{},reject_retirement{};
        pal4::NativeGameTimerQueue timers([](auto,auto){throw std::logic_error("unexpected property timer");},[&](auto owner,auto method,auto row,auto flag){repeat->Callback(owner,method,row,flag);});manager[0x1a0/4]=timers.Construct();
        pal4::NativeEventHandlerArray activity([](auto,auto){return 1u;},[](auto,auto,auto){return std::uint8_t{};});
        pal4::NativeTradeWindowLayout layout(ui,root,Address(manager.data()),[&](auto method,auto event){
            if(method==0x48d1d0){++hover;if(fail_details)throw std::runtime_error("property detail failure");if(reject_retirement)properties->Close();return true;}
            if(method==0x48d1a0){++row_clicks;return true;}
            if(method==0x48cc20||method==0x48cc80||method==0x48cce0)return repeat->Event(method,event);
            throw std::logic_error("property fixture does not implement confirmation/category actions");
        },[&]{if(data)data->Close();if(properties)properties->Close();if(repeat)repeat->Close();if(pool)pool->Close();},binding);
        if(!modern)pool=std::make_unique<pal4::NativeNumericSpinnerPool>(ui,root,pal4::NativeSpinnerServices{[&](auto){properties->QuantityChanged();},[&](auto key,auto row,auto column){(void)layout.Event(key,{row,column});}});
        pal4::NativeTradePropertyPageServices services{[&]{if(repeat)repeat->Cancel();},[&]{++cleared;if(fail_details)throw std::runtime_error("property detail failure");}};
        if(modern)properties=std::make_unique<pal4::NativeTradeWindowPropertyPages>(layout,inventory,services);
        else properties=std::make_unique<pal4::NativeTradeWindowPropertyPages>(layout,inventory,*pool,services);
        repeat=std::make_unique<pal4::NativeTradeWindowRepeat>(layout,properties->QuantityAccess(),timers,Address(manager.data()));
        data=std::make_unique<pal4::NativeTradeWindowData>(layout,inventory,game,shops,recipes,activity,Address(manager.data()),[&](auto group,auto category,auto){Check(group==1,"property group");properties->Update(category);});
        layout.BindParent(true);
        if(modern)Check(!layout.RootAddress()&&layout.IsLive(),"modern property uses ordinary live layout");
        const auto snapshot=[&](std::string shop,unsigned profile,unsigned category,unsigned phase,bool buy){
            Page page;page.shop=std::move(shop);page.profile=profile;page.category=category;page.phase=phase;page.buy=buy;const auto list=layout.Word(0x28);
            if(modern){const auto state=view->ListSnapshot("List");page.total=view->Snapshot().controls.at("StaticNeedMoney").text.value();Check(state.columns.size()==4&&state.header,"modern original four property columns");for(unsigned col=0;col<4;++col)page.columns[col]=state.column_widths[col];
                for(const auto& row:state.rows){Check(row.cells.size()==4,"modern complete property row published");std::array<Cell,4> cells;for(unsigned col=0;col<4;++col){const auto& c=row.cells[col];auto& value=cells[col];value.key=c.key;value.text=c.text;value.dimmed=c.dimmed;value.quantity=c.quantity.has_value();if(c.quantity){value.text=c.quantity->text;value.value=c.quantity->value;value.minimum=c.quantity->minimum;value.maximum=c.quantity->maximum;value.left=c.quantity->decrease_enabled;value.right=c.quantity->increase_enabled;}}page.rows.push_back(std::move(cells));}
            }else{page.total=Text(module,layout.Word(0x38));const auto header=Export<void* (__thiscall*)(const void*)>(look,"?getListHeader@OLMultiColumnList@CEGUI@@QBEPAVListHeader@2@XZ")(reinterpret_cast<void*>(list));for(unsigned col=0;col<4;++col)page.columns[col]=Export<float (__thiscall*)(const void*,unsigned)>(module,"?getColumnPixelWidth@ListHeader@CEGUI@@QBEMI@Z")(header,col);
                const auto count=Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(list));
                for(unsigned row=0;row<count;++row){std::array<Cell,4> cells;for(unsigned col=0;col<4;++col){const std::array grid{row,col};const auto item=Address(Export<void* (__thiscall*)(const void*,const void*)>(module,"?getItemAtGridReference@MultiColumnList@CEGUI@@QBEPAVListboxItem@2@ABUMCLGridRef@2@@Z")(reinterpret_cast<void*>(list),grid.data()));auto& value=cells[col];value.key=Word(item+312);value.dimmed=*reinterpret_cast<const std::uint8_t*>(item+421)!=0;value.quantity=col==1;
                    if(col==1){const auto number=Word(item+424);value.text=Text(module,Word(number+432));value.value=pool->Value(item);value.minimum=int(Word(number+468));value.maximum=int(Word(number+472));const auto disabled=Export<bool (__thiscall*)(const void*,bool)>(module,"?isDisabled@Window@CEGUI@@QBE_N_N@Z");value.left=!disabled(reinterpret_cast<void*>(Word(number+424)),false);value.right=!disabled(reinterpret_cast<void*>(Word(number+428)),false);}
                    else{const auto text=Export<const void* (__thiscall*)(const void*)>(module,"?getText@ListboxItem@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(item));value.text=Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(text);}}page.rows.push_back(std::move(cells));}}
            return page;
        };
        const auto compare=[&](Page page){if(!modern){original.push_back(std::move(page));return;}const auto& expected=original.at(cases++);Check(page.shop==expected.shop&&page.profile==expected.profile&&page.category==expected.category&&page.phase==expected.phase&&page.buy==expected.buy,"same source case ordering");Check(page.rows==expected.rows,"property source cells differ: "+page.shop+" profile="+std::to_string(page.profile)+" category="+std::to_string(page.category)+" phase="+std::to_string(page.phase));Check(page.total==expected.total&&page.columns==expected.columns,"property source total/columns differ");compared_rows+=unsigned(page.rows.size());compared_cells+=unsigned(page.rows.size())*4;if(page.rows.empty())++empty;for(const auto& row:page.rows){if(row[0].dimmed)++grey;if(row[1].maximum==0)++full;}};
        const auto states=[&](const std::string& shop,unsigned profile,unsigned category,bool buy){
            properties->Update(category);compare(snapshot(shop,profile,category,0,buy));const auto access=properties->QuantityAccess();
            const auto count=modern?binding->RowCount(layout.Word(0x28)):Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(layout.Word(0x28)));
            if(count){access.set_value(access.item(0),1);compare(snapshot(shop,profile,category,1,buy));access.set_value(access.item(0),1000);compare(snapshot(shop,profile,category,2,buy));}
            if(modern&&count&&captured<3){view->PointerCancel();view->PointerMove(799,599);Check(frame.Begin(),"property frame begin");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();std::ofstream image(out/("property-"+std::to_string(captured++)+".rgba"),std::ios::binary);image.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());}
        };
        for(unsigned profile=0;profile<4;++profile){properties->Clear();inventory.Reset();game.SetGameDataEntry(15,profile&1);if(profile){for(std::size_t i=0;i<inventory.PropertyRecordCount();++i){const auto definition=inventory.PropertyRecordAt(i);if(Word(definition+4)<5){const int quantity=profile==3?99:(i%3==0?98:i%3==1?1:2);(void)inventory.AddItem(Word(definition),quantity);}}}if(profile>=2)(void)inventory.UpdateCounter(1000000);
            data->SetActive(1);for(const auto& shop:shops.Shops()){const auto shop_address=Address(&shop);data->Refresh(1,shop_address);for(unsigned category=0;category<5;++category)states(std::string(shops.Text(shop_address+4)),profile,category,true);}
            data->SetActive(0);data->Refresh(1,0);for(unsigned category=0;category<5;++category)states("sell",profile,category,false);
        }
        if(modern){
            // Errors retire partial values and permit retry through the actual page owner.
            fail_details=true;bool failed{};try{properties->Update(0);}catch(const std::runtime_error& e){failed=std::string(e.what())=="property detail failure";}fail_details=false;Check(failed&&!binding->OwnedItems(),"property error clears partial values");properties->Update(0);
            const auto access=properties->QuantityAccess();Check(binding->RowCount(layout.Word(0x28))>0,"full source inventory has sellable category0");if(binding->RowCount(layout.Word(0x28))){reject_retirement=true;bool rejected{};try{properties->Update(0);}catch(const std::logic_error&){rejected=true;}reject_retirement=false;Check(rejected,"page owner cannot retire during original update callback");properties->Update(0);const auto token=access.item(0);properties->Clear();bool stale{};try{(void)access.value(token);}catch(const std::out_of_range&){stale=true;}Check(stale,"retired quantity tokens reject");properties->Update(0);}
            const auto access_input=properties->QuantityAccess();const auto initial=access_input.value(access_input.item(0));Check(initial==0,"reopened property population resets quantity");
            const auto state=view->ListSnapshot("List");Check(!state.quantities.empty(),"actual property page has quantity geometry");const auto list_rect=view->Rectangle("List");const auto right=state.quantities[0].increase;
            view->PointerMove(list_rect[0]+right[0]+right[2]/2,list_rect[1]+right[1]+right[3]/2);view->PointerDown();timers.Update(.19f);Check(access_input.value(access_input.item(0))==0,"actual page original repeat delay");timers.Update(.02f);timers.Update(.1f);Check(access_input.value(access_input.item(0))==1,"actual page repeat changes model");view->PointerUp();timers.Update(1.f);
            Check(access_input.value(access_input.item(0))==2&&view->ListSnapshot("List").rows[0].cells[1].quantity->value==2&&!timers.Count()&&!timers.EventCount(),"actual layout quantity input publishes final value and cancels repeat");
            view->PointerMove(list_rect[0]+10,list_rect[1]+state.area[0]+10);view->PointerDown();view->PointerUp();Check(row_clicks==1,"actual layout row click reaches original item callback once");
            Check(frame.Begin(),"interactive property frame");host.Draw([&]{view->Draw(0);});const auto pixels=frame.ReadPixels();std::ofstream capture(out/"property-interactive.rgba",std::ios::binary);capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            layout.BindParent(false);Check(!view->Snapshot().document_open,"property document closes");layout.BindParent(true);Check(view->Presented(),"property document reopens");
            Check(!pool&&!layout.RootAddress()&&layout.IsLive(),"modern property path creates no DLL root, value rows or spinner pool");
            Check(binding->OwnedItems()==binding->RowCount(layout.Word(0x28))*4,"page binding owns only current cells");
        }
        layout.BindParent(false);layout.Close();Check(!activity.Size(),"property activity retired");activity.ReleaseStorage();timers.Destroy();Check(!timers.OutstandingAllocations(),"property timers released");if(modern)Check(!binding->OwnedItems()&&!view->Snapshot().document_open,"property values/documents released");
        properties.reset();data.reset();repeat.reset();pool.reset();binding.reset();view.reset();
    }
    Check(cases==original.size()&&cases>800&&compared_rows>1000&&empty&&grey&&full,"property source profile coverage");
    std::ofstream evidence(out/"source-cases.json");evidence<<'[';bool comma{};for(const auto& page:original){if(comma)evidence<<',';comma=true;evidence<<"{\"shop\":"<<std::quoted(page.shop)<<",\"profile\":"<<page.profile<<",\"category\":"<<page.category<<",\"phase\":"<<page.phase<<",\"buy\":"<<(page.buy?"true":"false")<<",\"rows\":"<<page.rows.size()<<",\"total\":"<<std::quoted(page.total)<<'}';}evidence<<']';
    game.Destroy();std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"original_shop_count\":"<<shops.Shops().size()<<",\"compared_states\":"<<cases<<",\"compared_rows\":"<<compared_rows<<",\"compared_cells\":"<<compared_cells<<",\"empty_states\":"<<empty<<",\"dimmed_rows\":"<<grey<<",\"full_stock_rows\":"<<full<<",\"source_columns_cells_total\":true,\"no_legacy_value_cells\":true,\"actual_layout_quantity_and_row_input\":true,\"partial_failure_retry\":true,\"retired_values_reject\":true,\"close_reopen\":true,\"actual_transactions\":false,\"production_trade_view\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"property normal UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"property-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Trade property adapter");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
