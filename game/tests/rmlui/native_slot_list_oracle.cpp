#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_load_window.h"
#include "core/saves/native_save_window.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/saves/native_dialog_settings_file_writer.h"
#include "core/scripting/native_event_handler_array.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <array>
#include <cstring>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::filesystem::path& output,bool save){
    std::filesystem::create_directories(output);pal4::test::NativeFrameSession frame;
    Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden original Load oracle frame");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} filesystem;Check(filesystem.ready,"original Load oracle filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&
        ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&
        ui.LoadImageset(root,"gamedata\\ui\\imagesets\\gy_0.imageset")&&ui.LoadOriginalMainLayout(),"original Load oracle resources");
    pal4::NativeGameDatabase database;Check(database.Load(root),"original Load oracle GameDB");
    pal4::NativeDialogSettingsSnapshot settings;pal4::NativeDialogSettingsFileWriter writer(output,settings);
    pal4::NativeLoadWindow* load{};pal4::NativeSaveWindow* saver{};
    pal4::NativeEventHandlerArray active([&](auto,auto slot){return save?saver->Callback(slot):load->Callback(slot);},[&](auto,auto slot,auto event){return save?saver->Predicate(slot,event):load->Predicate(slot,event);});
    ui.BindActiveHandlers(active);std::array<unsigned,0x224/4> manager{};const auto module=GetModuleHandleA("CEGUIBase.dll");
    const auto capture=[&](const auto& controls,const char* name){
        const auto list=reinterpret_cast<void*>(controls.Read(0x54));Check(list,"original list");
        std::array<float,4> area{};pal4::detail::Export<void* (__thiscall*)(const void*,void*)>(GetModuleHandleA("OIRAMLOOK.dll"),
            "?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(list,area.data());
        unsigned scrollbar{};std::memcpy(&scrollbar,reinterpret_cast<const char*>(list)+1204,4);
        const auto page_size=pal4::detail::Export<float (__thiscall*)(const void*)>(module,"?getPageSize@Scrollbar@CEGUI@@QBEMXZ")(reinterpret_cast<void*>(scrollbar));
        Check(frame.Begin()&&ui.Render(),"original Load oracle draws");const auto pixels=frame.ReadPixels();
        std::ofstream image(output/name,std::ios::binary);image.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));Check(bool(image),"original Load oracle capture");
        std::ofstream report(output/"geometry.json");report<<"{\"status\":\"passed\",\"backend\":\"cegui-dll\",\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"page_size\":"<<page_size<<"}";Check(bool(report),"original Load geometry receipt");
    };
    if(save){
        pal4::NativeCommonDialogLayout prompt(module,ui,root);pal4::NativeSaveWindowServices services;
        services.current_state=[]{return std::pair{0x1234u,2u};};services.capture_raster=[]{};services.event=[](auto,auto,auto){};
        services.sound=[](auto,auto){};services.save_settings=[]{throw std::logic_error("oracle must not write settings");};services.save_slot=[](auto){throw std::logic_error("oracle must not save");};
        pal4::NativeSaveWindow window(ui,root,root,database,settings.State(),active,prompt,reinterpret_cast<unsigned>(manager.data()),std::move(services));saver=&window;
        window.SetVisible(true);Check(ui.HideMainLayout(),"oracle hides main");capture(window.State(),"save.rgba");window.SetVisible(false);window.Close();
    }else{
        pal4::NativeLoadWindow window(ui,root,database,settings.State(),writer,active,reinterpret_cast<unsigned>(manager.data()),
            [&]{return std::make_shared<pal4::NativeCommonDialogLayout>(module,ui,root);},[](auto,auto){},
            [](auto){throw std::logic_error("oracle must not restore");},[]{throw std::logic_error("oracle sends no input");});load=&window;
        Check(!ui.HasUiPresentation()&&ui.ShowOriginalLoadLayout(root),"actual original Load controls");window.SetVisible(true);Check(ui.HideMainLayout(),"oracle hides main");
        Check(ui.LoadRowCount()==10,"original Load row count");capture(ui.LoadControls(),"load.rgba");window.SetVisible(false);
    }
    Check(active.Size()==0,"original Load oracle activity leak");active.ReleaseStorage();ui.UnbindActiveHandlers();ui.Stop();
}
}
int main(int argc,char** argv)try{Check(argc==3||(argc==4&&std::string_view(argv[3])=="--save"),"usage: native-slot-list-oracle GAME_ROOT OUTPUT [--save]");pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],std::filesystem::absolute(argv[2]),argc==4);desktop.Check("original Load oracle");std::cout<<"PASS original CEGUI Load geometry and cleanup\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
