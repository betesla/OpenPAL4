#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "ui/game/story_choice_presentation.h"
#include "ui/rmlui/views/control_page_view.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <iostream>
using namespace pal4::portable;using namespace pal4::sdl_game;using namespace pal4::vulkan;
namespace {
void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);}

void CheckSprite(Rml::Context& context,unsigned index,std::string_view expected){
    context.Update();
    const auto selector="[data-name=\"SelectDialogBtn_"+std::to_string(index)+"\"]";
    for(int i=0;i<context.GetNumDocuments();++i){
        auto* button=context.GetDocument(i)->QuerySelector(selector);
        if(!button)continue;
        for(auto state:{"normal","hover","pressed","selected","disabled"}){
            auto* sprite=button->QuerySelector(std::string(".")+state);
            Check(sprite && sprite->IsVisible()==(state==expected),"incorrect story choice sprite state");
        }
        return;
    }
    throw std::runtime_error("story choice clone missing");
}

void CheckRows(ControlPageView& page,Rml::Context& context,unsigned count){
    bool adaptive=false;
    for(int i=0;i<context.GetNumDocuments();++i){
        auto* doc=context.GetDocument(i);
        if(doc->QuerySelector("#canvas.viewport-canvas [data-name=\"Panelhead\"]"))adaptive=true;
    }
    // Resize a live choice. Both the copied rows and the footer must keep
    // touching even at a fractional scale or with large portrait margins.
    for(const auto size:{Rml::Vector2i{800,600},Rml::Vector2i{1128,635},Rml::Vector2i{1600,900},
                         Rml::Vector2i{1890,810},Rml::Vector2i{576,768}}){
        context.SetDimensions(size);
        const auto scale=std::min(size.x/800.f,size.y/600.f);
        const float y=size.y*.5f-120.f*scale;
        const auto closeEnough=[](float a,float b){return std::abs(a-b)<1.1f;};
        const auto head=page.PhysicalRectangle("Panelhead");
        const float x=head[0];
        if(adaptive)Check(closeEnough(x+head[2]*.5f,size.x*.5f),"choice frame not horizontally centered");
        else Check(closeEnough(x,size.x*.5f-120.f*scale),"stock choice left anchor");
        Check(closeEnough(head[1],y)&&closeEnough(head[2],278*scale)&&closeEnough(head[3],65*scale),
              "choice header anchor or scale");
        float edge=head[1]+head[3];
        for(unsigned i=0;i<count;++i){
            const auto suffix=std::to_string(i),name="SelectDialogBtn_"+suffix;
            const auto row=page.PhysicalRectangle("SelectDialogPanel_"+suffix);
            const auto button=page.PhysicalRectangle(name);
            Check(closeEnough(row[0],x)&&closeEnough(row[1],edge)&&closeEnough(row[2],head[2])&&closeEnough(row[3],24*scale),
                  "choice row seam or dimensions");
            Check(closeEnough(button[0],x+39*scale)&&closeEnough(button[1],row[1])&&
                  closeEnough(button[2],200*scale)&&closeEnough(button[3],row[3]),"choice button inset");
            const auto r=page.Rectangle(name);
            Check(page.HitControl(r[0]+r[2]*.5f,r[1]+r[3]*.5f)==name,"choice pointer after resize");
            edge=row[1]+row[3];
        }
        const auto foot=page.PhysicalRectangle("Panelfoot");
        Check(closeEnough(foot[0],x)&&closeEnough(foot[1],edge)&&closeEnough(foot[2],head[2])&&closeEnough(foot[3],24*scale),
              "choice footer seam or dimensions");
    }
    context.SetDimensions({800,600});
}
}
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
     state.id=4;state.question="请选择";state.options={"青鸾峰","石沉溪洞","太平村","紫云架","寿阳城","八公山"};
     presentation.Synchronize(state);CheckRows(*page,platform.UiContext(),6);
     Check(page->IsSelected("SelectDialogBtn_0"),"first row keyboard focus");
     CheckSprite(platform.UiContext(),0,"selected");
     box=page->Rectangle("SelectDialogBtn_5");
     page->PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);
     CheckSprite(platform.UiContext(),0,"normal");CheckSprite(platform.UiContext(),5,"hover");
     page->Key(208);Check(page->IsSelected("SelectDialogBtn_0"),"keyboard wraps from hovered row");
     page->Key(200);page->Key(28);Check(chosenId==4&&chosen==5,"keyboard wraps up");
     state.id=5;state.options.resize(2);presentation.Synchronize(state);CheckRows(*page,platform.UiContext(),2);
     Check(!page->IsVisible("SelectDialogBtn_2")&&!page->IsVisible("SelectDialogPanel_5"),"stale option clones");
     box=page->Rectangle("SelectDialogBtn_1");page->PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);
     page->PointerDown();CheckSprite(platform.UiContext(),1,"pressed");
     page->PointerCancel();page->PointerUp();CheckSprite(platform.UiContext(),1,"normal");
     Check(page->Presented()&&chosenId==4,"cancelled press accepted");
     page->Key(28);Check(chosenId==5&&chosen==1,"Enter after hover");
     state.visible=false;presentation.Synchronize(state);Check(!page->Presented(),"closed state");}
    std::cout<<"original SelectDialog dynamic rows keyboard pointer and cancellation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
