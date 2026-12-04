#include "core/scene/arena_source.h"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace pal4::portable;
int main(int argc,char** argv)try{
    if(argc==5 && std::string_view(argv[1])=="--scene"){
        ArenaSource source(argv[2]);const auto fog=source.ReadOriginalFogConfig(argv[3],argv[4]);
        std::cout<<"world="<<argv[3]<<" scene="<<argv[4]<<" fog_present="<<bool(fog);
        if(fog)std::cout<<" active="<<unsigned(fog->active)<<" enabled="<<unsigned(fog->enabled)<<" color="<<fog->word4<<" mode="<<fog->word8<<" start="<<fog->float12<<" end="<<fog->float16<<" density="<<fog->float20;
        std::cout<<'\n';return 0;
    }
    if(argc<3)throw std::invalid_argument("usage: combat-render-resource-audit GAME_DATA AREA... | --scene GAME_DATA WORLD SCENE");
    ArenaSource source(argv[1]);
    for(int i=2;i<argc;++i){const std::string area=argv[i];const auto world=source.ReadOriginalWorld("CombatWorld",area);
        std::size_t light{};for(const auto& draw:world.draws)light+=draw.lightmap>=0;
        const auto fog=source.ReadOriginalFogConfig("CombatWorld",area);
        std::cout<<"area="<<area<<" bsp_draws="<<world.draws.size()<<" lightmapped="<<light
                 <<" fog_present="<<bool(fog);
        if(fog)std::cout<<" fog_active="<<unsigned(fog->active)<<" fog_enabled="<<unsigned(fog->enabled);
        std::cout<<'\n';
        const auto path="gamedata\\PALWorld\\CombatWorld\\"+area+"\\";
        for(const auto* kind:{"trans","clip","clipNA","water","sky"}){
            const auto member=area+"_"+kind+".dff";const auto bytes=source.ReadObjectMember(path,member);
            std::cout<<"area="<<area<<" kind="<<kind<<" present="<<bool(bytes);
            if(bytes){const auto environment=source.ReadOriginalEnvironment("CombatWorld",area,kind);
                std::size_t maps{};for(const auto& draw:environment.draws)maps+=draw.lightmap>=0;
                std::cout<<" draws="<<environment.draws.size()<<" lightmapped="<<maps;}
            std::cout<<'\n';
        }
    }
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
