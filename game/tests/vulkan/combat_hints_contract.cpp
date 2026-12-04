#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "../../ui/rmlui/rmlui_combat_hints.h"
#include "../../ui/session/ui_frame_manager.h"
#include "ui/rmlui/views/control_page_view.h"
#include "core/session/game_session.h"
#include "core/scripting/timed_callback_owner.h"
#include "core/objects/object_memory.h"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
using namespace pal4::sdl_game;
using namespace pal4::vulkan;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Input final:ChapterUiInputServices {
    void CaptureScreenshot()override{throw std::logic_error("unexpected screenshot");}
    bool IsTimerFrameVisible(std::uint32_t)override{return false;}
    void DispatchTimerEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected event");}
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t)override{return 0;}
    std::uint32_t CreateDocument()override{throw std::logic_error("unexpected document");}
    std::uint32_t FindAttribute(std::uint32_t,std::string_view)override{throw std::logic_error("unexpected attribute");}
    void SetAttributeInt(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void AddAttributeInt(std::uint32_t,std::string_view,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void ChangeGameState(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected state");}
    void DestroyDocument(std::uint32_t)override{throw std::logic_error("unexpected document");}
    std::uint32_t CurrentModeObject()override{return 0;}
    std::uint32_t QueryMode(std::uint32_t)override{return 0;}
    std::uint32_t BinkPlayer()override{return 0;}
    bool BinkIsPlaying(std::uint32_t)override{return false;}
    void CloseVideo(std::uint32_t)override{throw std::logic_error("unexpected movie");}
};
}
int main(int argc,char** argv)try{
    Check(argc==6,"usage: combat-hints-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=CreateVulkanGraphicsContext("Combat hint contract",800,600,SDL_WINDOW_HIDDEN);
    ChapterHost chapter;chapter.game_data=argv[1];auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);
    Input input;ChapterUiFrameManager frames(input);const auto baseline=frames.Memory().AllocationCount();
    RmlCombatHints hints(frames,[&](unsigned i){return pal4::rmlui::CreateControlPageView(platform.UiContext(),argv[4],reader,i==1?"Combathint2Window":"CombathintWindow");});
    const auto normal=hints.Ensure(1),skill=hints.Ensure(2);Check(normal!=skill && hints.Ensure(1)==normal,"hint identities");
    hints.Show(normal,U"普通提示",.5f,.3f,.2f,0);hints.Show(skill,U"技能",.5f,.4f,.4f,1);
    Check(hints.View(0)->Presented() && hints.View(1)->Presented(),"ordinary hints not shown");
    Check(hints.View(0)->Snapshot().controls.at("EditMessage").text.value_or("")=="普通提示","ordinary hint text");
    platform.Frames().Bind();platform.Frames().BeginFrame();platform.UiFrames().Draw([&]{hints.View(0)->Draw(0);});platform.Frames().Present();
    frames.Advance(.21f);Check(!hints.View(0)->Presented() && hints.View(1)->Presented(),"independent hint expiry");
    hints.Show(skill,U"技能刷新",.5f,.4f,.4f,1);frames.Advance(.25f);Check(hints.View(1)->Presented(),"hint reschedule expired early");
    frames.Advance(.16f);Check(!hints.View(1)->Presented(),"hint reschedule did not expire");
    hints.Show(normal,U"层级关闭",.5f,.3f,1.f,1);hints.Show(skill,U"新提示",.5f,.4f,.1f,0);
    Check(!hints.View(0)->Presented() && hints.View(1)->Presented(),"new hint did not apply original z-order cleanup");
    frames.Advance(.11f);
    std::array<std::uint32_t,4> levels{};
    for(unsigned i=0;i<4;++i){levels[i]=hints.AcquireLevelUp(i,"CombatEndingLevelUpHint"+std::to_string(i));hints.SetFlag(levels[i],0);hints.ShowLevelUp(levels[i],"升级",.2f+.15f*i,.4f,.5f);}
    for(unsigned i=0;i<4;++i){Check(hints.View(i+2)->Presented(),"level-up hint missing");hints.View(i+2)->OrderChanged();Check(hints.View(i+2)->Presented(),"flag zero failed to preserve level-up hint");}
    frames.Advance(.51f);for(unsigned i=0;i<4;++i){Check(!hints.View(i+2)->Presented(),"level-up hint failed to expire");hints.ReleaseLevelUp(levels[i]);}
    hints.Show(normal,U"关闭",.5f,.5f,1.f,1);hints.View(0)->OrderChanged();Check(!hints.View(0)->Presented(),"z-order close flag ignored");
    hints.Close();Check(frames.Timer().CallbackCount()==0,"hint callbacks retained after close");
    frames.Advance(.001f);Check(frames.Timer().EventCount()==0 && frames.Memory().AllocationCount()==baseline,"hint owners or timers leaked");
    std::cout<<"Rml Combat original hint layouts, timers and GPU presentation passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
