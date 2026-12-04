#include "../../app/sdl/game_config_runtime.h"
#include <SDL.h>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original game root containing config.cfg");
        const std::filesystem::path root(argv[1]);pal4::BinaryXmlConfig expected;
        if(!expected.Load(root/"config.cfg"))throw std::runtime_error("original config.cfg unavailable");
        std::ostringstream log;pal4::sdl_game::ChapterGameConfigRuntime runtime(root,log);
        pal4::GameConfigWords config{};pal4::GameRenderState game(1u);
        if(!pal4::GameConfigInitializer(config,game).Initialize(1u,runtime))throw std::runtime_error("game config initialization failed");
        const auto verify=[&](const char* key,std::uint32_t actual,std::uint32_t fallback){
            const auto* attribute=expected.Root().FindAttribute(key);
            if(actual!=(attribute?attribute->ToInt(fallback):fallback))throw std::runtime_error(std::string("game config mismatch: ")+key);
        };
        verify("width",config[0],800u);verify("height",config[1],600u);
        verify("fullscreen",game.Read(8),0u);verify("widescreen",game.Read(12),0u);verify("sync",game.Read(0x54c),1u);
        if(game.Read(0x554u)!=0 || game.Read(0x584u)!=0 || !(SDL_WasInit(SDL_INIT_TIMER)&SDL_INIT_TIMER) || log.str().empty())
            throw std::runtime_error("game config startup state mismatch");
        std::cout<<"original config.cfg SDL initializer passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
