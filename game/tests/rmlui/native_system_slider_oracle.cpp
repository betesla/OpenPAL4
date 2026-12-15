#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/resources/native_game_database.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cstring>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& output){
    std::filesystem::create_directories(output);pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden slider oracle device");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"slider filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&
        ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.LoadOriginalSystemSettingLayout(root),"original settings oracle resources");
    const auto module=GetModuleHandleA("CEGUIBase.dll");using pal4::detail::Export;
    const auto wm=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto find=[&](std::string_view name){pal4::detail::NativeString key(module,"SystemSetting/"+std::string(name));return reinterpret_cast<unsigned>(Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(wm,key.Data()));};
    pal4::NativeCeguiWindowPointerEvents pointer(module);
    RECT bounds{0,0,800,600};Check(AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"oracle client");
    Check(ui.HideMainLayout()&&ui.BindSystemSettingParent(true),"oracle settings attach");
    pal4::NativeGameDatabase database;pal4::DialogManagerState globals;
    Check(database.Load(root)&&ui.InitializeSystemSettingSaveControls(database)&&ui.PopulateSystemSettingSavePage(root,database,globals,0,true),"original system list data");
    {const auto list=find("List");std::array<float,4> area{};
        Export<void* (__thiscall*)(const void*,void*)>(GetModuleHandleA("OIRAMLOOK.dll"),"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(reinterpret_cast<void*>(list),area.data());
        const auto scrollbar=*reinterpret_cast<const unsigned*>(list+1204u);const auto page=Export<float (__thiscall*)(const void*)>(module,"?getPageSize@Scrollbar@CEGUI@@QBEMXZ")(reinterpret_cast<void*>(scrollbar));
        const auto position=pointer.AbsolutePosition(list);std::ofstream geometry(output/"system-list.json");geometry<<"{\"status\":\"passed\",\"backend\":\"cegui-dll\",\"rows\":10,\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"page_size\":"<<page<<",\"row_height\":"<<page/4<<",\"box\":["<<position.x<<','<<position.y<<','<<*reinterpret_cast<const float*>(list+268u)<<','<<*reinterpret_cast<const float*>(list+272u)<<"]}";Check(bool(geometry),"original system list geometry receipt");}
    for(unsigned i=0;i<3;++i)Export<void (__thiscall*)(void*,bool)>(module,"?setVisible@Window@CEGUI@@QAEX_N@Z")(reinterpret_cast<void*>(find("SaveWindow"+std::to_string(i))),false);
    std::ofstream report(output/"sliders.json");report<<"{\"status\":\"passed\",\"backend\":\"cegui-dll\",\"sliders\":[";
    for(unsigned i=0;i<2;++i){if(i)report<<',';const auto slider=find("ScroolAudio"+std::to_string(i+1));const auto thumb=*reinterpret_cast<const unsigned*>(slider+1212u);
        const auto box=pointer.AbsolutePosition(slider);const auto width=*reinterpret_cast<const float*>(slider+268u),height=*reinterpret_cast<const float*>(slider+272u);
        report<<"{\"box\":["<<box.x<<','<<box.y<<','<<width<<','<<height<<"],\"samples\":[";
        unsigned sample{};for(const auto value:{0.f,.25f,.5f,.75f,1.f}){
            Export<void (__thiscall*)(void*,float)>(module,"?setCurrentValue@Slider@CEGUI@@QAEXM@Z")(reinterpret_cast<void*>(slider),value);
            const auto point=pointer.AbsolutePosition(thumb);if(sample++)report<<',';
            report<<"{\"value\":"<<value<<",\"thumb\":["<<point.x-box.x<<','<<point.y-box.y<<','<<*reinterpret_cast<const float*>(thumb+268u)<<','<<*reinterpret_cast<const float*>(thumb+272u)<<"]}";
        }report<<"],\"track_click_values\":[";
        unsigned clicked{};for(const float fraction:{.1f,.9f}){
            Export<void (__thiscall*)(void*,float)>(module,"?setCurrentValue@Slider@CEGUI@@QAEXM@Z")(reinterpret_cast<void*>(slider),.5f);
            const auto point=unsigned((int(box.y+height/2)<<16)|int(box.x+width*fraction));
            for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})(void)ui.ProcessMouseMessage(frame.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point);
            if(clicked++)report<<',';report<<Export<float (__thiscall*)(const void*)>(module,"?getCurrentValue@Slider@CEGUI@@QBEMXZ")(reinterpret_cast<void*>(slider));
        }report<<"]}";
    }report<<"]}";Check(bool(report),"slider oracle receipt");ui.Stop();
}
}
int main(int argc,char** argv)try{Check(argc==3,"usage: native-slider-oracle GAME_ROOT OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],std::filesystem::absolute(argv[2]));desktop.Check("slider DLL oracle");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
