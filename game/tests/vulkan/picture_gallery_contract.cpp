#include "../../render/vulkan/sdl_player_platform.h"
#include "../../app/sdl/graphics_context.h"
#include "../../ui/rmlui/rmlui_picture_gallery.h"
#include "core/session/game_session.h"
#include "core/resources/original_database.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;using namespace pal4::sdl_game;using namespace pal4::vulkan;
namespace {void Check(bool b,const char* s){if(!b)throw std::runtime_error(s);}}
int main(int argc,char** argv)try{
 Check(argc==6,"usage: picture-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS LOG");SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());struct Quit{~Quit(){SDL_Quit();}} quit;
 auto graphics=CreateVulkanGraphicsContext("Picture contract",800,600,SDL_WINDOW_HIDDEN);ChapterHost h;h.game_data=argv[1];auto reader=[&](std::string_view name){return ReadUiMember(h,name);};SdlPlayerPlatform platform(graphics->Window(),argv[2],argv[3],argv[4],argv[5],reader);auto db=ReadOriginalDatabasePackage(h.game_data);
 RmlPictureGallery gallery(platform.UiContext(),argv[4],reader,db);gallery.Open();Check(gallery.Visible()&&!gallery.Inspect().viewing,"preview open");gallery.Key(205);Check(gallery.Inspect().selected==1,"preview right");gallery.Key(28);Check(gallery.Inspect().viewing&&gallery.Inspect().full_index==1,"open second image");gallery.Key(203);gallery.Key(28);Check(gallery.Inspect().full_index==0,"previous image");gallery.Key(205);gallery.Key(28);Check(gallery.Inspect().full_index==1,"next image");gallery.Key(1);Check(!gallery.Inspect().viewing&&gallery.Inspect().selected==1,"return preview");gallery.Key(1);Check(!gallery.Visible(),"return menu");gallery.Open();gallery.Close();Check(!gallery.Visible(),"reopen/close");
 std::cout<<"original PreviewInfo picture gallery navigation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
