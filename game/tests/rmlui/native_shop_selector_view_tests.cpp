#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_shop_selector_layout.h"
#include "core/inventory/native_shop_selector_availability.h"
#include "core/inventory/native_shop_selector_input.h"
#include "core/inventory/native_shop_record_catalog.h"
#include "core/inventory/native_trade_system_owner.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/resources/native_game_database.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/base/game_text_conversion.h"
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
#include <bit>
namespace {
void Check(bool v,const std::string& why){if(!v)throw std::runtime_error(why);}
struct Case{std::string shop;unsigned mode{};std::array<bool,8> visible{};std::array<std::array<float,4>,10> rectangles{};std::vector<unsigned> order;};
constexpr const char* Names[]{"BtnBuyEquip","BtnSellEquip","BtnBuyProp","BtnSellProp","BtnBuyDescription","BtnSmith","BtnTask","BtnExit","PanelButton","imgBottom"};
constexpr unsigned Methods[]{0x4864f0,0x486500,0x486510,0x486520,0x486530,0x486730,0x486570,0x486540};
constexpr unsigned Offsets[]{0x40,0x44,0x48,0x4c,0x50,0x54,0x58,0x5c,0xc0,0xc4};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;Check(!std::filesystem::exists(out),"new shop-selector component output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden selector component");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"selector filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"selector original UI");
    {pal4::NativeGameDatabase db,shopdb;Check(db.Load(root)&&shopdb.Load(root,"shopdb.db"),"selector actual databases");pal4::NativeShopRecordCatalog catalog(shopdb);pal4::NativeTradeSystemOwner trade;trade.Construct();trade.State()=0;
    pal4::NativePalGameIVTextureStorage game([](unsigned){throw std::logic_error("selector fixture owns no texture dictionaries");});game.Construct();
    const auto dll=GetModuleHandleA("CEGUIBase.dll");const auto visible=Export<bool (__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z");
    std::vector<Case> cases;std::array<std::array<unsigned,2>,8> original_positions{};
    {pal4::NativeShopSelectorLayout legacy(ui,root,db,[](unsigned,unsigned){return true;});pal4::NativeShopSelectorAvailability availability(legacy,catalog,trade,game);legacy.BindParent(true);
        for(unsigned i=0;i<8;++i)original_positions[i]={legacy.Word(0x80+i*8),legacy.Word(0x84+i*8)};
        std::vector<std::string> ids;for(const auto& r:catalog.Shops())ids.emplace_back(catalog.Text(reinterpret_cast<unsigned>(&r)+4));ids.push_back("__missing_shop__");
        for(const auto& id:ids)for(unsigned mode=0;mode<4;++mode){legacy.SetShopId(id);legacy.SetTaskScript(mode&2?"ShopTask":"");game.SetGameDataEntry(15,mode&1);availability.Refresh();Case c;c.shop=id;c.mode=mode;
            for(unsigned i=0;i<10;++i){const auto w=legacy.Word(Offsets[i]);const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(w);c.rectangles[i]={p.x,p.y,*reinterpret_cast<const float*>(w+268),*reinterpret_cast<const float*>(w+272)};if(i<8)c.visible[i]=visible(reinterpret_cast<void*>(w),false);}
            const auto begin=legacy.Word(0x30),end=legacy.Word(0x34);for(auto p=begin;p<end;p+=4){const auto w=*reinterpret_cast<const unsigned*>(p);for(unsigned i=0;i<8;++i)if(w==legacy.Word(Offsets[i]))c.order.push_back(i);}
            cases.push_back(std::move(c));
        }legacy.BindParent(false);legacy.Close();}
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    auto view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"TradeSelectWindow");
    const auto no_legacy=[&]{
        const auto wm=Export<void* (__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        const auto absent=[&](const char* name){pal4::detail::NativeString value(dll,"TradeSelectWindow/"+std::string(name));Check(!Export<bool (__thiscall*)(const void*,const void*)>(dll,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(wm,value.Data()),"ordinary selector created legacy control");};
        absent("Root");for(const auto* name:Names)absent(name);
    };
    no_legacy();
    std::unique_ptr<pal4::NativeShopSelectorInput> input;pal4::NativeShopSelectorLayout* current{};unsigned clicked{},closed{};unsigned last_method{};bool refuse_close{};
    pal4::NativeEventHandlerArray activity([&](unsigned a,unsigned slot){return input->Callback(a,slot);},[&](unsigned a,unsigned slot,unsigned e){return input->Predicate(a,slot,e);});
    pal4::NativeShopSelectorLayout modern(ui,root,db,[&](unsigned method,unsigned event){Check(current&&current->InCallback(),"modern selector callback scope");if(method==0x4af760||method==0x4af770)return input?input->Mouse(method,event):true;if(refuse_close)current->Close();++clicked;last_method=method;return true;},view);current=&modern;
    input=std::make_unique<pal4::NativeShopSelectorInput>(modern,activity,activity.Address()-0x134,[&]{++closed;modern.BindParent(false);activity.Remove(modern.FrameAddress()+0x28);});
    pal4::NativeShopSelectorAvailability availability(modern,catalog,trade,game);modern.BindParent(true);
    Check(!modern.RootAddress()&&modern.InputRootIdentity(),"modern selector has ordinary input identity without DLL root");no_legacy();
    constexpr unsigned Titles[]{147,148,145,146,149,258,189,30};for(unsigned i=0;i<8;++i){const auto original=db.FindTableTextById("GameString",Titles[i]);Check(original.has_value(),"selector original title");const auto state=view->Snapshot();const auto text=state.controls.at(Names[i]).text;Check(text==pal4::ConvertGameTextToUtf8(*original),"selector actual GameString title");}
    for(unsigned i=0;i<8;++i)for(unsigned j=0;j<2;++j)Check(std::abs(std::bit_cast<float>(modern.Word(0x80+i*8+j*4))-std::bit_cast<float>(original_positions[i][j]))<.000001f,"source relative position cache differs");
    std::ofstream metric(out/"case-metrics.json");metric<<'[';unsigned checked{},action_mask{};
    for(const auto& c:cases){modern.SetShopId(c.shop);modern.SetTaskScript(c.mode&2?"ShopTask":"");game.SetGameDataEntry(15,c.mode&1);availability.Refresh();view->Update(0);no_legacy();
        for(unsigned i=0;i<10;++i){if(i<8)Check(view->IsVisible(Names[i])==c.visible[i],"selector availability differs");const auto r=view->Rectangle(Names[i]);for(unsigned n=0;n<4;++n)Check(std::abs(r[n]-c.rectangles[i][n])<.025f,"selector geometry "+c.shop+" "+Names[i]+" part"+std::to_string(n)+"="+std::to_string(r[n])+" expected "+std::to_string(c.rectangles[i][n]));}
        std::vector<unsigned> order;for(auto p=modern.Word(0x30);p<modern.Word(0x34);p+=4)for(unsigned i=0;i<8;++i)if(*reinterpret_cast<unsigned*>(p)==modern.Word(Offsets[i]))order.push_back(i);Check(order==c.order,"original selector navigation order");
        for(unsigned i=0;i<8;++i)if(c.visible[i]&&!(action_mask&(1u<<i))){const auto r=view->Rectangle(Names[i]);const auto before=clicked;view->PointerMove(r[0]+r[2]*.5f,r[1]+r[3]*.5f);view->PointerDown();view->PointerUp();Check(clicked==before+1&&last_method==Methods[i],"every visible selector action reaches its original callback exactly once");action_mask|=1u<<i;}
        if(checked++)metric<<',';metric<<"{\"shop\":"<<std::quoted(c.shop)<<",\"mode\":"<<c.mode<<",\"buttons\":"<<order.size()<<",\"source_rectangles\":[";
        for(unsigned i=0;i<10;++i){if(i)metric<<',';metric<<'[';for(unsigned n=0;n<4;++n){if(n)metric<<',';metric<<c.rectangles[i][n];}metric<<']';}metric<<"],\"modern_rectangles\":[";
        for(unsigned i=0;i<10;++i){if(i)metric<<',';const auto r=view->Rectangle(Names[i]);metric<<'[';for(unsigned n=0;n<4;++n){if(n)metric<<',';metric<<r[n];}metric<<']';}metric<<"]}";
    }metric<<']';Check(bool(metric)&&action_mask==255,"selector case metrics and all eight real visible actions");
    const auto draw=[&](const char* name){Check(frame.Begin(),"selector frame begin");host.Draw([&]{view->Draw(0);});auto pixels=frame.ReadPixels();std::ofstream f(out/name,std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());return pixels;};
    // Use an actual shop with all goods categories to exercise dynamic packing.
    const Case* sample{};for(const auto& c:cases)if(c.order.size()>=6){sample=&c;break;}Check(sample,"actual shop with selector navigation");modern.SetShopId(sample->shop);modern.SetTaskScript(sample->mode&2?"ShopTask":"");game.SetGameDataEntry(15,sample->mode&1);availability.Refresh();activity.Insert(modern.FrameAddress()+0x28);activity.Update();
    view->PointerMove(799,599);view->PointerCancel();const auto baseline=draw("selector.rgba");const auto initial_clicks=clicked;const auto first=sample->order[0];auto r=view->Rectangle(Names[first]);view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();Check(clicked==initial_clicks,"cancelled selector click");view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();view->PointerUp();Check(clicked==initial_clicks+1&&last_method==Methods[first],"selector synchronous action");
    const auto key=[&](unsigned scan){std::array<unsigned,5> e{};e[4]=scan;const auto address=reinterpret_cast<unsigned>(e.data());return activity.Contains(address)?1:activity.DispatchKeyDown(activity.GetLast(),address);};
    Check(key(208)&&modern.Word(0x3c)==1,"selector keyboard down");const auto before=clicked;Check(key(28)&&clicked==before+1&&last_method==Methods[sample->order[1]],"selector keyboard Enter exactly once");
    const auto last=sample->order.back();r=view->Rectangle(Names[last]);const auto cancelled_before=clicked;
    view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();view->PointerCancel();view->PointerUp();
    Check(clicked==cancelled_before&&modern.Word(0x3c)==sample->order.size()-1,"cancelled selector release tracks current source navigation slot");
    Check(key(200)&&key(28)&&clicked==cancelled_before+1&&last_method==Methods[sample->order[sample->order.size()-2]],"selector cancelled pointer then Up/Enter keeps source order");no_legacy();
    view->PointerMove(799,599);view->PointerCancel();draw("selector-selected.rgba");Check(key(1)&&closed==1&&!view->Snapshot().document_open&&!activity.Size(),"selector original Escape and release");availability.Refresh();modern.BindParent(true);activity.Insert(modern.FrameAddress()+0x28);activity.Update();view->PointerMove(799,599);view->PointerCancel();Check(draw("selector-reopened.rgba")==baseline,"selector reopen exact pixels");
    refuse_close=true;r=view->Rectangle(Names[first]);view->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view->PointerDown();bool rejected{};try{view->PointerUp();}catch(const std::logic_error&){rejected=true;}Check(rejected&&!modern.InCallback()&&view->Presented(),"reject reentrant selector retirement");refuse_close=false;
    activity.Remove(modern.FrameAddress()+0x28);modern.BindParent(false);input.reset();modern.Close();Check(!modern.RootAddress()&&!modern.InputRootIdentity(),"selector retires both legacy and ordinary identities");no_legacy();view.reset();game.Destroy();
    std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"scope\":\"original shop selector controllers with RmlUi view\",\"source_cases\":"<<checked<<",\"source_geometry\":true,\"legacy_layout_absent\":true,\"pointer_release_navigation\":true,\"original_availability\":true,\"navigation_order\":true,\"all_eight_callbacks\":true,\"source_titles\":true,\"synchronous_input_cancel\":true,\"keyboard_actions\":true,\"close_reopen\":true,\"retirement_guard\":true,\"actual_transactions\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"selector normal UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"usage: selector-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("shop selector component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
