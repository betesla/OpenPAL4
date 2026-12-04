#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/original_combat_data.h"
#include <bit>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Lifecycle final:ICombatModelLifecycle {
    bool inactive{},fail_deactivation{};unsigned disabled{},deactivated{};
    bool CombatInactive() const override{return inactive;}
    void InitializeFrame(Actor&,ActorPlayback&) override{}
    void DisableCamera(Actor& actor,ActorPlayback&) override{Check(!actor.mesh.vertices.empty(),"missing real model");++disabled;}
    void Deactivate(Actor& actor,ActorPlayback&,std::uint32_t parent) override{
        Check(!actor.mesh.vertices.empty() && parent,"invalid deactivation");
        if(fail_deactivation)throw std::runtime_error("controlled deactivation failure");
        ++deactivated;
    }
};
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path path(argv[1]);auto source=std::make_shared<ArenaSource>(path);
        const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(path));
        CombatMonsterModel monster(data,2500,2),deferred(data,2501,6);
        CombatActorRegistry registry;const auto actor=registry.Register(monster),other=registry.Register(deferred);
        Lifecycle lifecycle;CombatModelPool pool(source,lifecycle);
        CombatModelBinding first(registry,actor,pool);first.Refresh();
        bool held=false;try{registry.Unregister(actor);}catch(const std::logic_error&){held=true;}
        Check(held,"attached model did not retain actor");
        auto view=first.View();const Actor* loaded=&view.actor;
        Check(view.parent==actor && view.position==std::array<float,3>{161.f,0.f,-91.f},"model parent or formation mismatch");
        Check(!view.actor.mesh.vertices.empty() && !view.actor.mesh.textures.empty(),"original model resource missing");
        std::vector<Vertex> vertices;view.playback.Sample(vertices);Check(!vertices.empty(),"bound playback empty");
        first.Refresh();Check(&first.View().actor==loaded && lifecycle.deactivated==1 && lifecycle.disabled==2,"pool did not reuse real model");
        first.SetPosition({0,std::bit_cast<float>(0x7f7fffffu),0});
        Check(first.ParentIdentity()==actor && std::bit_cast<std::uint32_t>(first.View().position[1])==0x7f7fffffu,"leave descriptor changed");
        lifecycle.fail_deactivation=true;bool rejected=false;
        try{first.Detach();}catch(const std::runtime_error&){rejected=true;}
        Check(rejected && first.Attached() && &first.View().actor==loaded && pool.CachedCount()==0,"failed detach lost the live child");
        lifecycle.fail_deactivation=false;
        first.Detach();Check(pool.CachedCount()==1 && lifecycle.deactivated==2,"model return mismatch");
        CombatModelBinding second(registry,other,pool);second.Refresh();
        const auto value=second.View();
        for(const auto word:value.position)Check(std::bit_cast<std::uint32_t>(word)==0xffffffffu,"deferred descriptor bits changed");
        second.Detach();lifecycle.inactive=true;first.Refresh();Check(!first.Attached(),"inactive Combat acquired model");
        pool.Clear();registry.Unregister(actor);registry.Unregister(other);
        std::cout<<"original Combat model binding passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
