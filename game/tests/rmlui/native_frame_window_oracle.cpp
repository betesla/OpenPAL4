#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#define TIXML_USE_STL
#include "../../third_party/tinyxml-2.5.3/tinyxml.h"
#include <rtfsyst.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <map>
namespace {
void Check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
void Run(const std::filesystem::path& root,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new FrameWindow oracle directory");std::filesystem::create_directories(output);
    pal4::test::NativeExceptionTrace trace;pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden FrameWindow oracle");
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER),"FrameWindow client geometry");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"oracle filesystem");
    pal4::NativeCeguiUiSession ui;
    std::cout<<"Frame oracle: initialize original resources"<<std::endl;
    if(!ui.Start(root,800,600)||!ui.LoadOriginalPuzzleFont(root)||!ui.InitializeWidgetRendering(root)||
       !ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")||!ui.LoadOriginalMainLayout()||
       !ui.HideMainLayout()||!ui.PrepareOriginalCombatResources(root))throw std::runtime_error("FrameWindow resources: "+ui.LastError());
    std::cout<<"Frame oracle: resources ready"<<std::endl;
    {
    const auto dll=GetModuleHandleW(L"CEGUIBase.dll");using pal4::detail::Export;using pal4::detail::NativeString;
    const auto manager=Export<void*(__cdecl*)()>(dll,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    // The full XML faults in original OLComboDropList::storeFrameSizes before
    // its list skin is initialized. Isolate the actual FrameWindow root here;
    // this oracle makes no claim about the Combobox or complete page loading.
    const auto bytes=ui.ReadUiResource("layouts/CombatEventOutput.xml");Check(bool(bytes),"original source XML");
    TiXmlDocument xml;const std::string source(bytes->begin(),bytes->end());xml.Parse(source.c_str(),nullptr,TIXML_ENCODING_UTF8);Check(!xml.Error(),"parse original source XML");
    auto* definition=xml.RootElement()->FirstChildElement("Window");Check(definition,"source FrameWindow root");
    NativeString type(dll,definition->Attribute("Type")),name(dll,"FrameOracle/WinCombatEventOutput");
    auto* window=Export<void*(__thiscall*)(void*,const void*,const void*)>(dll,"?createWindow@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@0@Z")(manager,type.Data(),name.Data());
    Check(window,"create original FrameWindow");
    Export<void(__thiscall*)(void*,void*)>(dll,"?addChildWindow@Window@CEGUI@@QAEXPAV12@@Z")(reinterpret_cast<void*>(ui.UiRootIdentity()),window);
    for(auto* property=definition->FirstChildElement("Property");property;property=property->NextSiblingElement("Property")){
        NativeString key(dll,property->Attribute("Name")),value(dll,property->Attribute("Value"));
        Export<void(__thiscall*)(void*,const void*,const void*)>(dll,"?setProperty@Window@CEGUI@@QAEXABVString@2@0@Z")(window,key.Data(),value.Data());
    }
    std::cout<<"Frame oracle: root source properties applied"<<std::endl;
    auto* text_definition=definition->FirstChildElement("Window");Check(text_definition&&std::string_view(text_definition->Attribute("Name"))=="EditEventOutput","source multiline child");
    NativeString text_type(dll,text_definition->Attribute("Type")),text_name(dll,"FrameOracle/EditEventOutput");
    auto* text_window=Export<void*(__thiscall*)(void*,const void*,const void*)>(dll,"?createWindow@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@0@Z")(manager,text_type.Data(),text_name.Data());Check(text_window,"original multiline child");
    Export<void(__thiscall*)(void*,void*)>(dll,"?addChildWindow@Window@CEGUI@@QAEXPAV12@@Z")(window,text_window);
    for(auto* p=text_definition->FirstChildElement("Property");p;p=p->NextSiblingElement("Property")){
        NativeString key(dll,p->Attribute("Name")),value(dll,p->Attribute("Value"));Export<void(__thiscall*)(void*,const void*,const void*)>(dll,"?setProperty@Window@CEGUI@@QAEXABVString@2@0@Z")(text_window,key.Data(),value.Data());
    }
    Export<void(__thiscall*)(void*,bool)>(dll,"?setVisible@Window@CEGUI@@QAEX_N@Z")(window,true);
    auto box=[&](void* w){const auto p=pal4::NativeCeguiWindowPointerEvents(dll).AbsolutePosition(reinterpret_cast<unsigned>(w));return std::array<float,4>{p.x,p.y,*reinterpret_cast<float*>(reinterpret_cast<unsigned>(w)+268u),*reinterpret_cast<float*>(reinterpret_cast<unsigned>(w)+272u)};};
    std::map<std::string,void*> children;
    const auto count=Export<unsigned(__thiscall*)(const void*)>(dll,"?getChildCount@Window@CEGUI@@QBEIXZ")(window);
    std::ofstream report(output/"oracle.json");report<<std::setprecision(9)<<"{\"scope\":\"original public DLL root FrameWindow behavior, source properties, no game controller or Combobox\",\"children\":[";
    for(unsigned i=0;i<count;++i){
        auto* child=Export<void*(__thiscall*)(const void*,unsigned)>(dll,"?getChildAtIdx@Window@CEGUI@@QBEPAV12@I@Z")(window,i);
        const auto* name=Export<const void*(__thiscall*)(const void*)>(dll,"?getName@Window@CEGUI@@QBEABVString@2@XZ")(child);
        const std::string text=Export<const char*(__thiscall*)(const void*)>(dll,"?c_str@String@CEGUI@@QBEPBDXZ")(name);children[text]=child;
        const auto r=box(child);if(i)report<<',';report<<"{\"name\":"<<std::quoted(text)<<",\"rect\":["<<r[0]<<','<<r[1]<<','<<r[2]<<','<<r[3]<<"]}";
    }
    auto find=[&](std::string_view suffix){for(const auto& [name,child]:children)if(name.ends_with(suffix))return child;throw std::runtime_error("original automatic FrameWindow child missing");};
    auto* title=find("__auto_titlebar__");auto* close=find("__auto_closebutton__");
    const bool dragging=Export<bool(__thiscall*)(const void*)>(dll,"?isDragMovingEnabled@FrameWindow@CEGUI@@QBE_NXZ")(window);
    const bool sizing=Export<bool(__thiscall*)(const void*)>(dll,"?isSizingEnabled@FrameWindow@CEGUI@@QBE_NXZ")(window);
    const float sizing_border=Export<float(__thiscall*)(const void*)>(dll,"?getSizingBorderThickness@FrameWindow@CEGUI@@QBEMXZ")(window);
    const auto system=reinterpret_cast<void*>(ui.SystemAddress());
    auto move=[&](float x,float y){(void)Export<bool(__thiscall*)(void*,float,float)>(dll,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(system,x,y);};
    auto down=[&]{(void)Export<bool(__thiscall*)(void*,unsigned)>(dll,"?injectMouseButtonDown@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);};
    auto up=[&]{(void)Export<bool(__thiscall*)(void*,unsigned)>(dll,"?injectMouseButtonUp@System@CEGUI@@QAE_NW4MouseButton@2@@Z")(system,0);};
    const auto before=box(window),tb=box(title);move(tb[0]+tb[2]/2,tb[1]+tb[3]/2);down();move(tb[0]+tb[2]/2+60,tb[1]+tb[3]/2+40);up();const auto after=box(window);
    const auto next=box(title);move(next[0]+next[2]/2,next[1]+next[3]/2);down();move(next[0]+next[2]/2+20,next[1]+next[3]/2+10);
    const auto cancelled=box(window);Export<void(__thiscall*)(void*)>(dll,"?releaseInput@Window@CEGUI@@QAEXXZ")(title);move(next[0]+next[2]/2+70,next[1]+next[3]/2+60);up();const auto settled=box(window);
    const auto cb=box(close);const bool close_hit=cb[2]>0&&cb[3]>0;if(close_hit){move(cb[0]+cb[2]/2,cb[1]+cb[3]/2);down();up();}
    const bool visible=Export<bool(__thiscall*)(const void*,bool)>(dll,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(window,false);
    report<<"],\"drag_enabled\":"<<(dragging?"true":"false")<<",\"sizing_enabled\":"<<(sizing?"true":"false")<<",\"sizing_border\":"<<sizing_border<<",\"drag_delta\":["<<after[0]-before[0]<<','<<after[1]-before[1]<<"],\"cancel_drag_delta\":["<<cancelled[0]-after[0]<<','<<cancelled[1]-after[1]<<"],\"post_cancel_delta\":["<<settled[0]-cancelled[0]<<','<<settled[1]-cancelled[1]<<"],\"close_has_hit_area\":"<<(close_hit?"true":"false")<<",\"close_button_hides_without_subscriber\":"<<(close_hit?(visible?"false":"true"):"null")<<",\"os_input_injected\":false,\"resize\":[";
    const auto rectangle=[&](const auto& r){report<<'['<<r[0]<<','<<r[1]<<','<<r[2]<<','<<r[3]<<']';};
    unsigned resize_index{};
    for(const auto [fx,fy,dx,dy]:std::array<std::array<float,4>,10>{{{1,.5f,40,0},{.5f,1,0,30},{1,1,40,30},{0,0,30,20},{0,.5f,30,0},{1,1,500,150},{1,.5f,600,0},{.5f,1,0,200},{1,1,1200,1000},{1,1,-400,-500}}}){
        NativeString area_key(dll,"UnifiedAreaRect");
        const char* area=nullptr;for(auto* p=definition->FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))if(std::string_view(p->Attribute("Name"))=="UnifiedAreaRect")area=p->Attribute("Value");
        Check(area,"source root area");NativeString value(dll,area);Export<void(__thiscall*)(void*,const void*,const void*)>(dll,"?setProperty@Window@CEGUI@@QAEXABVString@2@0@Z")(window,area_key.Data(),value.Data());
        const auto start=box(window),text_start=box(text_window);const float x=start[0]+(fx==0?1:fx==1?start[2]-1:start[2]*fx),y=start[1]+(fy==0?1:fy==1?start[3]-1:start[3]*fy);
        move(x,y);down();move(x+dx,y+dy);up();
        if(resize_index++)report<<',';report<<"{\"pointer\":["<<x<<','<<y<<"],\"delta\":["<<dx<<','<<dy<<"],\"before\":";rectangle(start);report<<",\"after\":";rectangle(box(window));report<<",\"text_before\":";rectangle(text_start);report<<",\"text_after\":";rectangle(box(text_window));report<<'}';
    }
    report<<"]}";Check(bool(report),"FrameWindow oracle receipt");
    Export<void(__thiscall*)(void*,void*)>(dll,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,window);
    } // Original DLL strings must die before the session unloads that DLL.
    ui.Stop();
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==3,"FrameWindow GAME_ROOT OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2]);desktop.Check("FrameWindow oracle");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
