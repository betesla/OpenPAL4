#include "core/combat/combat_model_lifecycle.h"
#include "core/scene/arena_source.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        ArenaSource source{std::filesystem::path(argv[1])};
        auto actor=source.ReadOriginalActorResource("gamedata\\PALActor\\402\\","402",{},true);
        Check(actor.render_bindings && !actor.mesh.draws.empty(),"original actor mappings missing");
        auto& b=*actor.render_bindings;
        Check(b.geometry_flags.size()==b.geometry_materials.size(),"DFF geometry flags missing");
        Check(b.atomics.size()==10,"unexpected original 402 atomic count");
        for(const auto& atomic:b.atomics)
            Check(b.geometry_flags.at(atomic.geometry)==0x77u,"402 game preparation differs from actual SDK probe");
        const auto previous=b.geometry_flags;
        ApplyCombatModelMaterial(actor,0x80402010u);
        for(std::size_t i=0;i<b.geometry_flags.size();++i){
            const bool referenced=std::any_of(b.atomics.begin(),b.atomics.end(),[i](const auto& a){return a.geometry==i;});
            const auto expected=referenced && (previous[i]&8u)?previous[i]|0x40u:previous[i];
            Check(b.geometry_flags[i]==expected,"geometry flag mismatch");
        }
        for(std::size_t i=0;i<b.draws.size();++i){
            const auto mapping=b.draws[i];const auto geometry=b.atomics[mapping.atomic].geometry;
            const auto material=b.geometry_materials[geometry][mapping.material_slot];
            Check(b.materials[material]==std::array<std::uint8_t,4>{16,32,64,128},"material bytes mismatch");
            for(unsigned c=0;c<4;++c)Check(actor.mesh.draws[i].color[c]==b.materials[material][c]/255.f,"renderer draw color mismatch");
        }
        auto incomplete=actor;incomplete.render_bindings->geometry_flags.clear();
        bool rejected=false;try{ApplyCombatModelMaterial(incomplete,0xffffffffu);}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"missing geometry flags accepted");
        CombatModelCamera camera;camera.State().world=17;camera.State().active=1;
        Check(camera.Disable()==0 && camera.State().world==17 && camera.State().active==1,"zero dimensions cleaned camera");
        camera.SetDimensions(1,1);camera.State().camera=5;rejected=false;
        try{(void)camera.Disable();}catch(const std::logic_error&){rejected=true;}
        Check(rejected && camera.State().world==17 && camera.State().camera==5,"unowned camera mutation");
        camera.State().camera=0;Check(camera.Disable()==0 && !camera.State().world && !camera.State().active,"empty camera cleanup failed");
        std::cout<<"original Combat model material and empty camera passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
