#include "core/combat/combat_world_scene.h"
#include "core/combat/original_combat_data.h"
#include <tinyxml.h>
#include <algorithm>
#include <bit>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void Reject(F&& operation,const char* message){
    bool rejected=false;try{operation();}catch(const std::exception&){rejected=true;}Check(rejected,message);
}
struct Lifecycle final:ICombatModelLifecycle {
    bool CombatInactive() const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&) override{}
    void DisableCamera(Actor&,ActorPlayback&) override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t) override{}
};
struct WorldServices final:ICombatWorldModelServices {
    bool fail_activate{},fail_deactivate{};unsigned activations{},deactivations{};
    std::vector<const Actor*> borrowed;
    void Activate(const CombatBoundModelView& model,const Scene& world) override{
        Check(model.parent && !model.actor.mesh.vertices.empty() && !world.vertices.empty(),"activation requires actual resources");
        if(std::find(borrowed.begin(),borrowed.end(),&model.actor)==borrowed.end())borrowed.push_back(&model.actor);
        if(fail_activate)throw std::runtime_error("controlled activation failure");
        ++activations;
    }
    void Deactivate(const CombatBoundModelView& model,const Scene&) override{
        Check(model.parent && !model.actor.mesh.vertices.empty(),"deactivation lost actual child");
        if(fail_deactivate)throw std::runtime_error("controlled deactivation failure");
        std::erase(borrowed,&model.actor);
        ++deactivations;
    }
};
struct Stats final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override{}
    void HealthStateChanged(std::int32_t,std::int32_t) override{}
    void BecameAlive() override{}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override{}
};
struct Skills final:ICombatSkillRemovalEvents {void SkillRemoved(const CombatOwnedSkill&) override{throw std::logic_error("unexpected skill");}};
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path path(argv[1]);auto source=std::make_shared<ArenaSource>(path);
        const auto database=ReadOriginalDatabasePackage(path);const auto data=ReadOriginalCombatData(database);
        CombatActorRegistry registry;Lifecycle lifecycle;CombatModelPool pool(source,lifecycle);
        CombatRoster roster(data,registry,pool);
        ChapterCombatRuntime* active{};
        ChapterCombatRuntime requests([]{return std::optional<std::int32_t>{1};},
            [](std::string_view name){return std::string(name);},[](std::uint32_t){},
            [&](std::uint32_t,std::uint32_t handle){active->AssignRequest(handle);});active=&requests;
        TiXmlElement config("CombatParam");auto* monster=new TiXmlElement("CbMonster");
        monster->SetAttribute("MonsterId",2500);monster->SetAttribute("CombatPosition",1);config.LinkEndChild(monster);
        requests.DispatchCombat(3,config);ChapterCombatRequestConfig request_config(requests);
        roster.CreateMonsters(request_config,requests.AssignedRequest(),1);
        const auto actor=roster.MonsterActor(0);auto& model=*roster.Monsters().front();
        Stats stats;Skills skills;model.BindStats(stats);model.CleanupSkills(skills);(void)model.RebuildStats();
        pal4::NativeScriptEventRouter router;WorldServices services;
        CombatWorldScene world(source,"M01",registry,router,services);
        Check(world.World().vertices.size()==9123 && world.World().textures.size()==33,"wrong battle world resources");
        Check(router.SubscriptionCount()==4 && router.SubscriptionMatches(world.SceneJoinSubscription(),"me_join_scene",3),"world event bindings missing");
        for(const auto* event:{"re_join_scene","re_leave_scene","me_join_scene","me_leave_scene"})(void)router.Dispatch(event,0);
        (void)router.Dispatch("me_join_scene",actor);Check(world.ModelCount()==0,"null child was activated");
        Reject([&]{(void)router.Dispatch("re_join_scene",actor);},"Monster accepted as Player");
        CombatStageEntry stage(roster,router,world);
        services.fail_activate=true;Reject([&]{stage.Join(actor);},"failed activation accepted");
        Check(world.ModelCount()==1 && services.borrowed.size()==1 && model.ModelBinding().Attached() && stage.Stage().size()==1,"partial stage/scene ownership lost");
        Reject([&]{world.VisitModels([](const auto&){});},"partial activation exposed to renderer");
        (void)router.Dispatch("me_leave_stage",actor);services.fail_activate=false;stage.Join(actor);
        Check(world.ModelCount()==1 && stage.Stage().size()==1 && services.activations==1,"real stage did not publish a world member");
        Reject([&]{registry.Unregister(actor);},"active world actor was unregistered");
        const Actor* resource=&model.Model();unsigned visits{};
        world.VisitModels([&](const CombatBoundModelView& view){
            ++visits;Check(&view.actor==resource && &view.playback==&model.Playback(),"renderer borrowed a duplicate model");
            std::vector<Vertex> vertices;view.playback.Sample(vertices);Check(!vertices.empty(),"actual model render sampling failed");
            Reject([&]{model.ModelBinding().Detach();},"render-time detach accepted");
            Reject([&]{model.ModelBinding().Refresh();},"render-time refresh accepted");
            Reject([&]{model.ModelBinding().SetPosition({1,2,3});},"render-time direct position write accepted");
            Check(model.ModelBinding().View().position==view.position,"render view position diverged");
            Reject([&]{world.Close();},"render-time close accepted");
            Reject([&]{(void)router.Dispatch("me_leave_scene",actor);},"render-time event accepted");
        });Check(visits==1 && world.ModelCount()==1 && model.ModelBinding().Attached(),"render guards lost membership");
        (void)router.Dispatch("me_leave_scene",actor);
        const auto hidden=model.ModelBinding().View();
        Check(hidden.position[0]==0 && std::bit_cast<std::uint32_t>(hidden.position[1])==0x7f7fffffu && hidden.position[2]==0,"leave position bits changed");
        Check(world.ModelCount()==1 && pool.CachedCount()==0 && &hidden.actor==resource,"leave incorrectly returned model to pool");
        (void)router.Dispatch("me_leave_stage",actor);stage.Join(actor);
        Check(world.ModelCount()==1 && model.ModelBinding().View().position==std::array<float,3>{41,0,-148},"refresh/rejoin failed to restore formation");
        services.fail_deactivate=true;Reject([&]{model.ModelBinding().Detach();},"deactivation failure swallowed");
        Check(world.ModelCount()==1 && model.ModelBinding().Attached() && pool.CachedCount()==0,"failed deactivation lost child");
        services.fail_deactivate=false;model.ModelBinding().Detach();
        Check(world.ModelCount()==0 && services.borrowed.empty() && pool.CachedCount()==1,"cache return retained world ownership");
        (void)router.Dispatch("me_leave_stage",actor);stage.Join(actor);
        services.fail_deactivate=true;Reject([&]{world.Close();},"world close ignored deactivation failure");
        Check(world.ModelCount()==1 && router.Contains(world.SceneJoinSubscription()),"failed close discarded ownership");
        services.fail_deactivate=false;world.Close();world.Close();
        Check(world.ModelCount()==0 && model.ModelBinding().Attached(),"world close returned the model to pool");
        Reject([&]{stage.Join(actor);},"closed world accepted stage entry");
        (void)router.Dispatch("me_leave_stage",actor);stage.Close();roster.Clear();pool.Clear();
        Check(router.SubscriptionCount()==0 && registry.Size()==0,"world/stage/registry bindings leaked");
        {
            CombatWorldScene m14(source,"M14",registry,router,services);
            const auto& layers=m14.Environment();
            const auto water=std::find_if(layers.begin(),layers.end(),[](const auto& layer){return layer.kind=="water";});
            Check(water!=layers.end() && water->mesh.dff_source && !water->mesh.draws.empty() && !water->mesh.textures.empty(),"original M14 Combat water resources missing");
            Check(!source->ReadObjectMember("gamedata\\PALWorld\\CombatWorld\\M14\\","M14_water.uva"),"M14 fixture unexpectedly has water animation");
            m14.Close();
            Check(router.SubscriptionCount()==0,"M14 water world retained event subscriptions");
        }
        std::cout<<"original M01 world resources, stage events and live model membership passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
