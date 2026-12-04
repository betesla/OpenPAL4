#include "../../render/vulkan/sdl_player_platform.h"
#include "../../render/vulkan/rmlui_combat_actor_visuals.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../app/sdl/graphics_context.h"
#include "../../ui/rmlui/rmlui_combat_actor_overlay.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include "core/session/game_session.h"
#include "ui/game/draw_overlay_view.h"
#include "core/objects/object_memory.h"
#include "core/effects/render_backend.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/game/ui_text_image_animation.h"
#include "ui/game/ui_text_image_overlay.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
using namespace pal4::vulkan;
namespace {
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
}
int main(int argc,char** argv) try {
    Check(argc==6,"usage: combat-actor-overlay-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=sdl_game::CreateVulkanGraphicsContext("Combat overlay contract",960,720,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;
    chapter.game_data=argv[1];
    auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);
    auto view=rmlui::CreateDrawOverlayView(platform.UiContext(),argv[4],reader,
        [&](const auto& submit){platform.UiFrames().Draw(submit);});
    ObjectMemory memory;
    auto overlay=sdl_game::CreateRmlCombatActorOverlay(memory,view);
    auto& runtime=overlay->Overlay();
    auto& activities=overlay->Activities();
    const auto text=memory.Allocate(128);
    const auto image=memory.Allocate(128);
    (void)UiTextImageAnimation::Construct(text,0,runtime);
    (void)UiTextImageAnimation::Construct(image,0,runtime);
    (void)UiTextImageOverlay::SetTextAndFont(text,"123","MonsterHpDec",std::bit_cast<std::uint32_t>(1.f),runtime);
    UiTextImageOverlay::SetImage(image,"zhangdouxiaotouxiang0","101",std::bit_cast<std::uint32_t>(1.f),runtime);
    (void)UiTextImageOverlay::SetPosition(text,std::bit_cast<std::uint32_t>(220.f),std::bit_cast<std::uint32_t>(100.f),runtime);
    (void)UiTextImageOverlay::SetPosition(image,std::bit_cast<std::uint32_t>(510.f),std::bit_cast<std::uint32_t>(100.f),runtime);
    auto frame=[&](bool show){
        platform.Frames().Bind();platform.Frames().BeginFrame();
        const auto viewport=ActiveViewport(platform.Backend().device());
        const auto ui=CombatActorRmlCoordinates(platform,{viewport.extent.width*.25f,viewport.extent.height*-.25f});
        Check(std::abs(ui[0]-viewport.extent.width*.25f)<.001f && std::abs(ui[1]+viewport.extent.height*.25f)<.001f,"Combat projection did not map to Rml surface pixels");
        const auto missing=std::numeric_limits<float>::max();
        Check(CombatActorRmlCoordinates(platform,{missing,missing})==std::array{missing,missing},
              "Combat projection did not preserve the clipped point");
        if(show)platform.UiFrames().Draw([&]{
            overlay->Render([&]{activities.CallAnimationEvent(text,0);activities.CallAnimationEvent(image,0);});
        });
        const auto pixels=platform.Frames().CaptureRgba();
        platform.Frames().Present();
        return pixels;
    };
    const auto clear=frame(false),drawn=frame(true);
    Check(clear.size()==800u*600u*4u && drawn.size()==clear.size(),"Combat overlay logical capture extent");
    const auto changed=[&](unsigned left,unsigned right){
        unsigned pixels=0;
        for(unsigned y=50;y<151;++y)for(unsigned x=left;x<right;++x){
            const auto i=(std::size_t(y)*800u+x)*4u;
            if(clear[i]!=drawn[i] || clear[i+1]!=drawn[i+1] || clear[i+2]!=drawn[i+2])++pixels;
        }
        return pixels;
    };
    const auto stats=view->Snapshot();
    // Overlay positions are physical pixels; CaptureRgba resamples the
    // 960x720 surface into the fixed 800x600 save-thumbnail canvas.
    const auto captureX=[&](float x){return static_cast<unsigned>(x*800.f/960.f);};
    const auto textPixels=changed(captureX(150.f),captureX(290.f));
    const auto imagePixels=changed(captureX(440.f),captureX(580.f));
    if(textPixels<=8 || imagePixels<=8)
        throw std::runtime_error("Combat overlay pixels: text="+std::to_string(textPixels)+
                                 " image="+std::to_string(imagePixels));
    Check(stats.rendered_fonts.at("MonsterHpDec")==1 && stats.renders==1 &&
          stats.image_submissions==1 && view->Pending()==0 && !overlay->RequiresDeviceResume(),
          "Combat overlay did not submit and clear the original activity batch");
    bool cancelled=false;
    try{overlay->Render([&]{activities.CallAnimationEvent(text,0);throw std::runtime_error("cancel batch");});}
    catch(const std::runtime_error& error){cancelled=std::string_view(error.what())=="cancel batch";}
    Check(cancelled && view->Pending()==0 && view->Snapshot().renders==1,"Combat overlay submitted a partial failed batch");
    activities.DeleteAnimation(image);
    activities.DeleteAnimation(text);
    Check(memory.AllocationCount()==0,"Combat overlay retained original activity allocations");
    std::cout<<"Original Combat activity text/image Vulkan readback and retirement passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
