#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/inventory/native_trade_window_layout.h"
#include "ui/game/native_listbox_spinner_item.h"
#include "core/inventory/native_trade_window_repeat.h"
#include "core/session/native_game_timer_queue.h"
#include "core/inventory/native_inventory_session.h"
#include "core/resources/native_game_database.h"
#include "core/inventory/trade_window_trade_actions.h"
#include "ports/windows_rw/ui/native_cegui_default_list_item.h"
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
#include <cmath>
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
unsigned Word(unsigned p){return *reinterpret_cast<const unsigned*>(p);}
struct Oracle {std::array<float,4> list{},area{},left{},text{},right{};float row_height{};std::vector<std::string> events;};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;using pal4::detail::NativeString;
    Check(!std::filesystem::exists(out),"new quantity evidence directory required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden quantity host");
    struct Fs {bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"quantity filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"quantity original UI");
    Oracle source;const auto module=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");
    const auto rectangle=[&](unsigned window){const auto p=pal4::NativeCeguiWindowPointerEvents(module).AbsolutePosition(window);return std::array{p.x,p.y,*reinterpret_cast<const float*>(window+268),*reinterpret_cast<const float*>(window+272)};};
    std::array<unsigned,0x224/4> manager{};
    {
        std::vector<std::unique_ptr<pal4::NativeCeguiDefaultListItem>> cells;
        std::unique_ptr<pal4::NativeListboxSpinnerItem> spinner;
        pal4::NativeNumericSpinnerPool pool(ui,root,{[&](auto){source.events.push_back("changed");},[&](auto key,auto,auto){source.events.push_back(key==0x8b1860?"press":key==0x8b185c?"press-left":"release");}});
        pal4::NativeTradeWindowLayout layout(ui,root,Address(manager.data()),[](auto,auto){return true;},[&]{const auto w=reinterpret_cast<void*>(layout.Word(0x28));Export<void (__thiscall*)(void*)>(module,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(w);spinner.reset();cells.clear();pool.Close();});
        layout.BindParent(true);const auto list=layout.Word(0x28);
        constexpr float widths[]{.38f,.2f,.15000001f,.17f};
        for(unsigned column=0;column<4;++column){NativeString title(module,"");Export<void (__thiscall*)(void*,const void*,unsigned,float)>(module,"?addColumn@MultiColumnList@CEGUI@@QAEXABVString@2@IM@Z")(reinterpret_cast<void*>(list),title.Data(),column,widths[column]);}
        (void)Export<unsigned (__thiscall*)(void*,unsigned)>(module,"?addRow@MultiColumnList@CEGUI@@QAEII@Z")(reinterpret_cast<void*>(list),0);
        for(unsigned col=0;col<4;++col){unsigned item{};if(col==1){spinner=pool.Create();spinner->Bind(list,0);spinner->SetRange(0,5);item=spinner->Address();}else{auto cell=std::make_unique<pal4::NativeCeguiDefaultListItem>(module,look,list,col==0?"Quantity item":col==2?"5":"10");item=cell->Address();cells.push_back(std::move(cell));}Export<void (__thiscall*)(void*,void*,unsigned,unsigned)>(module,"?setItem@MultiColumnList@CEGUI@@QAEXPAVListboxItem@2@II@Z")(reinterpret_cast<void*>(list),reinterpret_cast<void*>(item),col,0);}
        Check(frame.Begin()&&ui.Render(),"original spinner render");(void)frame.ReadPixels();pool.RethrowEventError();layout.RethrowEventError();
        source.list=rectangle(list);Export<void* (__thiscall*)(const void*,void*)>(look,"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(reinterpret_cast<void*>(list),source.area.data());
        source.row_height=Export<float (__thiscall*)(const void*,unsigned)>(module,"?getHighestRowItemHeight@MultiColumnList@CEGUI@@IBEMI@Z")(reinterpret_cast<void*>(list),0);
        const auto numeric=Word(spinner->Address()+424);source.left=rectangle(Word(numeric+424));source.text=rectangle(Word(numeric+432));source.right=rectangle(Word(numeric+428));
        source.events.clear();(void)pal4::NativeCeguiWindowPointerEvents(module).HandleMouseAtCenter(Word(numeric+428));pool.RethrowEventError();Check(spinner->Value()==1,"original pointer increment");
        layout.BindParent(false);layout.Close();
    }
    std::ofstream report(out/"oracle.json");report<<"{\"list\":[";const auto write=[&](const auto& a){for(unsigned i=0;i<a.size();++i){if(i)report<<',';report<<a[i];}};write(source.list);report<<"],\"area\":[";write(source.area);report<<"],\"row_height\":"<<source.row_height<<",\"left\":[";write(source.left);report<<"],\"text\":[";write(source.text);report<<"],\"right\":[";write(source.right);report<<"],\"events\":[";for(unsigned i=0;i<source.events.size();++i){if(i)report<<',';report<<std::quoted(source.events[i]);}report<<"]}";Check(bool(report),"quantity oracle report");

    {
        using Phase=pal4::portable::ControlQuantityEvent::Phase;
        using Direction=pal4::SpinnerDirection;
        using Quantity=pal4::portable::QuantitySpinner;
        pal4::NativeGameDatabase db;Check(db.Load(root),"quantity actual database");
        pal4::NativeInventorySession inventory;inventory.BindDatabase(db);Check(inventory.Start()!=0,"quantity inventory start");inventory.Reset();
        constexpr unsigned product_id=3131;Check(inventory.PropertyAddress(product_id)!=0,"quantity original product");
        const auto price=inventory.ReadDword(inventory.PropertyAddress(product_id)+0x90);
        pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
        auto view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"TradeWindow");
        std::vector<std::unique_ptr<Quantity>> quantities;
        std::unique_ptr<pal4::NativeTradeWindowRepeat> repeat;
        pal4::NativeGameTimerQueue timers([](auto,auto){throw std::logic_error("unexpected quantity callback");},[&](auto owner,auto method,auto row,auto flag){repeat->Callback(owner,method,row,flag);});
        manager[0x1a0/4]=timers.Construct();
        pal4::NativeTradeWindowLayout layout(ui,root,Address(manager.data()),[](auto,auto){return true;},[&]{if(repeat)repeat->Close();});
        Export<void (__thiscall*)(void*,bool)>(module,"?setVisible@Window@CEGUI@@QAEX_N@Z")(reinterpret_cast<void*>(layout.RootAddress()),false);
        layout.Word(0xe8)=1;
        struct Total final:pal4::ITradeWindowTotalPriceRuntime {
            pal4::NativeTradeWindowLayout& layout;pal4::NativeInventorySession& inventory;
            std::vector<std::unique_ptr<Quantity>>& quantities;pal4::portable::ControlPageView& view;std::string text;
            Total(pal4::NativeTradeWindowLayout& l,pal4::NativeInventorySession& i,std::vector<std::unique_ptr<Quantity>>& q,pal4::portable::ControlPageView& v):layout(l),inventory(i),quantities(q),view(v){}
            unsigned ReadWord(unsigned p)override{if(p>312&&p<=312+quantities.size())return product_id;return inventory.ReadDword(p);}
            std::uint8_t ReadByte(unsigned p)override{return *reinterpret_cast<const std::uint8_t*>(p);}
            int RowCount(unsigned list)override{Check(list==layout.Word(0x28),"quantity total list identity");return int(quantities.size());}
            unsigned GridItem(unsigned list,int row,int col)override{Check(list==layout.Word(0x28)&&col==1&&row>=0&&unsigned(row)<quantities.size(),"quantity total cell identity");return unsigned(row)+1;}
            int SpinnerValue(unsigned token)override{return quantities.at(token-1)->State().value;}
            unsigned GameDatabase()override{return inventory.GetGameDatabase();}
            bool ContainsCharacterItem(unsigned db,unsigned id)override{Check(db==GameDatabase(),"quantity total database");return inventory.PropertyAddress(id)!=0;}
            unsigned ResolveCharacterItem(unsigned db,unsigned id)override{Check(db==GameDatabase(),"quantity total database");return inventory.PropertyAddress(id);}
            unsigned InventorySubsystem()override{return inventory.Address();}
            unsigned FindInventoryEntry(unsigned,unsigned,unsigned)override{throw std::logic_error("quantity component only validates buy totals");}
            void SetWindowText(unsigned window,std::string_view value)override{Check(window==layout.Word(0x38),"quantity total label identity");text=value;view.SetText("StaticNeedMoney",value);}
        } total(layout,inventory,quantities,*view);
        std::vector<std::string> events;unsigned selections{},row_activations{};bool close_on_change{},throw_on_change{},close_on_cancel{},throw_on_press{};
        for(unsigned row=0;row<24;++row){quantities.push_back(std::make_unique<Quantity>(Quantity::Callbacks{[&]{
            events.emplace_back("changed");pal4::TradeWindowTradeActions::UpdateTotalPrice(layout.FrameAddress(),total);
            if(close_on_change)view->SetPresented(false);
            if(throw_on_change)throw std::runtime_error("quantity change failure");
        },[&,row]{++selections;view->SetListSelected("List",int(row));}}));quantities.back()->SetRange(0,5);}
        std::vector<pal4::portable::ControlListColumn> columns;
        constexpr float fractions[]{.38f,.2f,.15000001f,.17f};for(float fraction:fractions)columns.push_back({"",fraction,{}});
        view->SetListColumns("List",columns,true);
        bool first=true;
        const auto publish=[&]{std::vector<pal4::portable::ControlListRow> rows;for(unsigned i=0;i<quantities.size();++i){pal4::portable::ControlListRow row;row.key=i+1;row.text="Quantity item";
            row.cells={{product_id,"Quantity item"},{product_id,""},{product_id,"5"},{product_id,"10"}};row.cells[1].quantity=quantities[i]->State();rows.push_back(std::move(row));}
            view->SetListRows("List",rows,!first);first=false;};
        pal4::NativeTradeQuantityAccess access;
        access.item=[&](int row){if(row<0||unsigned(row)>=quantities.size())throw std::out_of_range("modern quantity row");return unsigned(row)+1;};
        access.value=[&](unsigned token){return quantities.at(token-1)->State().value;};
        access.set_value=[&](unsigned token,int value){quantities.at(token-1)->SetValue(value);publish();};
        access.hover=[&](int row){view->SetListHover("List",row);};
        bool incomplete{};try{pal4::NativeTradeWindowRepeat invalid(layout,pal4::NativeTradeQuantityAccess{},timers,Address(manager.data()));}catch(const std::invalid_argument&){incomplete=true;}Check(incomplete,"quantity repeat rejects incomplete view access");
        repeat=std::make_unique<pal4::NativeTradeWindowRepeat>(layout,std::move(access),timers,Address(manager.data()));
        view->BindInput([&](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)++row_activations;});
        view->BindQuantityInput([&](const auto& e){Check(e.control=="List"&&e.column==1,"typed quantity control identity");
            if(e.phase==Phase::press){events.emplace_back("press");const std::array payload{e.row,0u};repeat->Event(e.direction==Direction::increase?0x48cc80:0x48cc20,Address(payload.data()));if(throw_on_press)throw std::runtime_error("quantity press failure");}
            else if(e.phase==Phase::activate){quantities.at(e.row)->Click(e.direction);publish();}
            else{events.emplace_back(e.phase==Phase::cancel?"cancel":"release");repeat->Cancel();if(e.phase==Phase::cancel&&close_on_cancel)view->SetPresented(false);}
        });
        publish();view->SetPresented(true);view->Update(0);
        auto state=view->ListSnapshot("List");const auto rect=view->Rectangle("List");Check(state.quantities.size()==24,"all quantity cells own geometry");
        for(unsigned i=0;i<4;++i)Check(std::abs(state.area[i]-source.area[i])<.02f,"quantity original list area");Check(state.heights[0]==source.row_height,"quantity original row height");
        const auto compare=[&](const auto& a,const auto& b){Check(std::abs(a[0]+rect[0]-b[0])<.02f&&std::abs(a[1]+rect[1]-b[1])<.02f&&std::abs(a[2]-b[2])<.02f&&std::abs(a[3]-b[3])<.02f,"quantity original button/text geometry");};
        compare(state.quantities[0].decrease,source.left);compare(state.quantities[0].value,source.text);compare(state.quantities[0].increase,source.right);
        const auto point=[&](unsigned row,bool right){const auto s=view->ListSnapshot("List");const auto& g=s.quantities.at(row);const auto r=right?g.increase:g.decrease;const auto list=view->Rectangle("List");view->PointerMove(list[0]+r[0]+r[2]/2,list[1]+r[1]-s.scroll+r[3]/2);};
        const auto draw=[&](const char* name){Check(frame.Begin(),"quantity frame begin");host.Draw([&]{view->Draw(0);});const auto pixels=frame.ReadPixels();std::ofstream f(out/name,std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(f),"quantity framebuffer output");return pixels;};
        const auto stopped=[&]{const auto& queue=*reinterpret_cast<const pal4::TimedCallbackCollectionState*>(timers.Address());for(auto p=Word(queue.event_head);p!=queue.event_head;p=Word(p))if(Word(p+0x20))return false;for(auto p=Word(queue.timer_head);p!=queue.timer_head;p=Word(p))if(Word(p+0x24))return false;return true;};
        events.clear();point(0,true);view->PointerDown();view->PointerUp();Check(events==source.events&&quantities[0]->State().value==1&&selections==1&&!row_activations,"quantity real source press/change/release ordering and separate row action");
        Check(total.text==std::to_string(price),"quantity synchronous total uses original product price algorithm");draw("quantity-one.rgba");
        events.clear();point(0,true);view->PointerDown();timers.Update(.19f);Check(quantities[0]->State().value==1,"quantity original repeat delay");timers.Update(.02f);Check(quantities[0]->State().value==1&&timers.Count()==1,"quantity delay schedules periodic callback");timers.Update(.1f);Check(quantities[0]->State().value==2,"quantity repeat changes real controller value");draw("quantity-held.rgba");
        timers.Update(.11f);Check(quantities[0]->State().value==3&&total.text==std::to_string(price*3),"quantity repeat publishes total and preserves pressed gesture");view->PointerUp();Check(quantities[0]->State().value==4&&stopped(),"quantity release clicks once after repeats and releases callbacks immediately");
        timers.Update(1.f);Check(quantities[0]->State().value==4&&!timers.Count()&&!timers.EventCount(),"original queue unlinks released nodes on next update without calling them");
        point(0,true);view->PointerDown();view->PointerCancel();view->PointerUp();const auto cancelled=quantities[0]->State().value;timers.Update(1.f);Check(quantities[0]->State().value==cancelled&&!timers.Count()&&!timers.EventCount()&&events.back()=="cancel","quantity cancel stops repeat without click");
        point(0,true);view->PointerDown();view->PointerMove(799,599);view->PointerUp();timers.Update(1.f);Check(quantities[0]->State().value==cancelled&&!timers.Count()&&!timers.EventCount(),"quantity release outside stops repeat without click");
        point(0,true);view->PointerDown();view->PointerUp();Check(quantities[0]->State().value==5,"quantity reaches upper bound");events.clear();point(0,true);view->PointerDown();view->PointerUp();Check(events.empty()&&quantities[0]->State().value==5&&!row_activations,"disabled numeric button cannot start repeat");
        view->ScrollListRow("List",23,false);point(23,true);view->PointerDown();view->PointerUp();Check(quantities[23]->State().value==1,"quantity scrolled row uses its own identity");draw("quantity-scrolled.rgba");
        view->SetListScroll("List",0);point(0,false);view->PointerDown();view->SetVisible("List",false);timers.Update(1.f);Check(!timers.Count()&&!timers.EventCount(),"hidden list cancels held quantity");view->SetVisible("List",true);view->PointerUp();
        point(0,false);view->PointerDown();view->SetEnabled("Root",false);timers.Update(1.f);Check(!timers.Count()&&!timers.EventCount(),"disabled parent cancels held quantity");view->SetEnabled("Root",true);view->PointerUp();
        point(0,false);view->PointerDown();const auto replacement=view->ListSnapshot("List").rows;view->SetListRows("List",replacement);timers.Update(1.f);Check(!timers.Count()&&!timers.EventCount(),"replaced rows cancel old held quantity before replacement");view->PointerUp();
        point(0,false);view->PointerDown();auto changed_cell=view->ListSnapshot("List").rows;changed_cell[0].cells[1].quantity.reset();view->SetListRows("List",changed_cell,true);timers.Update(1.f);Check(!timers.Count()&&!timers.EventCount(),"replacing quantity cell kind cancels preserved row gesture");view->PointerUp();publish();
        point(0,false);view->PointerDown();view->SetPresented(false);timers.Update(1.f);Check(!view->Snapshot().document_open&&!timers.Count()&&!timers.EventCount(),"quantity close cancels captured repeat and releases document");view->SetPresented(true);
        point(0,false);view->PointerDown();view->PointerUp();Check(quantities[0]->State().value==4,"quantity reopens and decrements normally");
        close_on_change=true;point(0,false);view->PointerDown();view->PointerUp();close_on_change=false;Check(!view->Presented()&&!view->Snapshot().document_open&&stopped(),"quantity callback closes page synchronously without stale viewport access");view->SetPresented(true);
        throw_on_change=true;point(0,false);view->PointerDown();bool threw{};try{view->PointerUp();}catch(const std::runtime_error& e){threw=std::string(e.what())=="quantity change failure";}throw_on_change=false;Check(threw&&stopped(),"quantity exception still releases original repeat timer");
        publish();throw_on_press=true;point(0,false);bool press_threw{};try{view->PointerDown();}catch(const std::runtime_error& e){press_threw=std::string(e.what())=="quantity press failure";}throw_on_press=false;Check(press_threw&&stopped(),"quantity failed press cancels callback and capture");view->PointerUp();
        close_on_cancel=true;point(0,false);view->PointerDown();auto retiring=view->ListSnapshot("List").rows;retiring[0].cells[1].quantity.reset();view->SetListRows("List",retiring,true);close_on_cancel=false;Check(!view->Snapshot().document_open&&stopped(),"quantity external rebuild can close page in cancellation callback");publish();view->SetPresented(true);
        // Portable owner opts in; the original timer is not advanced in this case.
        quantities[0]->SetValue(4);publish();view->SetQuantityRepeat(true);view->SetListScroll("List",0);
        const auto before_repeat=quantities[0]->State().value;
        point(0,false);view->PointerDown();view->Update(.39f);
        Check(quantities[0]->State().value==before_repeat,"portable hold waits for delay");
        view->Update(.02f);Check(quantities[0]->State().value==before_repeat-1,"portable hold repeats");
        view->Update(.11f);Check(quantities[0]->State().value==before_repeat-2,"portable hold repeats again");
        view->PointerUp();Check(quantities[0]->State().value==before_repeat-2,"portable release does not add an extra click");
        view->SetQuantityRepeat(false);timers.Update(1.f);
        view->PointerCancel();view->PointerMove(799,599);draw("quantity-reopened.rgba");
        view->SetPresented(false);view->BindQuantityInput({});view->BindInput({});repeat->Close();repeat.reset();layout.Close();timers.Destroy();Check(!timers.OutstandingAllocations(),"quantity timer owner cleanup");view.reset();
        std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"source_geometry\":true,\"source_event_order\":true,\"original_repeat_timer\":true,\"original_total_price\":true,\"cancel_outside_disabled\":true,\"scroll_identity\":true,\"hidden_disabled_replaced_cancel\":true,\"close_reopen\":true,\"callback_close_and_exception\":true,\"quantity_rows\":24,\"actual_transactions\":false,\"production_trade_view\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"quantity normal UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"quantity-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Trade quantity component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
