#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/vulkan_system_background.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "core/effects/render_backend.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;using namespace pal4::vulkan;
namespace {void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv)try{
    Check(argc==6,"usage: system-background-test GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    auto graphics=pal4::sdl_game::CreateVulkanGraphicsContext("System BJ contract",320,240,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);
    VulkanSystemBackground background(chapter,platform.Backend());auto& device=platform.Backend().device();auto& host=platform.NativeHost();
    GpuTestReadback capture(host);capture.Allocate();std::string error;
    const auto draw=[&](bool world){if(world)background.PrepareFrame();if(!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);if(world)background.Draw(0);
        if(!device.endFrame(error))throw std::runtime_error(error);capture.Record();if(!device.present(error))throw std::runtime_error(error);host.WaitIdle();return capture.ReadRgb();};
    const auto clear=draw(false),scene=draw(true);Check(scene!=clear,"original BJ world produced no pixels");
    Check(draw(true)==scene,"unchanged BJ world is not deterministic");
    std::cout<<"original BJ world Vulkan readback passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
