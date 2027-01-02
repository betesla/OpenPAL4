#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "core/scene/world_map.h"
#include "ui/game/world_map_presentation.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/prompt_view.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;using namespace pal4::sdl_game;using namespace pal4::vulkan;
namespace {
void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);}

void CheckFocus(Rml::Context& context,ControlPageView& page,unsigned expected){
    page.Update(0);
    unsigned hits{};
    for(int i=0;i<context.GetNumDocuments();++i){
        auto* doc=context.GetDocument(i);
        for(auto name:{"Btn14","Btn15"}){
            auto* button=doc->QuerySelector(std::string("[data-name=\"")+name+"\"]");
            if(!button)continue;
            const bool focus="Btn"+std::to_string(expected)==name;
            Check(button->QuerySelector(".normal")->IsVisible(true)==!focus&&
                  button->QuerySelector(".hover")->IsVisible(true)==focus&&
                  !button->QuerySelector(".pressed")->IsVisible(true),
                  "WorldMap stale or missing mouse/keyboard highlight");
            ++hits;
        }
    }
    Check(hits==2,"WorldMap test destinations missing");
}

void CheckMap(Rml::Context& context,ControlPageView& page,WorldMapPresentation& presentation,
              const WorldMapLayout& layout,std::size_t& selected){
    ChapterWorldMapView state{};
    state.visible=state.marker_visible=true;
    state.marker=layout[13];
    for(unsigned i:{13u,14u}){state.locations[i].state=1;state.locations[i].enabled=true;}
    presentation.Synchronize(state);
    Rml::Element* canvas=nullptr;
    for(int i=0;i<context.GetNumDocuments()&&!canvas;++i)
        canvas=context.GetDocument(i)->QuerySelector("#canvas.viewport-canvas");
    auto* art=canvas?canvas->QuerySelector("[data-name=\"Window3\"]"):nullptr;
    Check(!canvas||art,"WorldMap backdrop missing");
    const auto near=[](float a,float b){return std::abs(a-b)<1.1f;};
    for(auto size:{Rml::Vector2i{1600,900},Rml::Vector2i{1890,810},
                   Rml::Vector2i{576,768},Rml::Vector2i{1440,900},
                   Rml::Vector2i{1129,635},Rml::Vector2i{800,600}}){
        context.SetDimensions(size);
        page.Update(0);
        const auto scale=std::min(size.x/800.f,size.y/600.f);
        if(art){
            const auto bg=page.PhysicalRectangle("Window3");
            const auto area=page.PhysicalRectangle("ditu");
            Check(near(area[0]+area[2]/2,size.x*.5f)&&near(area[1]+area[3]/2,size.y*.5f)&&
                  near(area[2],800*scale)&&near(area[3],600*scale),"WorldMap interactive area");
            if(art->IsClassSet("world-map-art")){
                const auto pos=canvas->GetAbsoluteOffset(),extent=canvas->GetBox().GetSize();
                Check(near(pos.x,0)&&near(pos.y,0)&&near(extent.x,float(size.x))&&near(extent.y,float(size.y))&&
                      canvas->GetComputedValues().background_color()==Rml::Colourb(0,0,0,255),
                      "WorldMap margins must be opaque black across the viewport");
                Check(art->IsVisible(true)&&near(bg[0],area[0])&&near(bg[1],area[1])&&
                      near(bg[2],area[2])&&near(bg[3],area[3]),"WorldMap art detached from interactive area");
            }else{
                // P31 fills the viewport with the background alone.
                Check(near(bg[0],0)&&near(bg[1],0)&&near(bg[2],float(size.x))&&near(bg[3],float(size.y)),
                      "WorldMap P31 backdrop does not cover viewport");
            }
        }
        const auto marker=page.PhysicalRectangle("ImgRole"),origin=page.PhysicalRectangle("Btn14");
        Check(near(marker[0],origin[0])&&near(marker[1],origin[1])&&near(marker[2],64*scale)&&
              near(marker[3],64*scale),"WorldMap marker detached from destination");
        for(unsigned i:{14u,13u}){
            const auto rect=page.Rectangle("Btn"+std::to_string(i+1));
            // A click outside the centered landmarks must not hide them.
            selected=99;
            const auto side=i==14?-1.f:1.f;
            if(size.y>600*scale+1)
                presentation.PointerMove(400,300+side*(size.y*.5f-3)/scale);
            else
                presentation.PointerMove(400+side*(size.x*.5f-3)/scale,300);
            presentation.PointerDown();presentation.PointerUp();
            Check(selected==99,"WorldMap margin selected a destination");
            presentation.PointerMove(rect[0]+rect[2]*.5f,rect[1]+rect[3]*.5f);
            presentation.PointerDown();presentation.PointerUp();
            Check(selected==i,"WorldMap destination unavailable after margin click");
        }
    }
    // The cursor is on Btn14. The next available stop is Btn15.
    selected=99;
    presentation.PointerDown();presentation.Key(205);presentation.PointerUp();
    Check(selected==99,"WorldMap accepted a held mouse press after switching to keyboard");
    CheckFocus(context,page,15);
    presentation.Key(28);
    Check(selected==14,"WorldMap Enter selected the wrong destination");
    presentation.Key(203);CheckFocus(context,page,14);
    presentation.PointerMove(0,0);CheckFocus(context,page,0);
    const auto target=page.Rectangle("Btn15");
    presentation.PointerMove(target[0]+target[2]/2,target[1]+target[3]/2);
    CheckFocus(context,page,15);
    presentation.Key(205);CheckFocus(context,page,14);
    if(!canvas)return;
    for(auto direction:{"flya","flyb","flyc","flyd"}){
        state.sequence=direction;
        presentation.Synchronize(state);
        for(unsigned frame:{0u,1u}){
            page.Update(frame?.41f:0.f);
            Rml::ElementList images;
            canvas->QuerySelectorAll(images,".flight-art");
            unsigned visible{};
            for(auto* image:images)if(image->IsVisible(true)){
                ++visible;
                Check(image->IsClassSet(std::string("flight-")+direction)&&
                      image->GetParentNode()->GetAttribute<Rml::String>("data-sequence-frame","")==std::to_string(frame),
                      "WorldMap wrong flight direction or frame");
            }
            Check(visible==1,"WorldMap missing or duplicate party sprite");
        }
    }
}
}
int main(int argc,char** argv)try{
    Check(argc==6,"usage: world-map-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    auto graphics=CreateVulkanGraphicsContext("WorldMap contract",800,600,SDL_WINDOW_HIDDEN);ChapterHost host;host.game_data=argv[1];auto reader=[&](std::string_view name){return ReadUiMember(host,name);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);auto page=pal4::rmlui::CreateControlPageView(platform.UiContext(),argv[4],reader,"WorldMap");
    WorldMapLayout layout{};std::size_t selected=99;int confirmed=-1;std::uint64_t order{};std::shared_ptr<PromptView> active;
    WorldMapPresentation presentation(page,[&](const auto& v){layout=v;},[&](auto i){selected=i;},[&](auto kind){active=pal4::rmlui::CreatePromptView(platform.UiContext(),argv[4],reader,kind,[&]{return ++order;});return active;},[](auto){return std::string("Continue?");},[&](bool yes){confirmed=yes?1:0;});
    CheckMap(platform.UiContext(),*page,presentation,layout,selected);
    ChapterWorldMapView state{};state.visible=true;state.marker_visible=true;state.locations[18].state=1;state.locations[18].enabled=true;state.locations[11].state=1;state.locations[11].enabled=true;state.marker=layout[18];presentation.Synchronize(state);
    page->Update(0);
    Check(page->Presented()&&page->IsVisible("Btn12")&&page->IsVisible("ImgRole"),"original map controls");auto box=page->Rectangle("Btn12");presentation.PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);presentation.PointerDown();presentation.PointerUp();Check(selected==11,"destination click");
    state.pending=11;state.prompt=298;presentation.Synchronize(state);Check(active&&active->Presented(),"original confirmation prompt");presentation.Key(1);Check(confirmed==0,"cancel confirmation");state.pending.reset();state.prompt.reset();presentation.Synchronize(state);
    state.prompt=246;presentation.Synchronize(state);presentation.Key(28);Check(confirmed==1,"locked location prompt");state.visible=false;state.prompt.reset();presentation.Synchronize(state);Check(!page->Presented(),"map retired");std::cout<<"WorldMap original page and prompts passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
