#include <RmlUi/Core.h>
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "ui/rmlui/views/player_settings_view.h"
#include "ui/game/ui_i18n.h"
#ifdef _WIN32
#include "../../app/sdl/vulkan_player_display_settings.h"
#endif
#include "ui/rmlui/views/viewport.h"
#include "core/session/game_session.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::sdl_game;
using namespace pal4::vulkan;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
}
int main(int argc,char** argv)try{
    Check(argc==8,"usage: player-settings-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS OUT WIDTH HEIGHT");
    const std::string out=argv[5];
    std::filesystem::create_directories(out);
    const int w=std::stoi(argv[6]),h=std::stoi(argv[7]);
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}}quit;
#ifdef _WIN32
    {
        auto* window=SDL_CreateWindow("Window bounds",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,800,600,SDL_WINDOW_HIDDEN);
        Check(window!=nullptr,SDL_GetError());
        VulkanPlayerDisplaySettings display(window,out,{[]{return true;},{}});
        auto request=display.Current();
        request.width=7680;request.height=4320;
        auto result=display.Apply(request,false);
        Check(result.success,result.message.c_str());
        SDL_Rect work{};
        Check(SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window),&work)==0,SDL_GetError());
        int x{},y{},t{},l{},b{},r{};
        SDL_GetWindowPosition(window,&x,&y);SDL_GetWindowBordersSize(window,&t,&l,&b,&r);
        Check(x-l>=work.x && y-t>=work.y && x+result.actual.width+r<=work.x+work.w &&
            y+result.actual.height+b<=work.y+work.h,"window outside work area");
        std::cout<<"oversized window fitted: "<<result.actual.width<<"x"<<result.actual.height
                 <<" within "<<work.w<<"x"<<work.h<<"\n";
        SDL_DestroyWindow(window);
    }
#endif
    auto graphics=CreateVulkanGraphicsContext("Player settings",w,h,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];
    auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],out+"/runtime.log",reader);
    auto& context=platform.UiContext();
    context.SetDimensions({w,h});
    if(std::filesystem::exists(std::filesystem::path(argv[4])/"fonts/pal4-simhei.ttf")){
        const auto font=[](const char* family){
            return Rml::GetFontEngineInterface()->GetFontFaceHandle(family,Rml::Style::FontStyle::Normal,
                Rml::Style::FontWeight::Normal,16);
        };
        const auto system=font("pal4-system");
        Check(system && system==font("pal4-simhei"),"HD system text did not select SimHei");
    }
    auto render=[&](auto& modal,std::string key,float dt=0.f){
        auto& frame=platform.Frames();
        frame.Bind();frame.BeginFrame();
        platform.UiFrames().Draw([&]{modal.Draw(dt);});
        if(!key.empty())frame.RequestCapture();
        frame.Present();
        if(key.empty())return;
        int width{},height{};
        auto pixels=frame.CaptureScreenshot(width,height);
        Check(width==w && height==h && pixels.size()==std::size_t(w)*h*4,"capture size mismatch");
        for(std::size_t p=3;p<pixels.size();p+=4)pixels[p]=255;
        auto* surface=SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(),w,h,32,w*4,SDL_PIXELFORMAT_RGBA32);
        Check(surface!=nullptr,"missing capture surface");
        const int result=SDL_SaveBMP(surface,(out+"/"+key+".bmp").c_str());
        SDL_FreeSurface(surface);Check(result==0,"capture failed");
    };
    using namespace pal4::rmlui;
    using Key=PlayerSettingsKey;
    const std::vector<PlayerSettingOption> opts{
        {"GraphicsQuality","Display","画质档",{"完整远景","流畅远景"},0},
        {"FrameRateLimit","Display","帧率上限",{"不限制","60 FPS"},1},
        {"Anisotropy","Display","各向异性过滤",{"关闭","16×"},1},
        {"RenderDistance","Display","渲染距离",{"1×","4×"},0},
        {"MusicVolume","Audio","音乐音量",{"45%","46%"},0},
        {"SoundVolume","Audio","音效音量",{"60%","61%"},0},
        {"VoiceEnabled","Audio","剧情配音",{"关闭","开启"},1},
        {"Sequence","Game","行动条显示",{"全部"},0,false},
        {"AutoSave","Game","自动存档",{"询问"},0,false},
        {"ClipDistance","Game","场景视距",{"远","近"},0},
        {"Tutorial","Game","游戏引导",{"开启"},0,false},
        {"FieldBattleMusicResume","Game","增强功能：野外遇怪后续播场景音乐",{"开启","关闭"},1},
        {"ForceVirtualPad","Controller","强制开启虚拟按键",{"关闭","开启"},0},
        {"ControllerEnabled","Controller","现代手柄操作",{"未支持调整"},0,false},
        {"LeftDeadzone","Controller","左摇杆死区",{"未支持调整"},0,false},
        {"RightDeadzone","Controller","右摇杆死区",{"未支持调整"},0,false},
        {"InvertCameraX","Controller","反转镜头水平轴",{"未支持调整"},0,false},
        {"InvertCameraY","Controller","反转镜头垂直轴",{"未支持调整"},0,false},
        {"ControllerBackend","Controller","连接方式",{"未检测到手柄"},0,false}};
    const PlayerDisplaySettings current{1600,900,PlayerWindowMode::windowed,true,"1"};
    int language=-1;
    auto view=CreatePlayerSettingsView(context,argv[4],DisplaySettingsOwnership::app,[&](int index){
        language=index;
        i18n::SetActiveLocale(static_cast<i18n::Locale>(index));
        auto translated=opts;
        translated[11].label=i18n::Tr("settings.row.field_music_resume");
        return translated;
    });
    view->Configure({{"1","1  ·  1920 × 1080"},{"2","2  ·  2560 × 1440"}},opts);
    view->Show(current,{{1600,900},{1920,1080}});
    auto find=[&](const std::string& name)->Rml::Element&{
        context.Update();
        for(int i=0;i<context.GetNumDocuments();++i)
            if(auto* e=context.GetDocument(i)->QuerySelector("[data-name='"+name+"']"))return *e;
        throw std::runtime_error("missing control "+name);
    };
    auto click=[&](const std::string& name){
        auto& e=find(name);
        const auto centre=e.GetAbsoluteOffset(Rml::BoxArea::Border)+e.GetBox().GetSize(Rml::BoxArea::Border)*.5f;
        const auto point=UiViewport(w,h).ToSource(centre.x,centre.y);
        view->PointerMove(point[0],point[1]);view->PointerDown();view->PointerUp();
    };
    auto capture=[&](const std::string& name){
        view->PointerMove(0,0);
        render(*view,"");render(*view,name);
        auto& panel=find("SettingsRoot");
        const auto sz=panel.GetBox().GetSize(Rml::BoxArea::Border);
        const auto pos=panel.GetAbsoluteOffset(Rml::BoxArea::Border);
        Check(std::abs(2*pos.x+sz.x-w)<3&&std::abs(2*pos.y+sz.y-h)<3,"modal not centred");
        Check(pos.x>=0 && pos.y>=0,"panel offscreen");
        auto& rows=find("SettingsRows");
        if(name=="display")Check(rows.GetScrollHeight()<=rows.GetClientHeight()+2,"clipped desktop rows");
    };
    capture("display");
    click("NextResolution");click("PreviousVSync");click("TabAudio");
    click("NextMusicVolume");Check(view->Options()[4].value==1,"audio pointer");
    click("LanguageMenu");capture("language-list");click("LanguagePick2");
    Check(language==2 && view->Options()[4].value==1 && !view->TakeApplyRequest(),"language changed unrelated settings");
    click("LanguageMenu");click("LanguagePick0");Check(language==0,"language return");
    capture("audio");click("TabGame");click("NextSequence");
    Check(view->Options()[7].value==0,"disabled option changed");
    capture("game");
    if(find("SettingsRoot").IsClassSet("hd-settings")){
        auto& panel=find("SettingsRoot");
        const auto left=panel.GetAbsoluteOffset(Rml::BoxArea::Border).x;
        const auto width=panel.GetBox().GetSize(Rml::BoxArea::Border).x;
        auto& prev=find("PreviousFieldBattleMusicResume");
        auto& next=find("NextFieldBattleMusicResume");
        const auto start=prev.GetAbsoluteOffset(Rml::BoxArea::Border).x;
        const auto end=next.GetAbsoluteOffset(Rml::BoxArea::Border).x+next.GetBox().GetSize(Rml::BoxArea::Border).x;
        Check(start>left+width*.57f && end<=left+width*.95f,"game settings controls overlap labels or leave panel");
        click("NextClipDistance");Check(view->Options()[9].value==1,"game settings right arrow");
        click("PreviousClipDistance");Check(view->Options()[9].value==0,"game settings left arrow");
        for(int index:{1,2,3,4,0}){
            click("LanguageMenu");click("LanguagePick"+std::to_string(index));
            Check(language==index,"settings language not selected");
            capture("game-"+std::to_string(index));
            auto& arrow=find("PreviousFieldBattleMusicResume");
            const auto x=arrow.GetAbsoluteOffset(Rml::BoxArea::Border).x;
            // The 266dp Latin picker starts exactly at the panel midpoint.
            const float expected=(index==2 || index==4)?320.f:374.f;
            Check(std::abs(x-left-width*expected/640.f)<2.f,"translated setting controls left their column");
        }
    }
    view->Key(Key::tab_next);capture("controller");
    Check(!view->TakeApplyRequest(),"applied before confirmation");click("ApplySettings");
    Check(view->TakeApplyRequest()==PlayerDisplaySettings{1920,1080,PlayerWindowMode::windowed,false,"1"},"display draft lost");
    view->SetApplyResult(false,"设置应用失败");click("ApplySettings");
    Check(view->TakeApplyRequest().has_value(),"retry failed");view->SetApplyResult(true,"");
    click("CloseSettings");Check(view->TakeClose()&&!view->Visible(),"return");
    view=CreatePlayerSettingsView(context,argv[4],DisplaySettingsOwnership::system);
    view->Configure({},opts);view->Show(current,{});capture("platform");
    view->Key(Key::close);Check(view->TakeClose(),"back");
    std::cout<<"Settings tabs, alignment, input, retry and platform ownership passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
