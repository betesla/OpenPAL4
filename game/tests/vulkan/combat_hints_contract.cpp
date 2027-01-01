#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "../../ui/rmlui/rmlui_combat_hints.h"
#include "../../ui/session/ui_frame_manager.h"
#include "ui/rmlui/views/control_page_view.h"
#include "core/session/game_session.h"
#include "core/scripting/timed_callback_owner.h"
#include "core/objects/object_memory.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <RmlUi/Core/Context.h>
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
    // Keep both timers running while resizing. The two banners follow different
    // vertical anchors on tall displays, even when no new event is dispatched.
    hints.Show(skill,U"搜囊探宝",.5f,.15f,2.f,0);
    hints.Show(normal,U"获得止血草 × 1",.5f,.15f,2.f,0);
    bool adaptive=false;
    for(auto size:{Rml::Vector2i{1600,900},{1890,810},{1024,768},{576,768},{800,600}}){
        platform.UiContext().SetDimensions(size);
        const float scale=std::min(size.x/800.f,size.y/600.f);
        const float extra=(size.y-600*scale)*.5f;
        for(unsigned i=0;i<2;++i){
            auto view=hints.View(i);
            view->Update(0);
            const auto root=i?"StaticPanel":"ImgFrame";
            const auto rect=view->PhysicalRectangle(root);
            if(extra>1.f){
                const bool viewport=view->ParentSize(root)[1]>601.f;
                if(!i)adaptive=viewport;
                else Check(adaptive==viewport,"skill and ordinary hints must share the same viewport");
            }
            const float cy=90*scale+(i && adaptive ? .5f : 1.f)*extra;
            Check(std::abs(rect[0]+rect[2]*.5f-size.x*.5f)<1.5f &&
                  std::abs(rect[1]+rect[3]*.5f-cy)<1.5f,"combat hint anchor after resize");
            if(i)Check(std::abs(rect[2]-132*scale)<1.5f && std::abs(rect[3]-44*scale)<1.5f,
                       "skill banner aspect ratio changed");
        }
    }
    const auto wide=hints.View(0)->PhysicalRectangle("ImgFrame");
    hints.Cleanup(normal);
    if(adaptive){
        // Only the pale yellow glyphs inside the teal plate have red > blue.
        // Measure the visible ink, not just the bounds of the StaticText box.
        auto& frame=platform.Frames();
        frame.Bind();frame.BeginFrame();
        platform.UiFrames().Draw([&]{hints.View(1)->Draw(0);});
        frame.RequestCapture();frame.Present();
        int width{},height{};
        const auto pixels=frame.CaptureScreenshot(width,height);
        Check(width==800 && height==600 && pixels.size()==800*600*4,"combat hint capture size");
        int top=height,bottom=-1;
        for(int y=76;y<104;++y)for(int x=350;x<450;++x){
            const auto* p=pixels.data()+4*(y*width+x);
            if(p[0]>160 && p[0]>p[2]){
                top=std::min(top,y);bottom=std::max(bottom,y);
            }
        }
        Check(bottom>top && std::abs(top+bottom+1-180)<=2,"skill name not centred on the plate");
    }
    hints.Show(normal,U"升级",.5f,.15f,2.f,0);
    const auto narrow=hints.View(0)->PhysicalRectangle("ImgFrame");
    Check(narrow[2]<wide[2] && std::abs(narrow[0]+narrow[2]*.5f-400.f)<1.f,
          "ordinary hint did not recentre on shorter text");
    frames.Advance(2.1f);
    std::array<std::uint32_t,4> levels{};
    platform.UiContext().SetDimensions({1280,600});
    for(unsigned i=0;i<4;++i){
        levels[i]=hints.AcquireLevelUp(i,"CombatEndingLevelUpHint"+std::to_string(i));
        hints.SetFlag(levels[i],0);
        const float centre=79.f+178.f*(i+.5f);
        hints.ShowLevelUp(levels[i],"升级",centre/800.f,172.f/600.f,.5f);
        const auto view=hints.View(i+2);
        const auto bounds=view->PhysicalRectangle("ImgFrame");
        const float offset=(1280.f-view->ParentSize("ImgFrame")[0])*.5f;
        Check(std::abs(bounds[0]+bounds[2]*.5f-centre-offset)<1.f,"level-up hint not aligned to card");
    }
    platform.UiContext().SetDimensions({800,600});
    for(unsigned i=0;i<4;++i){Check(hints.View(i+2)->Presented(),"level-up hint missing");hints.View(i+2)->OrderChanged();Check(hints.View(i+2)->Presented(),"flag zero failed to preserve level-up hint");}
    frames.Advance(.51f);for(unsigned i=0;i<4;++i){Check(!hints.View(i+2)->Presented(),"level-up hint failed to expire");hints.ReleaseLevelUp(levels[i]);}
    hints.Show(normal,U"关闭",.5f,.5f,1.f,1);hints.View(0)->OrderChanged();Check(!hints.View(0)->Presented(),"z-order close flag ignored");
    hints.Close();Check(frames.Timer().CallbackCount()==0,"hint callbacks retained after close");
    frames.Advance(.001f);Check(frames.Timer().EventCount()==0 && frames.Memory().AllocationCount()==baseline,"hint owners or timers leaked");
    std::cout<<"Rml Combat original hint layouts, timers and GPU presentation passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
