#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "ui/game/story_choice_presentation.h"
#include "ui/rmlui/views/control_page_view.h"
#include <stdexcept>
#include <iostream>
using namespace pal4::portable;using namespace pal4::sdl_game;using namespace pal4::vulkan;
namespace {void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);}}
int main(int argc,char** argv)try{
    {StoryChoice choices; ScriptCall message{306,0,{std::string("Notice"),0.5f,0.5f}};
     const ScriptToken token{9,3}; Check(choices.Invoke({token,message}).suspend,"common message must suspend");
     const auto id=choices.View().id; Check(choices.View().mode==StoryChoiceMode::common_message && !choices.TakeCompletion(),"common message wait");
     Check(!choices.Choose(id,2) && !choices.Choose(id+1,1),"common message rejects invalid confirmation");
     Check(choices.Choose(id,1) && choices.TakeCompletion()==token,"common message confirm resumes matching token");
     ScriptCall next{306,0,{std::string("Next"),0.3f,0.4f}};
     Check(choices.Invoke({token,next}).suspend && choices.View().id!=id && choices.View().question=="Next","consecutive common message identity and text");
     Check(choices.Choose(choices.View().id,1) && choices.TakeCompletion()==token,"second common message completes");
     ScriptCall select{317,0,{std::string("Question"),0.5f,0.5f}};
     Check(choices.Invoke({token,select}).suspend && choices.Choose(choices.View().id,2),"common selection still accepts no");
     Check(choices.TakeCompletion()==token && choices.View().common_result==2,"common selection result preserved");}
    Check(argc==6,"usage: story-choice-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
    auto graphics=CreateVulkanGraphicsContext("Story choice contract",800,600,SDL_WINDOW_HIDDEN);ChapterHost chapter;chapter.game_data=argv[1];
    auto reader=[&](std::string_view member){return ReadUiMember(chapter,member);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);
    auto page=pal4::rmlui::CreateControlPageView(platform.UiContext(),argv[4],reader,"SelectDialog");
    std::uint64_t chosenId{},cancelId{};int chosen=-1;
    {StoryChoicePresentation presentation(page,reader,[&](auto id,auto index){chosenId=id;chosen=index;return true;},[&](auto id){cancelId=id;return true;});
     StoryChoiceView state{1,true,"Question",{"First","Second","Third"},-7,-1};presentation.Synchronize(state);
     Check(page->Presented(),"choice not presented");auto snap=page->Snapshot();Check(snap.controls.at("EditQuestion").text=="Question","question text");
     for(unsigned i=0;i<3;++i){const auto n="SelectDialogBtn_"+std::to_string(i);Check(snap.controls.at(n).text==state.options[i],"answer text");auto box=page->Rectangle(n);Check(box[2]>0&&box[3]>0,"answer bounds");}
     page->Key(208);page->Key(28);Check(chosenId==1&&chosen==1&&!page->Presented(),"keyboard selection");
     state.id=2;state.options={"Again"};presentation.Synchronize(state);page->Key(1);Check(cancelId==2&&!page->Presented(),"escape cancellation");
     state.id=3;state.options={"One","Two","Three"};presentation.Synchronize(state);auto box=page->Rectangle("SelectDialogBtn_2");page->PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);page->PointerDown();page->PointerUp();Check(chosenId==3&&chosen==2,"pointer third answer");
     state.visible=false;presentation.Synchronize(state);Check(!page->Presented(),"closed state");}
    std::cout<<"original SelectDialog dynamic rows keyboard pointer and cancellation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
