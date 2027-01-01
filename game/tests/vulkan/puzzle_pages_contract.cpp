#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "../../app/sdl/vulkan_huarong_modal.h"
#include "../../app/sdl/vulkan_jigsaw_modal.h"
#include "core/base/game_text_format.h"
#include "core/session/game_session.h"
#include "core/resources/gameplay_database.h"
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
    Check(argc==8,"usage: puzzle-pages-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS OUT WIDTH HEIGHT");
    const std::string out=argv[5];
    std::filesystem::create_directories(out);
    const int w=std::stoi(argv[6]),h=std::stoi(argv[7]);
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}}quit;
    auto graphics=CreateVulkanGraphicsContext("Puzzle controls",w,h,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];
    auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],out+"/runtime.log",reader);
    auto& context=platform.UiContext();
    context.SetDimensions({w,h});
    const auto strings=ReadGameplayDatabasePackage(chapter.game_data).game_strings;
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
    const float scale=std::min(w/800.f,h/600.f);
    auto button=[&](Uint32 type,int x,int y){
        SDL_Event e{};e.type=type;e.button.button=SDL_BUTTON_LEFT;
        e.button.x=int(w*.5f+(x-400)*scale);
        e.button.y=int(h*.5f+(y-300)*scale);
        return e;
    };
    VulkanSlidingPuzzle puzzle;
    VulkanHuarongModal slide(context,argv[4],reader,puzzle,[&](unsigned id){return strings.at(id);});
    for(int level=0;level<6;level++){
        Check(puzzle.Invoke({{1,1},{300,0,{level}}}).suspend,"sliding board did not open");
        render(slide,"");render(slide,"slide-"+std::to_string(level));
        if(level==0){
            slide.Input(button(SDL_MOUSEBUTTONDOWN,298,79),graphics->Window(),std::cout);
            Check(puzzle.selected()==1,"slide tile selection");
            render(slide,"slide-pressed");
            slide.Input(button(SDL_MOUSEBUTTONUP,298,79),graphics->Window(),std::cout);
            slide.Input(button(SDL_MOUSEBUTTONDOWN,499,215),graphics->Window(),std::cout);
            slide.Input(button(SDL_MOUSEBUTTONUP,499,147),graphics->Window(),std::cout);
            Check(puzzle.remaining()==59,"tile drag failed to consume one step");
            render(slide,"slide-moved");
        }
        for(auto type:{SDL_MOUSEBUTTONDOWN,SDL_MOUSEBUTTONUP})
            slide.Input(button(type,581,541),graphics->Window(),std::cout);
        Check(puzzle.TakeCompletion()==ScriptToken{1,1},"sliding board close target missed");
        slide.SyncClosed();
    }
    JigsawPuzzle puzzle2;
    VulkanJigsawModal jigsaw(context,argv[4],reader,puzzle2,[&](int count){
        return pal4::FormatGameTextInteger(strings.at(0xf5u),count);
    });
    auto select=[&](int x,int y){
        for(auto type:{SDL_MOUSEBUTTONDOWN,SDL_MOUSEBUTTONUP})
            jigsaw.Input(button(type,196+x,95+y),graphics->Window());
    };
    for(int level=0;level<12;level++){
        Check(puzzle2.Invoke({{2,1},{301,0,{level}}}).suspend,"jigsaw did not open");
        render(jigsaw,"");render(jigsaw,"jigsaw-"+std::to_string(level));
        if(level==0){
            select(50,50);jigsaw.Key(205);select(150,350);jigsaw.Key(205);select(350,250);jigsaw.Key(203);
            Check(puzzle2.phase()==JigsawPuzzle::Phase::won,"jigsaw solve failed");
            render(jigsaw,"won",.5f);puzzle2.Advance(4.1f);
        }else{
            for(auto type:{SDL_MOUSEBUTTONDOWN,SDL_MOUSEBUTTONUP})
                jigsaw.Input(button(type,609,526),graphics->Window());
        }
        Check(puzzle2.TakeCompletion()==ScriptToken{2,1},"jigsaw close or completion failed");jigsaw.Sync();
    }
    puzzle2.Invoke({{3,1},{301,0,{0}}});render(jigsaw,"");
    select(50,50);jigsaw.Key(205);jigsaw.Key(203);jigsaw.Key(205);
    Check(puzzle2.phase()==JigsawPuzzle::Phase::exhausted,"jigsaw step exhaustion failed");
    render(jigsaw,"lost",.5f);puzzle2.Advance(4.1f);
    Check(puzzle2.TakeCompletion()==ScriptToken{3,1},"jigsaw completion timer failed");
    std::cout<<"Puzzle boards, pointer input, result seals and timers passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
