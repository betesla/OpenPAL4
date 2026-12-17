#include "../../ports/windows_vulkan/launcher.h"
#include <stdexcept>
int main(){
    if(pal4::sdl_game::BypassWindowsLauncher(1))throw std::runtime_error("normal launch bypassed");
    if(!pal4::sdl_game::BypassWindowsLauncher(2))throw std::runtime_error("command launch opened UI");
}
