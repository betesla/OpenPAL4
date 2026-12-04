#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "core/session/game_session.h"
#include "core/scene/world_map.h"
#include "ui/game/world_map_presentation.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/prompt_view.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;using namespace pal4::sdl_game;using namespace pal4::vulkan;
namespace {void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);}}
int main(int argc,char** argv)try{
    Check(argc==6,"usage: world-map-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}}quit;
    auto graphics=CreateVulkanGraphicsContext("WorldMap contract",800,600,SDL_WINDOW_HIDDEN);ChapterHost host;host.game_data=argv[1];auto reader=[&](std::string_view name){return ReadUiMember(host,name);};
    SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);auto page=pal4::rmlui::CreateControlPageView(platform.UiContext(),argv[4],reader,"WorldMap");
    WorldMapLayout layout{};std::size_t selected=99;int confirmed=-1;std::uint64_t order{};std::shared_ptr<PromptView> active;
    WorldMapPresentation presentation(page,[&](const auto& v){layout=v;},[&](auto i){selected=i;},[&](auto kind){active=pal4::rmlui::CreatePromptView(platform.UiContext(),argv[4],reader,kind,[&]{return ++order;});return active;},[](auto){return std::string("Continue?");},[&](bool yes){confirmed=yes?1:0;});
    ChapterWorldMapView state{};state.visible=true;state.marker_visible=true;state.locations[18].state=1;state.locations[18].enabled=true;state.locations[11].state=1;state.locations[11].enabled=true;state.marker=layout[18];presentation.Synchronize(state);
    Check(page->Presented()&&page->IsVisible("Btn12")&&page->IsVisible("ImgRole"),"original map controls");auto box=page->Rectangle("Btn12");presentation.PointerMove(box[0]+box[2]/2,box[1]+box[3]/2);presentation.PointerDown();presentation.PointerUp();Check(selected==11,"destination click");
    state.pending=11;state.prompt=298;presentation.Synchronize(state);Check(active&&active->Presented(),"original confirmation prompt");presentation.Key(1);Check(confirmed==0,"cancel confirmation");state.pending.reset();state.prompt.reset();presentation.Synchronize(state);
    state.prompt=246;presentation.Synchronize(state);presentation.Key(28);Check(confirmed==1,"locked location prompt");state.visible=false;state.prompt.reset();presentation.Synchronize(state);Check(!page->Presented(),"map retired");std::cout<<"WorldMap original page and prompts passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
