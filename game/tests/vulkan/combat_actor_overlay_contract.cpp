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
#include "ui/rmlui/views/prepared_sprite.h"
#include "ui/game/ui_text_image_animation.h"
#include "ui/game/ui_text_image_overlay.h"
#include <RmlUi/Core.h>
#include <bit>
#include <cmath>
#include <filesystem>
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
    Check(argc==6||argc==7,"usage: combat-actor-overlay-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG [NUMBERS_BMP]");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=sdl_game::CreateVulkanGraphicsContext("Combat overlay contract",960,720,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;
    chapter.game_data=argv[1];
    auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);
    bool readBitmap=false;
    auto overlayReader=[&](std::string_view member){
        if(member.starts_with("fonts/")&&member.ends_with(".png"))readBitmap=true;
        return reader(member);
    };
    auto view=rmlui::CreateDrawOverlayView(platform.UiContext(),argv[4],overlayReader,
        [&](const auto& submit){platform.UiFrames().Draw(submit);});
    ObjectMemory memory;
    auto overlay=sdl_game::CreateRmlCombatActorOverlay(memory,view);
    auto& runtime=overlay->Overlay();
    auto& activities=overlay->Activities();
    const auto text=memory.Allocate(128);
    const auto image=memory.Allocate(128);
    (void)UiTextImageAnimation::Construct(text,0,runtime);
    (void)UiTextImageAnimation::Construct(image,0,runtime);
    (void)UiTextImageOverlay::SetTextAndFont(text,"-112","MonsterHpDec",std::bit_cast<std::uint32_t>(1.f),runtime);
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
    // Exercise both signs and every digit in the same overlay path as the
    // animated number. An HD deployment must not resample a stock PNG.
    const auto* source=dynamic_cast<rmlui::PreparedSpriteSource*>(Rml::GetSystemInterface());
    constexpr auto probe="skins/hd-MonsterHpDec-0.tga";
    const bool hd=(source&&!source->ResolveSprite(probe).texture.empty())||
                  std::filesystem::is_regular_file(std::filesystem::path(argv[4])/probe);
    auto& frames=platform.Frames();
    frames.Bind();frames.BeginFrame();
    platform.UiFrames().Draw([&]{
        float y=70.f;
        for(std::string_view font:{"MonsterHpDec","RoleHpDec","HpInc","MpInc"}){
            view->Text(font,font.ends_with("Inc")?"+0123456789":"-0123456789",
                       {50.f,y,750.f,y+100.f},{0,0,800,600},1.f,2.f);
            y+=120.f;
        }
        view->Render();view->Clear();
    });
    if(argc==7)frames.RequestCapture();
    frames.Present();
    Check(!hd||!readBitmap,"HD floating numbers loaded a stock bitmap");
    if(argc==7){
        int w{},h{};
        auto rgba=frames.CaptureScreenshot(w,h);
        auto* surface=SDL_CreateRGBSurfaceWithFormatFrom(rgba.data(),w,h,32,4*w,SDL_PIXELFORMAT_RGBA32);
        Check(surface!=nullptr,"Combat number capture surface");
        const auto result=SDL_SaveBMP(surface,argv[6]);
        SDL_FreeSurface(surface);
        Check(result==0,"Combat number capture write");
    }
    activities.DeleteAnimation(image);
    activities.DeleteAnimation(text);
    Check(memory.AllocationCount()==0,"Combat overlay retained original activity allocations");
    std::cout<<"Original Combat activity text/image Vulkan readback and retirement passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
