#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/inventory/native_trade_window_layout.h"
#include "core/inventory/native_trade_window_record_pages.h"
#include "core/inventory/native_trade_window_details.h"
#include "core/inventory/native_trade_window_property_pages.h"
#include "core/inventory/native_trade_window_navigation.h"
#include "core/inventory/native_trade_window_input.h"
#include "core/inventory/native_trade_window_repeat.h"
#include "core/inventory/native_trade_window_data.h"
#include "ui/game/native_control_list_binding.h"
#include "ui/game/native_listbox_spinner_item.h"
#include "core/session/native_game_timer_queue.h"
#include "core/inventory/native_inventory_session.h"
#include "core/inventory/native_inventory_prescriptions.h"
#include "core/resources/native_game_database.h"
#include "core/inventory/native_shop_record_catalog.h"
#include "core/inventory/native_prescription_record_catalog.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/characters/native_player_inventory_state_runtime.h"
#include "core/characters/player_manager_object.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <bit>
namespace {
void Check(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
unsigned Word(unsigned p){return *reinterpret_cast<const unsigned*>(p);}
struct Cell {unsigned key{};std::string text;bool dimmed{},equipped{};int quantity{-1};bool operator==(const Cell&)const=default;};
struct State {
    std::string shop,stage;unsigned profile{},group{},requested{},selected{},activity{},prompts{},closes{};int hover{};bool buy{},left{},right{},glow{};
    std::vector<float> columns;std::vector<std::vector<Cell>> rows;std::array<std::string,4> detail_text;std::vector<std::string> endpoints;
};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;
    Check(!std::filesystem::exists(out),"new record evidence directory required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Trade record host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"record filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"record UI resources");
    {
    const auto module=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");
    // Align engine-local cursors for keyboard cases; do not move the OS cursor.
    (void)Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(reinterpret_cast<void*>(ui.SystemAddress()),0.f,0.f);
    pal4::NativeGameDatabase db,shopdb;Check(db.Load(root)&&shopdb.Load(root,"shopdb.db"),"record databases");pal4::NativeShopRecordCatalog shops(shopdb);pal4::NativePrescriptionRecordCatalog recipes(db);
    pal4::NativePalGameIVTextureStorage game([](unsigned){throw std::logic_error("record fixture owns no dictionaries");});(void)game.Construct();
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    std::vector<State> original;unsigned compared{},rows_compared{},cells_compared{},empty{},dimmed{},worn{},captures{},key_cases{},pointer_cases{},mapped_price_columns{};bool recipe_modes[3]{},recipe_captures[3]{},buy_capture{};
    for(bool modern:{false,true}){
        pal4::NativeInventorySession inventory;inventory.BindDatabase(db);Check(inventory.Start()!=0,"record inventory");inventory.BindItemObserver([](unsigned){});inventory.BindEquipmentObserver([](unsigned){});
        pal4::NativeInventoryPrescriptions learned(inventory,recipes);pal4::PlayerManagerObjectState players{};pal4::NativeBaseObjectMemory memory;pal4::NativePlayerInventoryStateRuntime conditions(players,memory,inventory);
        std::shared_ptr<pal4::portable::ControlPageView> view;std::shared_ptr<pal4::NativeControlListBinding> binding;
        if(modern){view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"TradeWindow");binding=std::make_shared<pal4::NativeControlListBinding>("TradeWindow/",view,[&](auto member){return ui.ReadUiResource(member);});}
        std::array<unsigned,0x224/4> manager{};std::unique_ptr<pal4::NativeNumericSpinnerPool> pool;
        std::unique_ptr<pal4::NativeTradeWindowPropertyPages> properties;std::unique_ptr<pal4::NativeTradeWindowRecordPages> records;
        std::unique_ptr<pal4::NativeTradeWindowDetails> details;std::vector<std::string> endpoints;
        std::unique_ptr<pal4::NativeTradeWindowNavigation> navigation;std::unique_ptr<pal4::NativeTradeWindowData> data;std::unique_ptr<pal4::NativeTradeWindowInput> input;std::unique_ptr<pal4::NativeTradeWindowRepeat> repeat;
        unsigned prompts{},closes{},clicks{};bool fail_details{};
        pal4::NativeGameTimerQueue timers([](auto,auto){throw std::logic_error("unexpected record timer");},[&](auto owner,auto method,auto row,auto flag){repeat->Callback(owner,method,row,flag);});manager[0x1a0/4]=timers.Construct();
        pal4::NativeEventHandlerArray activity([&](auto member,auto slot){Check(bool(input),"record actual input owner");return input->Callback(member,slot);},[&](auto member,auto slot,auto event){return input->Predicate(member,slot,event);});
        pal4::NativeTradeWindowLayout layout(ui,root,Address(manager.data()),[&](auto method,auto event){
            if(method==0x48d1d0){if(fail_details)throw std::runtime_error("record detail failure");return details->Hover();}
            if(method==0x48d1a0){++clicks;return true;}
            if(method==0x48d290||method==0x48d310)return navigation->Event(method);
            if(method==0x48cc20||method==0x48cc80||method==0x48cce0)return repeat->Event(method,event);
            if(method==0x48d390){++prompts;return true;}
            if(method==0x48d680){++closes;return true;}
            throw std::logic_error("unbound record control method");
        },[&]{if(navigation)navigation->Close();if(data)data->Close();if(properties)properties->Close();if(records)records->Close();if(repeat)repeat->Close();if(details)details->Close();if(pool)pool->Close();},binding);
        pal4::NativeTradeDetailServices detail_services;
        detail_services.model=[&](auto model,auto texture,auto path){const auto text=[](auto v){return v?std::string(*v):std::string("<null>");};endpoints.push_back("model:"+text(model)+"|"+text(texture)+"|"+text(path));};
        detail_services.player_slot=[&](auto slot,auto player,auto item){endpoints.push_back("slot:"+std::to_string(slot-layout.FrameAddress())+":"+std::to_string(player)+":"+std::to_string(item?Word(item+0x90):0));};
        detail_services.hide_slot=[&](auto slot){endpoints.push_back("hide:"+std::to_string(slot-layout.FrameAddress()));};
        detail_services.total=[&]{if(properties)properties->QuantityChanged();};
        details=std::make_unique<pal4::NativeTradeWindowDetails>(layout,inventory,players,db,recipes,std::move(detail_services));
        const auto cancel=[&]{if(repeat)repeat->Cancel();};const auto clear=[&]{if(fail_details)throw std::runtime_error("record detail failure");details->Clear();};
        if(!modern)pool=std::make_unique<pal4::NativeNumericSpinnerPool>(ui,root,pal4::NativeSpinnerServices{[&](auto){properties->QuantityChanged();},[&](auto key,auto row,auto col){(void)layout.Event(key,{row,col});}});
        if(modern)properties=std::make_unique<pal4::NativeTradeWindowPropertyPages>(layout,inventory,pal4::NativeTradePropertyPageServices{cancel,clear});
        else properties=std::make_unique<pal4::NativeTradeWindowPropertyPages>(layout,inventory,*pool,pal4::NativeTradePropertyPageServices{cancel,clear});
        records=std::make_unique<pal4::NativeTradeWindowRecordPages>(layout,inventory,conditions,db,recipes,pal4::NativeTradeRecordPageServices{cancel,clear});
        repeat=std::make_unique<pal4::NativeTradeWindowRepeat>(layout,properties->QuantityAccess(),timers,Address(manager.data()));
        pal4::NativeTradeWindowInputServices services;services.close=[&]{++closes;};services.prompt=[&]{++prompts;};
        services.spinner_value=[&](auto token){return properties->QuantityAccess().value(token);};services.set_spinner_value=[&](auto token,auto value){properties->QuantityAccess().set_value(token,value);};input=std::make_unique<pal4::NativeTradeWindowInput>(layout,std::move(services));
        data=std::make_unique<pal4::NativeTradeWindowData>(layout,inventory,game,shops,recipes,activity,Address(manager.data()),[&](auto group,auto selected,auto forward){navigation->Update(group,selected,forward!=0);});
        navigation=std::make_unique<pal4::NativeTradeWindowNavigation>(layout,*data,*properties,*records,cancel);layout.BindParent(true);if(modern)view->PointerMove(0,0);
        const auto visible=[&](unsigned w){if(modern){const auto state=view->Snapshot();const auto& c=state.controls.at(binding->controls.Name(w));return c.visible.value_or(true);}return Export<bool (__thiscall*)(const void*,bool)>(module,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(reinterpret_cast<void*>(w),false);};
        const auto key=[&](unsigned code){std::array<unsigned,5> event{};event[4]=code;Check(activity.Size()==1,"record input activity selected");return activity.DispatchKeyDown(activity.GetLast(),Address(event.data()));};
        const auto snapshot=[&](std::string shop,unsigned profile,unsigned group,unsigned requested,std::string stage){State s;s.shop=std::move(shop);s.profile=profile;s.group=group;s.requested=requested;s.stage=std::move(stage);s.selected=layout.Word(group==0?0xec:group==1?0xf0:0xf4);s.buy=(layout.Word(0xf8)&255)!=0;s.left=visible(layout.Word(0x44));s.right=visible(layout.Word(0x48));s.activity=activity.GetLast()?activity.GetLast()-layout.FrameAddress():0;s.glow=(layout.Word(group==1?0x1b0:0x1a4)&255)!=0;s.prompts=prompts;s.closes=closes;const auto list=layout.Word(0x28);
            if(modern){const auto state=view->ListSnapshot("List");s.columns=state.column_widths;s.hover=state.hover;for(const auto& row:state.rows){std::vector<Cell> cells;for(const auto& c:row.cells)cells.push_back({c.key,c.quantity?c.quantity->text:c.text,c.dimmed,c.equipped,c.quantity?c.quantity->value:-1});s.rows.push_back(std::move(cells));}}
            else{const auto count=Export<unsigned (__thiscall*)(const void*)>(module,"?getColumnCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(list));s.hover=*reinterpret_cast<const int*>(list+0x4c0);const auto header=Export<void* (__thiscall*)(const void*)>(look,"?getListHeader@OLMultiColumnList@CEGUI@@QBEPAVListHeader@2@XZ")(reinterpret_cast<void*>(list));for(unsigned c=0;c<count;++c)s.columns.push_back(Export<float (__thiscall*)(const void*,unsigned)>(module,"?getColumnPixelWidth@ListHeader@CEGUI@@QBEMI@Z")(header,c));
                const auto rows=Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(list));for(unsigned row=0;row<rows;++row){std::vector<Cell> cells;for(unsigned col=0;col<count;++col){Cell c;const std::array grid{row,col};const auto item=Address(Export<void* (__thiscall*)(const void*,const void*)>(module,"?getItemAtGridReference@MultiColumnList@CEGUI@@QBEPAVListboxItem@2@ABUMCLGridRef@2@@Z")(reinterpret_cast<void*>(list),grid.data()));if(item){c.key=Word(item+312);c.dimmed=*reinterpret_cast<const std::uint8_t*>(item+421)!=0;if(group==1&&col==1){c.quantity=pool->Value(item);const auto text=Export<const void* (__thiscall*)(const void*)>(module,"?getText@Window@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(Word(Word(item+424)+432)));c.text=Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(text);}else{const auto text=Export<const void* (__thiscall*)(const void*)>(module,"?getText@ListboxItem@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(item));c.text=Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(text);if(group==0&&!s.buy&&col==0)c.equipped=Word(item+528)!=0;}}cells.push_back(std::move(c));}s.rows.push_back(std::move(cells));}}
            for(unsigned index=0;index<4;++index){const auto w=layout.Word(0x2c+index*4);if(modern){const auto values=view->Snapshot();s.detail_text[index]=values.controls.at(binding->controls.Name(w)).text.value_or("");}else{const auto value=Export<const void* (__thiscall*)(const void*)>(module,"?getText@Window@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(w));s.detail_text[index]=Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(value);}}
            s.endpoints=std::move(endpoints);endpoints.clear();return s;};
        const auto compare=[&](State s){if(!modern){original.push_back(std::move(s));return;}const auto& e=original.at(compared++);const auto context=s.shop+" p"+std::to_string(s.profile)+" g"+std::to_string(s.group)+" c"+std::to_string(s.requested)+" "+s.stage;
            Check(s.shop==e.shop&&s.profile==e.profile&&s.group==e.group&&s.requested==e.requested&&s.stage==e.stage,"record same case order");Check(s.rows==e.rows,"record cells: "+context);Check(s.columns==e.columns,"record column mapping: "+context);if(s.detail_text!=e.detail_text){std::ofstream diagnostic(out/"detail-mismatch.txt");diagnostic<<context<<" hover expected="<<e.hover<<" actual="<<s.hover<<'\n';for(unsigned i=0;i<4;++i)diagnostic<<i<<" expected="<<std::quoted(e.detail_text[i])<<" actual="<<std::quoted(s.detail_text[i])<<'\n';}Check(s.detail_text==e.detail_text,"record detail text: "+context);
            if(s.endpoints!=e.endpoints){std::ofstream diagnostic(out/"endpoint-mismatch.json");diagnostic<<"{\"context\":"<<std::quoted(context)<<",\"expected\":[";for(unsigned i=0;i<e.endpoints.size();++i){if(i)diagnostic<<',';diagnostic<<std::quoted(e.endpoints[i]);}diagnostic<<"],\"actual\":[";for(unsigned i=0;i<s.endpoints.size();++i){if(i)diagnostic<<',';diagnostic<<std::quoted(s.endpoints[i]);}diagnostic<<"]}";}
            Check(s.endpoints==e.endpoints,"record model/comparison requests: "+context);Check(s.selected==e.selected&&s.hover==e.hover&&s.activity==e.activity&&s.left==e.left&&s.right==e.right&&s.glow==e.glow&&s.prompts==e.prompts&&s.closes==e.closes,"record navigation state: "+context);
            rows_compared+=unsigned(s.rows.size());if(s.rows.empty())++empty;for(const auto& row:s.rows){cells_compared+=unsigned(row.size());for(const auto& c:row){if(c.dimmed)++dimmed;if(c.equipped)++worn;}}if(s.group==0&&!s.rows.empty()){Check(s.columns.size()==3,"record sparse source price column mapped");++mapped_price_columns;}if(s.group==2&&!s.rows.empty())recipe_modes[s.selected]=true;};
        const auto record=[&](const std::string& shop,unsigned profile,unsigned group,unsigned category,const std::string& stage){compare(snapshot(shop,profile,group,category,stage));};
        const auto hover=[&](int row){layout.HoverListRow(row);(void)details->Hover();};
        const auto capture=[&](const std::string& name){Check(frame.Begin(),"record frame begin");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();std::ofstream f(out/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());++captures;};
        for(unsigned profile=0;profile<4;++profile){cancel();properties->Clear();records->Clear();inventory.Reset();players.Fill(0);game.SetGameDataEntry(15,profile&1);std::vector<unsigned> owned;
            if(profile){for(const auto& row:db.Tables().at("Equip").rows){const auto id=std::get<unsigned>(row[0]),definition=inventory.EquipmentDefinitionAddress(id);if(definition&&Word(definition+0x94)<7)owned.push_back(inventory.ProcessEquipment(inventory.Address()+0x7c,id));}for(unsigned i=0;i<2;++i){const auto id=Word(owned.at(i)+0x90);owned.push_back(inventory.ProcessEquipment(inventory.Address()+0x7c,id));}
                for(std::size_t i=0;i<recipes.Records().size();++i)if(profile==3||i%2==0)(void)learned.Add(recipes.Records()[i][0]);for(std::size_t i=0;i<inventory.PropertyRecordCount();++i){const auto p=inventory.PropertyRecordAt(i);if(Word(p+4)<5)(void)inventory.AddItem(Word(p),2);}}
            if(profile>=2){(void)inventory.UpdateCounter(1000000);memory.WriteDword(Address(&players.slots[0])+0xb08,1);memory.WriteDword(Address(&players.slots[0])+0x920,Word(owned.at(0)+0x190));memory.WriteDword(Address(&players.slots[1])+0x920,Word(owned.at(1)+0x190));}
            data->SetActive(1);for(const auto& shop:shops.Shops())for(unsigned group:{0u,2u}){const auto id=std::string(shops.Text(Address(&shop)+4));data->Refresh(group,Address(&shop));record(id,profile,group,0,"initial");
                navigation->Event(0x48d310);record(id,profile,group,0,"next");navigation->Event(0x48d290);record(id,profile,group,0,"previous");
                for(const auto code:{200u,205u,208u,28u}){Check(key(code),"record ordinary keyboard routes");record(id,profile,group,0,"keyboard-"+std::to_string(code));}if(modern)++key_cases;
                for(unsigned category=0;category<(group==0?8u:3u);++category){if(group==0)records->Equipment(category);else records->Recipes(category);record(id,profile,group,category,"direct");
                    const auto count=modern?binding->RowCount(layout.Word(0x28)):Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(layout.Word(0x28)));
                    for(unsigned row=0;row<count;++row){hover(int(row));record(id,profile,group,category,"hover-"+std::to_string(row));}hover(-1);record(id,profile,group,category,"invalid-hover");if(count)hover(0);
                    if(modern&&binding->RowCount(layout.Word(0x28))){if(group==0&&!buy_capture){capture("record-buy");buy_capture=true;}if(group==2&&profile>=2&&!recipe_captures[category]){capture("record-recipe-"+std::to_string(category));recipe_captures[category]=true;}}}
            }
            data->SetActive(0);data->Refresh(0,0);for(unsigned category=0;category<8;++category){records->Equipment(category);record("sell",profile,0,category,"direct");if(modern&&profile==3&&category==0)capture("record-sell");}
            data->Refresh(1,0);for(unsigned category=0;category<5;++category){properties->Update(category);record("sell",profile,1,category,"direct");const auto count=modern?binding->RowCount(layout.Word(0x28)):Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<void*>(layout.Word(0x28)));for(unsigned row=0;row<count;++row){hover(int(row));record("sell",profile,1,category,"hover-"+std::to_string(row));}}
            // Switch all three owners through their real shared-list navigation.
            data->SetActive(1);data->Refresh(1,Address(&shops.Shops()[0]));record("switch",profile,1,0,"property");Check(key(205)&&key(203),"property keyboard quantities in shared list");record("switch",profile,1,0,"quantity-keys");data->Refresh(2,Address(&shops.Shops()[0]));record("switch",profile,2,0,"recipe");data->Refresh(0,Address(&shops.Shops()[0]));record("switch",profile,0,0,"equipment");
        }
        if(modern){
            data->SetActive(0);data->Refresh(0,0);records->Equipment(0);Check(binding->RowCount(layout.Word(0x28))>1,"record source equipment rows for input");view->Update(0);const auto list=view->Rectangle("List");const auto s=view->ListSnapshot("List");const auto r=1u;view->PointerMove(list[0]+12,list[1]+s.area[0]+s.tops[r]+8);view->PointerDown();view->PointerUp();Check(clicks==1&&view->ListSnapshot("List").hover==1,"record actual row pointer reaches source callback");++pointer_cases;
            const auto before=binding->ColumnCount(layout.Word(0x28));Check(before==3,"record original sparse column count");fail_details=true;bool failed{};try{records->Equipment(0);}catch(const std::runtime_error& e){failed=std::string(e.what())=="record detail failure";}fail_details=false;Check(failed&&!binding->OwnedItems(),"record partial error releases values");records->Equipment(0);
            Check(!pool&&!layout.RootAddress()&&layout.IsLive(),"record modern rows have no DLL list or root");
            Check(key(1)&&closes==1,"record Escape endpoint");layout.BindParent(false);Check(!view->Snapshot().document_open,"record close releases document");layout.BindParent(true);Check(view->Presented(),"record reopen");capture("record-reopened");
        }
        layout.BindParent(false);layout.Close();Check(!activity.Size(),"record activities released");activity.ReleaseStorage();timers.Destroy();Check(!timers.OutstandingAllocations(),"record timer cleanup");if(modern)Check(!binding->OwnedItems(),"record page values released");navigation.reset();data.reset();properties.reset();records.reset();input.reset();repeat.reset();details.reset();pool.reset();binding.reset();view.reset();
    }
    Check(compared==original.size()&&compared>2000&&cells_compared>1000&&dimmed&&worn&&empty&&mapped_price_columns&&recipe_modes[0]&&recipe_modes[1]&&recipe_modes[2]&&key_cases==39*2*4&&pointer_cases==1&&captures==6,"record coverage");
    std::ofstream metrics(out/"cases.json");metrics<<'[';for(unsigned i=0;i<original.size();++i){if(i)metrics<<',';const auto& s=original[i];metrics<<"{\"shop\":"<<std::quoted(s.shop)<<",\"profile\":"<<s.profile<<",\"group\":"<<s.group<<",\"category\":"<<s.requested<<",\"selected\":"<<s.selected<<",\"stage\":"<<std::quoted(s.stage)<<",\"columns\":"<<s.columns.size()<<",\"rows\":"<<s.rows.size()<<'}';}metrics<<']';game.Destroy();
    std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"compared_states\":"<<compared<<",\"compared_rows\":"<<rows_compared<<",\"compared_cells\":"<<cells_compared<<",\"empty_states\":"<<empty<<",\"dimmed_cells\":"<<dimmed<<",\"worn_cells\":"<<worn<<",\"mapped_price_states\":"<<mapped_price_columns<<",\"keyboard_cases\":"<<key_cases<<",\"source_record_values\":true,\"source_hover_details\":true,\"source_model_comparison_requests\":true,\"actual_model_comparison_rendering\":false,\"source_navigation\":true,\"three_owner_switches\":true,\"pointer_input\":true,\"failure_retry\":true,\"close_reopen\":true,\"no_legacy_value_rows\":true,\"framebuffer_captures\":"<<captures<<",\"actual_transactions\":false,\"production_trade_view\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"record UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"record-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Trade record/navigation component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
