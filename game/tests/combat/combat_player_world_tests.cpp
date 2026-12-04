#include "core/combat/combat_world_scene.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/original_combat_data.h"
#include "core/characters/original_player_data.h"
#include <bit>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Lifecycle final:ICombatModelLifecycle {
    bool CombatInactive() const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&) override{}
    void DisableCamera(Actor&,ActorPlayback&) override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t) override{}
};
struct Events final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override{}
    void HealthStateChanged(std::int32_t,std::int32_t) override{}
    void BecameAlive() override{}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override{}
};
struct Resources final:ICombatChildResources {
    unsigned& deactivate;unsigned& close;bool& fail_deactivate;bool& fail_close;
    Resources(unsigned& d,unsigned& c,bool& fd,bool& fc):deactivate(d),close(c),fail_deactivate(fd),fail_close(fc){}
    void Deactivate() override{if(fail_deactivate)throw std::runtime_error("controlled resource deactivation");++deactivate;}
    void Close() override{if(fail_close)throw std::runtime_error("controlled resource close");++close;}
};
struct Equipment final:IPlayerCacheActivation {
    unsigned deactivated{},closed{};bool fail_deactivate{},fail_close{};
    void RefreshEquipment(CombatPlayerModel&,ICombatSceneModel& model) override{
        if(!model.Resources())model.AdoptResources(std::make_unique<Resources>(deactivated,closed,fail_deactivate,fail_close));
    }
};
struct World final:ICombatWorldModelServices {
    unsigned active{},inactive{};
    void Activate(const CombatBoundModelView& model,const Scene& world) override{
        Check(!model.actor.mesh.vertices.empty() && !world.vertices.empty(),"actual resources missing");++active;
    }
    void Deactivate(const CombatBoundModelView&,const Scene&) override{++inactive;}
};
struct WrongStage final:ICombatStageServices {
    std::uint32_t monster{},player{};
    std::uint32_t SceneJoinSubscription() const override{return monster;}
    std::uint32_t PlayerSceneJoinSubscription() const override{return player;}
};
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path path(argv[1]);auto source=std::make_shared<ArenaSource>(path);
        const auto db=ReadOriginalDatabasePackage(path);const auto data=ReadOriginalCombatData(db);
        const auto player_data=ReadOriginalPlayerData(db);
        PlayerRoster players;players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view name){
            return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(name)+"\\",name,{},true);
        });
        PlayerEquipment inventory(players,player_data.equipment);
        Lifecycle lifecycle;Events events;Equipment equipment;World renderer;
        CombatActorRegistry registry;CombatModelPool pool(source,lifecycle);CombatRoster roster(data,registry,pool);
        std::array<CombatRoster::PlayerBinding,4> bindings{};
        bindings[0]={players.Slots()[0].role.Text("RA_MODEL"),&events,&equipment};
        roster.CreatePlayers(players,inventory.Instances(),bindings);
        const auto player=roster.Players().at(0).actor;
        pal4::NativeScriptEventRouter router;CombatWorldScene world(source,"M01",registry,router,renderer);
        const auto wrong_mode=router.Subscribe(router.Key("re_join_scene"),2,[](std::uint32_t){});
        const auto wrong_event=router.Subscribe(router.Key("unrelated"),3,[](std::uint32_t){});
        for(const auto token:{0u,wrong_mode,wrong_event}){
            WrongStage invalid;invalid.monster=world.SceneJoinSubscription();invalid.player=token;
            CombatStageEntry rejected_stage(roster,router,invalid);bool rejected=false;
            try{rejected_stage.JoinPlayer(player);}catch(const std::logic_error&){rejected=true;}
            Check(rejected && !roster.Players()[0].model->Cache().Active() &&
                  rejected_stage.PlayerStage().empty() && !world.ModelCount(),"invalid Player scene subscription activated actor");
            rejected_stage.Close();
        }
        Check(router.Unsubscribe(wrong_mode) && router.Unsubscribe(wrong_event),"invalid subscriptions leaked");
        CombatStageEntry stage(roster,router,world);
        stage.JoinPlayer(player);
        Check(stage.PlayerStage()==std::vector<std::uint32_t>{player} && world.ModelCount()==1,"Player stage/world missing");
        const Actor* original{};
        world.VisitModels([&](const CombatBoundModelView& model){original=&model.actor;
            Check(model.parent==player && model.position==std::array<float,3>{8,0,156},"Player formation differs");
            auto& child=roster.Players()[0].model->Cache().CurrentSceneModel();
            auto* existing=child.Resources();bool resource_blocked=false;
            try{child.AdoptResources(std::make_unique<Resources>(equipment.deactivated,equipment.closed,equipment.fail_deactivate,equipment.fail_close));}
            catch(const std::logic_error&){resource_blocked=true;}
            Check(resource_blocked && child.Resources()==existing,"render-time child resource mutation accepted");
            bool blocked=false;try{roster.Players()[0].model->Cache().Close();}catch(const std::logic_error&){blocked=true;}
            Check(blocked,"render-time Player cache close accepted");});
        bool rejected=false;try{registry.Unregister(player);}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"active Player lost lease");
        (void)router.Dispatch("re_join_stage",player);
        stage.LeavePlayer(player);
        Check(stage.PlayerStage()==std::vector<std::uint32_t>{player},"Player duplicate stage leave erased wrong count");
        (void)router.Dispatch("re_leave_stage",player);
        Check(stage.PlayerStage().empty() && world.ModelCount()==1,"Player leave removed cached child");
        world.VisitModels([&](const CombatBoundModelView& model){Check(&model.actor==original &&
            std::bit_cast<std::uint32_t>(model.position[1])==0x7f7fffffu,"Player leave position differs");});
        stage.Close();
        equipment.fail_deactivate=true;rejected=false;
        try{roster.Clear();}catch(const std::runtime_error&){rejected=true;}
        Check(rejected && registry.Contains(player) && world.ModelCount()==0,"failed child deactivation lost owner");
        equipment.fail_deactivate=false;roster.Clear();
        Check(world.ModelCount()==0 && equipment.deactivated==1 && pool.CachedCount()==1,"Player child did not retire from world");
        // Controlled party membership uses two real Player records and assets;
        // CombatSystemStart assigns both actual roster entries position 6.
        const_cast<PlayerSlot&>(players.Slots()[1]).inventory_enabled=true;
        bindings[1]={players.Slots()[1].role.Text("RA_MODEL"),&events,&equipment};
        roster.CreatePlayers(players,inventory.Instances(),bindings);
        Check(roster.Players().size()==2 && roster.Players()[0].position==6 && roster.Players()[1].position==6,"two-player formation source differs");
        const auto first=roster.Players()[0].actor;
        CombatStageEntry two_stage(roster,router,world);two_stage.JoinPlayer(first);
        world.VisitModels([&](const CombatBoundModelView& model){
            for(float v:model.position)Check(std::bit_cast<std::uint32_t>(v)==0xffffffffu,"Player default formation differs");});
        two_stage.LeavePlayer(first);two_stage.Close();roster.Clear();
        equipment.fail_close=true;rejected=false;try{pool.Clear();}catch(const std::runtime_error&){rejected=true;}
        Check(rejected && pool.CachedCount()==1,"failed child close lost pool owner");
        equipment.fail_close=false;pool.Clear();Check(equipment.closed==1,"child resource owner did not close");world.Close();
        Check(!registry.Size() && !router.SubscriptionCount(),"Player world owners leaked");
        std::cout<<"original Player stage and world child passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
