#pragma once
#include <string_view>
namespace pal4::sdl_game {class PlayerHost;}
namespace pal4::mods {
using WorldReady = void (*)(std::string_view lock);
// Open the real signed guest and validate the first map without creating SDL.
void CheckWorldHealth(const char* root, std::string_view lock);
int WorldView(int argc,char** argv,const sdl_game::PlayerHost&,WorldReady ready=nullptr);
}
