#include "ui/rmlui/host/win32_ui.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/resources/native_game_database.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/saves/native_dialog_settings_file_writer.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_tutorial_runtime.h"
#include "core/scripting/native_script_hint_display.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/session/native_game_timer_queue.h"
#include "ui/game/native_help_window.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/scripting/native_event_handler_array.h"
#include "core/base/game_text_conversion.h"
#include "ui/game/text_window_view.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "native_smoke_pointer.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Run(const std::filesystem::path& root,const std::string& assets,const std::filesystem::path& output,int width,int height) {
    std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(width,height)&&!IsWindowVisible(frame.window),"hidden text-window frame");
    RECT client{0,0,width,height};Check(AdjustWindowRect(&client,WS_OVERLAPPEDWINDOW,FALSE)!=FALSE &&
        SetWindowPos(frame.window,nullptr,0,0,client.right-client.left,client.bottom-client.top,
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER)!=FALSE && !IsWindowVisible(frame.window),"hidden original-size pointer target");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} filesystem;
    Check(filesystem.ready,"text-window filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,width,height),"native text-window session");
    Check(ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset") && ui.InitializeWidgetRendering(root) &&
          ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") && ui.LoadOriginalMainLayout(),"native text-window prerequisites");
    ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets,
        (output/"rmlui.log").string(),[](int){throw std::logic_error("text-window input leaked to menu");},
        [&](std::string_view member){return ui.ReadUiResource(member);}));
    auto& view=*ui.UiPresentation();
    pal4::NativeGameTimerQueue timers([&](auto owner,auto method){
        Check(owner==ui.HintFrameAddress() && method==0x4abe30u,"original hint timer owner/method");ui.CloseOriginalHint();
    });(void)timers.Construct();ui.BindHintTimers(&timers);
    pal4::NativeGameDatabase database;Check(database.Load(root),"original tutorial GameDB");
    // Dynamic rich images never appear in the static layout sprite inventory.
    // Record their actual database consumers before claiming UI text coverage.
    std::ofstream inline_images(output/"inline-image-consumers.tsv");
    inline_images<<"table\trecord\tfield\tmarkup\n";
    for(const auto& [name,table]:database.Tables())for(const auto& row:table.rows){
        const auto* id=row.empty()?nullptr:std::get_if<std::uint32_t>(&row.front());
        for(std::size_t field=0;field<row.size();++field)if(const auto* text=std::get_if<std::string>(&row[field])){
            std::size_t start{};
            while((start=text->find("<image",start))!=std::string::npos){
                const auto end=text->find('>',start);Check(end!=std::string::npos,"unterminated source inline image");
                inline_images<<name<<'\t'<<(id?std::to_string(*id):"unknown")<<'\t'<<table.fields.at(field).name
                    <<'\t'<<text->substr(start,end-start+1)<<'\n';start=end+1;
            }
        }
    }
    inline_images.close();Check(bool(inline_images),"inline image consumer inventory");
    pal4::NativeDialogSettingsSnapshot settings;settings.State().SetWord(8,1);
    pal4::NativeDialogSettingsFileWriter writer(output,settings);
    std::array<std::uint32_t,0x180/4> game{};
    pal4::NativeAngelScriptEngine engine;
    constexpr char source[]=R"(void Main(){giShowTutorial(10);global_mvar=1;giShowTutorial(10);global_mvar=2;}
        void Hint(){giShowHint("<colour red=255 green=64 blue=0 alpha=255>hint</colour><br/>second",0.5,0.15);}
        void EmptyHint(){giShowHint("",0.5,0.15);})";
    Check(engine.Raw()->AddScriptSection("text-window","contract",source,sizeof(source)-1)>=0 && engine.Raw()->Build("text-window")>=0,"compile actual tutorial/hint SDK script");
    pal4::NativeScriptFrameRunner runner(engine);
    pal4::NativeScriptTutorialRuntime tutorial(runner.Context(),{
        [&](auto key){ui.ShowTutorial(database,settings.State(),writer,reinterpret_cast<std::uint32_t>(game.data()),key);},
        [&]{return ui.TutorialFrameAddress();},[&](auto owner){Check(owner==ui.TutorialFrameAddress(),"tutorial wait owner");return ui.TutorialVisible();}});
    pal4::NativeScriptHintDisplay hint(ui);
    pal4::NativeGameScriptServices services{};services.tutorial=&tutorial;services.hint_display=&hint;
    pal4::NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);runner.Queue("text-window","Main");
    const auto initial=runner.Tick(0,&tutorial);
    if(initial==pal4::NativeScriptFrameStatus::failed)throw std::runtime_error("tutorial SDK: "+runner.Error());
    Check(initial==pal4::NativeScriptFrameStatus::suspended && tutorial.BlocksScript() && ui.TutorialVisible() && engine.GlobalStoryVariable()==0,"actual tutorial SDK suspension");
    Check((game[0x164/4]&(1u<<10))!=0 && std::filesystem::exists(output/"pal4.set"),"original tutorial seen flag and private settings save");
    const auto key=[&](unsigned value){
        (void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,value,0);
        (void)ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,value,0);
    };
    const auto pointer=[&](unsigned message,int x,int y){Check(ui.ProcessMouseMessage(frame.window,message,0,pal4::rmlui::test::SmokeSourcePoint(frame.window,float(x),float(y))),"tutorial pointer input");};
    const auto click=[&](int x,int y){pointer(WM_MOUSEMOVE,x,y);pointer(WM_LBUTTONDOWN,x,y);pointer(WM_LBUTTONUP,x,y);};
    const auto draw=[&](const char* name){
        Check(frame.Begin()&&ui.Render(),"render native text windows");const auto pixels=frame.ReadPixels();
        Check(pixels.size()==std::size_t(width)*height*4,"text-window readback");std::ofstream file(output/name,std::ios::binary);
        RECT actual_client{};Check(GetClientRect(frame.window,&actual_client)!=FALSE,"text-window client extent");
        std::ofstream(output/(std::string(name)+".json"))<<"{\"width\":"<<width<<",\"height\":"<<height
            <<",\"client_width\":"<<actual_client.right<<",\"client_height\":"<<actual_client.bottom<<"}";
        file.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));Check(bool(file),"text-window capture");return pixels;
    };
    const auto metrics=view.TutorialSnapshot();Check(metrics.visible && metrics.lines.size()==17 && metrics.maximum>0,"original tutorial 10 rich layout");
    pal4::portable::DialogAssets original_assets([&](std::string_view member){return ui.ReadUiResource(member);});
    const auto original_layout=pal4::portable::PrepareTutorialLayout(original_assets);
    const auto top=draw("tutorial-top.rgba");
    for(const int y:{0,height-1})for(const int x:{0,width-1}){
        const auto pixel=(std::size_t(y)*width+x)*4;
        Check(top[pixel+2]>top[pixel],"tutorial blue backdrop did not reach a viewport corner");
    }
    key(VK_DOWN);Check(view.TutorialSnapshot().scroll==10,"original tutorial Down ten-pixel scroll");
    key(VK_UP);Check(view.TutorialSnapshot().scroll==0,"original tutorial Up scroll");
    Check(ui.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-12000),0),"tutorial wheel down");
    Check(view.TutorialSnapshot().scroll==metrics.maximum,"tutorial bottom scroll");const auto bottom=draw("tutorial-bottom.rgba");Check(top!=bottom,"tutorial scroll changed no pixels");
    const pal4::rmlui::UiViewport viewport(width,height);
    const auto clip_top=viewport.ToPixels(original_layout.text_rect[0],original_layout.text_rect[1]);
    const auto clip_bottom=viewport.ToPixels(original_layout.text_rect[2],original_layout.text_rect[3]);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        if(x>=std::floor(clip_top[0]) && x<std::ceil(clip_bottom[0]) &&
           y>=std::floor(clip_top[1]) && y<std::ceil(clip_bottom[1]))continue;
        for(unsigned c=0;c<4;++c)Check(top[(std::size_t(y)*width+x)*4+c]==bottom[(std::size_t(y)*width+x)*4+c],"tutorial text escaped original viewport");}
    Check(ui.ProcessMouseMessage(frame.window,WM_MOUSEWHEEL,MAKEWPARAM(0,12000),0),"tutorial wheel up");Check(draw("tutorial-restored.rgba")==top,"tutorial top pixels did not restore");
    click(680,440);Check(std::abs(view.TutorialSnapshot().scroll-metrics.viewport_height/10)<.01f,"original tutorial scrollbar page/10");
    view.ScrollTutorial(100000);pointer(WM_MOUSEMOVE,680,420);pointer(WM_LBUTTONDOWN,680,420);pointer(WM_MOUSEMOVE,680,174);pointer(WM_LBUTTONUP,680,174);
    Check(view.TutorialSnapshot().scroll==0,"tutorial thumb drag to top");
    Check(runner.Tick(0,&tutorial)==pal4::NativeScriptFrameStatus::suspended && engine.GlobalStoryVariable()==0,"tutorial draw or scroll resumed SDK script");
    pointer(WM_LBUTTONDOWN,400,467);Check(view.ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_KILLFOCUS,0,0),"tutorial cancel focus");pointer(WM_LBUTTONUP,400,467);
    Check(ui.TutorialVisible(),"cancelled tutorial click closed modal");
    click(400,467);Check(!ui.TutorialVisible() && tutorial.BlocksScript() && engine.GlobalStoryVariable()==0,"tutorial button resumed script directly");
    Check(runner.Tick(0,&tutorial)==pal4::NativeScriptFrameStatus::suspended && engine.GlobalStoryVariable()==1 && !ui.TutorialVisible(),"seen tutorial did not remain suppressed on repeat");
    Check(runner.Tick(0,&tutorial)==pal4::NativeScriptFrameStatus::finished && engine.GlobalStoryVariable()==2 && !tutorial.BlocksScript(),"tutorial native wait did not retire exactly once");
    Check(ui.ShowOriginalTutorial(database,10),"tutorial direct reopen");key(VK_RETURN);Check(!ui.TutorialVisible(),"tutorial native Enter close");
    Check(ui.ShowOriginalTutorial(database,10),"tutorial Escape reopen");
    Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_ESCAPE,0) && ui.TutorialVisible(),"tutorial Escape down closed early");
    Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_ESCAPE,0) && !ui.TutorialVisible(),"tutorial Escape release failed");
    std::array<std::uint32_t,0x224/4> manager{};manager[0x198/4]=ui.SystemAddress();
    Check(ui.ShowMainLayout(),"underlying menu for tutorial modal release");
    for(unsigned cycle=0;cycle<2;++cycle) {
        if(!cycle)Check(view.ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONDOWN,0,0),"press menu before modal takeover");
        Check(ui.ShowOriginalTutorial(database,10),"modal tutorial cycle");
        Check(ui.ProcessFrameMessage(reinterpret_cast<std::uint32_t>(manager.data()),frame.window,WM_KEYDOWN,VK_RETURN,0) &&
              ui.ProcessFrameMessage(reinterpret_cast<std::uint32_t>(manager.data()),frame.window,WM_KEYUP,VK_RETURN,0) &&
              !ui.TutorialVisible(),"tutorial confirmation release leaked or stayed suppressed over menu");
        if(!cycle)Check(view.ProcessMessage(reinterpret_cast<std::uintptr_t>(frame.window),WM_LBUTTONUP,0,0),"cancelled underlying menu press after tutorial");
    }
    Check(ui.HideMainLayout(),"hide underlying menu");
    runner.Queue("text-window","EmptyHint");Check(runner.Tick(0)==pal4::NativeScriptFrameStatus::finished && ui.HintVisible() &&
        view.HintSnapshot().lines==std::vector<std::string>({""}),"original empty SDK hint");
    runner.Queue("text-window","Hint");const auto hint_status=runner.Tick(0);
    if(hint_status==pal4::NativeScriptFrameStatus::failed)throw std::runtime_error("hint SDK: "+runner.Error());
    Check(hint_status==pal4::NativeScriptFrameStatus::finished && ui.HintVisible(),"actual SDK hint display");
    timers.Update(std::numeric_limits<float>::min());Check(timers.EventCount()==1 && view.HintSnapshot().lines==std::vector<std::string>({"hint","second"}),"original hint timer or rich lines");
    const auto hint_pixels=draw("hint.rgba");unsigned red{};
    for(std::size_t at=0;at<hint_pixels.size();at+=4)if(hint_pixels[at]>180 && hint_pixels[at+1]<120 && hint_pixels[at+2]<100)++red;
    Check(red>10 && ui.AdvanceTime(5) && ui.HintVisible(),"hint view owns timeout or rich color missing");
    timers.Update(2.49f);Check(ui.HintVisible(),"hint timer fired early");timers.Update(.02f);Check(!ui.HintVisible(),"original hint timer did not close view");timers.Update(.001f);Check(timers.EventCount()==0,"hint event did not retire");
    Check(ui.ShowOriginalHint("first",.5f,.15f,10,0,1) && ui.ShowOriginalTutorial(database,10) && !ui.HintVisible(),"flag1 hint did not close on modal order change");
    key(VK_ESCAPE);
    Check(ui.ShowOriginalHint("persistent",.5f,.78f,10,0,0) && ui.ShowOriginalTutorial(database,10) && ui.HintVisible(),"flag0 hint closed on modal order change");
    click(400,467);Check(!ui.TutorialVisible() && ui.HintVisible(),"noninteractive hint blocked tutorial OK");
    ui.CloseOriginalHint();timers.Update(20);timers.Update(.001f);Check(!timers.EventCount(),"replacement hint events leaked");
    unsigned source_image_tutorials{};
    const auto& tutorial_table=database.Tables().at("Tutorial");
    for(const auto& row:tutorial_table.rows){
        const auto id=std::get<std::uint32_t>(row.front());
        bool has_images=false;for(const auto& field:row)if(const auto* text=std::get_if<std::string>(&field))
            has_images=has_images||text->find("<image")!=std::string::npos;
        if(!has_images)continue;
        Check(ui.ShowOriginalTutorial(database,id),"source inline-image tutorial display");
        const auto name="tutorial-source-"+std::to_string(id)+".rgba";draw(name.c_str());
        key(VK_ESCAPE);Check(!ui.TutorialVisible(),"source inline-image tutorial close");++source_image_tutorials;
    }
    Check(source_image_tutorials>0,"source inline-image tutorial inventory empty");
    std::ofstream(output/"source-image-tutorials.json")<<"{\"source_records\":"<<source_image_tutorials<<",\"all_rendered_and_closed\":true}";
    {
        // Isolated catalogue fixture: unlock source rows in this new owner,
        // never change a running game's story or the player's settings file.
        pal4::NativePalGameIVTextureStorage help_game([](unsigned){throw std::logic_error("help fixture owns no texture dictionaries");});
        (void)help_game.Construct();
        *reinterpret_cast<unsigned*>(help_game.GlobalAddress(0x90dec0u))=unsigned(std::numeric_limits<int>::max());
        Check(*reinterpret_cast<const unsigned*>(help_game.GlobalAddress(0x90dec0u))==unsigned(std::numeric_limits<int>::max()),"isolated help progress owner");
        pal4::NativeDialogSettingsSnapshot help_settings;
        for(unsigned i=0;i<8;++i)help_settings.State().SetWord(0x54u+i*4u,0);
        const auto settings_root=output/"help-settings";std::filesystem::create_directories(settings_root);
        pal4::NativeDialogSettingsFileWriter help_writer(settings_root,help_settings);
        std::unique_ptr<pal4::NativeHelpWindow> help;unsigned writes{},seeds{},visited{};
        pal4::NativeEventHandlerArray activity([&](unsigned a,unsigned slot){Check(bool(help),"help activity owner");return help->Callback(a,slot);},
            [&](unsigned a,unsigned slot,unsigned e){Check(bool(help),"help key owner");return help->Predicate(a,slot,e);});
        help=std::make_unique<pal4::NativeHelpWindow>(ui,database,help_game,help_settings.State(),activity,activity.Address()-0x134u,
            pal4::NativeHelpWindowServices{[&]{pal4::DialogManagerSettings::Save(help_settings.State(),help_writer);++writes;},
                []{return GetTickCount();},[&](unsigned seed){std::srand(seed);++seeds;}});
        const auto press=[&](unsigned scan){help->Presentation()->Update(0);std::array<unsigned,5> event{};event[4]=scan;
            Check(activity.Size()==(help->Snapshot().content?2u:1u)&&activity.DispatchKeyDown(activity.GetLast(),reinterpret_cast<unsigned>(event.data())),"help actual activity key dispatch");
            help->Presentation()->Update(0);};
        const auto& table=database.Tables().at("HelpTips");
        const auto field=[&](const char* name){for(unsigned i=0;i<table.fields.size();++i)if(table.fields[i].name==name)return i;throw std::runtime_error("help source field missing");};
        const auto id_field=field("ID"),topic_field=field("WINDOW"),text_field=field("TIPS");
        std::ofstream catalog(output/"help-catalog.json");catalog<<'[';
        for(const auto& [topic,title]:database.Properties().at("UI").entries){
            std::vector<const std::vector<pal4::NativeGameDbValue>*> expected;
            for(const auto& row:table.rows)if(std::get<unsigned>(row[topic_field])==unsigned(topic)&&std::get<unsigned>(row[id_field])<256)expected.push_back(&row);
            if(expected.empty())continue;
            help->Show(unsigned(topic));press(28);
            const auto canvas=help->Presentation()->Rectangle("Root");
            Check(std::abs(canvas[0])<.02f&&std::abs(canvas[1])<.02f&&std::abs(canvas[2]-800)<.02f&&std::abs(canvas[3]-600)<.02f,
                "help source canvas not centered in viewport");
            if(help->Snapshot().contents!=expected.size())throw std::runtime_error("help source topic row count: requested="+std::to_string(topic)+
                " selected="+std::to_string(help->Snapshot().topic)+" actual="+std::to_string(help->Snapshot().contents)+" expected="+std::to_string(expected.size()));
            for(unsigned i=0;i<expected.size();++i){
                if(i)press(208);const auto& row=*expected[i];const auto id=std::get<unsigned>(row[id_field]);
                const auto snapshot=help->Snapshot();Check(snapshot.visible&&snapshot.content&&snapshot.topic==unsigned(topic)&&snapshot.record==id,"help source record order/identity");
                const auto source_text=pal4::ConvertGameTextToUtf8(std::get<std::string>(row[text_field]));
                Check(source_text&&help->Presentation()->Snapshot().controls.at("EditInfo").text.value_or("")==*source_text,"help original rich text changed");
                const auto name="help-source-"+std::to_string(id)+".rgba";draw(name.c_str());
                Check((help_settings.State().Word(0x54u+(id/32u)*4u)&(1u<<(id%32u)))!=0,"help source seen bit missing");
                if(visited++)catalog<<',';catalog<<"{\"record\":"<<id<<",\"topic\":"<<topic<<"}";
            }
            help->SetVisible(false);Check(activity.Size()==0&&!help->Presentation()->Snapshot().document_open,"help topic retirement");
        }
        catalog<<']';catalog.close();Check(bool(catalog),"help catalogue receipt");
        Check(visited==85&&visited==table.rows.size()&&writes==visited&&seeds==1,"complete source help/read-once/cache contract");
        help.reset();Check(activity.Size()==0,"help activity remained after destruction");help_game.Destroy();
        std::ofstream(output/"help-catalog-receipt.json")<<"{\"status\":\"passed\",\"source_records\":"<<visited
            <<",\"real_controller\":true,\"real_database\":true,\"activity_keys\":true,\"private_seen_saves\":"<<writes
            <<",\"isolated_unlock_fixture\":true,\"natural_gameplay_unlocks_verified\":false,\"documents_retired\":true}";
    }
    {
        const auto module=GetModuleHandleA("CEGUIBase.dll");
        const auto manager=pal4::detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        for(const char* name:{"TutorialWindow/Root","HintWindow/ImgFrame"}){pal4::detail::NativeString text(module,name);
            Check(!pal4::detail::Export<bool (__thiscall*)(const void*,const void*)>(module,"?isWindowPresent@WindowManager@CEGUI@@QBE_NABVString@2@@Z")(manager,text.Data()),"RmlUi text window created CEGUI layout");}
    }
    std::ofstream report(output/"tutorial-layout.json");report<<"{\"width\":"<<metrics.viewport_width-37<<",\"height\":"<<metrics.viewport_height<<",\"content_height\":"<<metrics.content_height<<",\"lines\":[";
    for(std::size_t i=0;i<metrics.lines.size();++i){if(i)report<<',';report<<std::quoted(metrics.lines[i]);}report<<"]}";report.close();Check(bool(report),"tutorial layout report");
    engine.SetCallbacks(nullptr);ui.BindHintTimers(nullptr);timers.Destroy();ui.Stop();
    std::ofstream receipt(output/"receipt.json");receipt<<"{\"status\":\"passed\",\"backend\":\"rmlui-d3d9\",\"native_sdk_wait\":true,\"native_hint_timer\":true,\"native_seen_gate\":true,\"original_input\":true,\"cegui_text_windows_created\":false,\"rich_text_pixels\":"<<red<<",\"all_ui_migrated\":false}";
}
}
int main(int argc,char** argv)try {
    Check(argc==4||argc==6,"usage: native-text-window-tests GAME_ROOT UI OUTPUT [WIDTH HEIGHT]");
    const int width=argc==6?std::stoi(argv[4]):800,height=argc==6?std::stoi(argv[5]):600;
    Check(width>=320&&height>=240&&width<=7680&&height<=4320,"invalid text-window size");
    pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]),width,height);desktop.Check("native text windows");
    std::cout<<"PASS native tutorial/hint SDK waits, settings gate, input, original layout, timer and cleanup\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
