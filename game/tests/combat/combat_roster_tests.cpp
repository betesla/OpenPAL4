#include "core/combat/combat_roster.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/characters/original_player_data.h"
#include <tinyxml.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Events final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override {throw std::logic_error("unexpected event");}
    void HealthStateChanged(std::int32_t,std::int32_t) override {throw std::logic_error("unexpected event");}
    void BecameAlive() override {throw std::logic_error("unexpected event");}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override {throw std::logic_error("unexpected event");}
};
struct Lifecycle final:ICombatModelLifecycle {
    CombatActorRegistry* registry{};std::uint32_t retain_actor{};
    std::optional<CombatActorRegistry::Lease> during_cleanup;
    bool CombatInactive() const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&) override{}
    void DisableCamera(Actor&,ActorPlayback&) override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t) override{
        if(registry && retain_actor && !during_cleanup)during_cleanup.emplace(registry->Retain(retain_actor));
    }
};
struct CacheActivation final:IPlayerCacheActivation {
    unsigned calls{};
    void RefreshEquipment(CombatPlayerModel&,ICombatSceneModel& model) override{
        const auto& actor=model.View().actor;
        Check(!actor.mesh.vertices.empty(),"Player cache did not load original model");++calls;
    }
};
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path path(argv[1]);
        const auto database=ReadOriginalDatabasePackage(path);
        const auto data=ReadOriginalCombatData(database);
        const auto player_data=ReadOriginalPlayerData(database);
        auto source=std::make_shared<ArenaSource>(path);
        ChapterCombatRuntime* runtime{};
        ChapterCombatRuntime host([]{return std::optional<std::int32_t>{1};},
            [](std::string_view s){return std::string(s);},[](std::uint32_t){},
            [&](std::uint32_t,std::uint32_t handle){runtime->AssignRequest(handle);});
        runtime=&host;
        TiXmlElement root("CombatParam");
        for(const int id:{2500,2501}){
            auto* child=new TiXmlElement("CbMonster");child->SetAttribute("MonsterId",id);
            child->SetAttribute("CombatPosition",2);child->SetAttribute("MonsterAbState",0);root.LinkEndChild(child);
        }
        Check(!data.monsters.contains(-1),"missing-record fixture exists in source database");
        auto* missing=new TiXmlElement("CbMonster");missing->SetAttribute("MonsterId",-1);
        missing->SetAttribute("CombatPosition",2);missing->SetAttribute("MonsterAbState",1);root.LinkEndChild(missing);
        host.DispatchCombat(3,root);ChapterCombatRequestConfig config(host);
        CombatActorRegistry registry;Lifecycle lifecycle;CombatModelPool pool(source,lifecycle);
        CombatRoster roster(data,registry,pool);
        roster.CreateMonsters(config,host.AssignedRequest(),config.ChildCount(host.AssignedRequest()));
        Check(roster.Monsters().size()==2 && roster.Monsters()[0]->Id()==2500 && roster.Monsters()[0]->Slot()==2 &&
              roster.Monsters()[1]->Id()==2501 && roster.Monsters()[1]->Slot()==6,"original monster order or slots differ");
        PlayerRoster players;
        players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view name){
            return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(name)+"\\",name,{},true);
        });
        PlayerEquipment equipment(players,player_data.equipment);
        Events events;CacheActivation activation;std::array<CombatRoster::PlayerBinding,4> bindings{};
        bindings[0]={players.Slots()[0].role.Text("RA_MODEL"),&events,&activation};
        roster.CreatePlayers(players,equipment.Instances(),bindings);
        Check(roster.HasPlayers() && roster.Players().size()==1 && roster.Players()[0].source_index==0 &&
              roster.Players()[0].position==1 && roster.Players()[0].model->RoleId()==1001,"original Player source mismatch");
        auto& first_model=*roster.Players()[0].model;
        bool unavailable=false;try{(void)first_model.Model();}catch(const std::logic_error&){unavailable=true;}
        Check(unavailable,"unactivated roster Player exposed model");
        first_model.Cache().Activate();
        Check(activation.calls==1 && !first_model.Model().mesh.vertices.empty(),"roster Player cache activation failed");
        roster.Clear();Check(!roster.HasPlayers() && roster.Monsters().empty() && registry.Size()==0,"Combat roster did not clear");
        Check(pool.CachedCount()==1,"roster did not return activated Player model");
        // Controlled two-member party using original Player records and assets.
        const_cast<PlayerSlot&>(players.Slots()[1]).inventory_enabled=true;
        // A slot may join after the long-lived Combat platform has bound its services.
        bindings[1]={std::string{},&events,&activation};
        roster.CreateMonsters(config,host.AssignedRequest(),config.ChildCount(host.AssignedRequest()));
        roster.Monsters()[0]->ModelBinding().Refresh();
        roster.CreatePlayers(players,equipment.Instances(),bindings);
        Check(roster.Players().size()==2 && roster.Players()[1].model->RequestedModel()==players.Slots()[1].combat_source.Role().texts[2],
              "late-joining Player model was not resolved from the current source");
        const auto first=roster.Players()[0].actor,second=roster.Players()[1].actor;
        bool duplicate=false;try{roster.Players()[1].model->BindCache(registry,second,pool,activation);}catch(const std::logic_error&){duplicate=true;}
        Check(duplicate,"second cache claimed roster Player");
        auto external=registry.Retain(second);
        bool rejected=false;try{roster.Clear();}catch(const std::logic_error&){rejected=true;}
        Check(rejected && registry.Contains(first) && registry.Contains(second) && roster.Players().size()==2 &&
              roster.Monsters()[0]->ModelBinding().OwnsChild(),
              "borrowed second Player caused partial retirement");
        Check(&registry.Player(first)==roster.Players()[0].model.get(),"first Player no longer resolves");
        external.Reset();lifecycle.registry=&registry;lifecycle.retain_actor=second;
        rejected=false;try{roster.Clear();}catch(const std::logic_error&){rejected=true;}
        Check(rejected && lifecycle.during_cleanup && registry.Contains(first) && registry.Contains(second) &&
              !roster.Monsters()[0]->ModelBinding().OwnsChild(),"cleanup callback caused partial retirement");
        lifecycle.during_cleanup.reset();lifecycle.retain_actor=0;roster.Clear();
        Check(!registry.Contains(first) && !registry.Contains(second) && registry.Size()==0,"roster clear retry failed");
        std::cout<<"original Combat model roster passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
