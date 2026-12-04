#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_model_binding.h"
#include "core/characters/original_player_data.h"
#include <tinyxml.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Stats final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override{}
    void HealthStateChanged(std::int32_t,std::int32_t) override{}
    void BecameAlive() override{}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override{}
};
struct SkillEvents final:ICombatSkillRemovalEvents {void SkillRemoved(const CombatOwnedSkill&) override{throw std::logic_error("unexpected skill");}};
struct Services final:ICombatStageServices {
    std::uint32_t scene_subscription{};std::vector<std::string> events;
    std::uint32_t SceneJoinSubscription() const override{return scene_subscription;}
    std::uint32_t PlayerSceneJoinSubscription() const override{return 0;}
};
struct Lifecycle final:ICombatModelLifecycle {
    Services& services;explicit Lifecycle(Services& s):services(s){}
    bool CombatInactive() const override{return false;}
    void InitializeFrame(Actor& actor,ActorPlayback&) override{Check(!actor.mesh.vertices.empty(),"model missing");services.events.push_back("refresh");}
    void DisableCamera(Actor&,ActorPlayback&) override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t) override{}
};
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path path(argv[1]);
        const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(path));
        auto source=std::make_shared<ArenaSource>(path);
        ChapterCombatRuntime* runtime{};
        ChapterCombatRuntime host([]{return std::optional<std::int32_t>{1};},
            [](std::string_view s){return std::string(s);},[](std::uint32_t){},
            [&](std::uint32_t,std::uint32_t h){runtime->AssignRequest(h);});runtime=&host;
        TiXmlElement root("CombatParam");auto* child=new TiXmlElement("CbMonster");
        child->SetAttribute("MonsterId",2500);child->SetAttribute("CombatPosition",1);root.LinkEndChild(child);
        host.DispatchCombat(3,root);ChapterCombatRequestConfig config(host);
        Stats stats;SkillEvents skills;
        const auto player_data=ReadOriginalPlayerData(ReadOriginalDatabasePackage(path));
        PlayerRoster player_source;
        player_source.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view name){
            return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(name)+"\\",name,{},true);
        });
        CombatPlayerModel foreign(player_source.Slots()[0],{},player_source.Slots()[0].role.Text("RA_MODEL"),stats);
        CombatActorRegistry registry;const auto player_token=registry.Register(foreign);
        Services services;Lifecycle lifecycle(services);CombatModelPool pool(source,lifecycle);
        CombatRoster roster(data,registry,pool);roster.CreateMonsters(config,host.AssignedRequest(),1);
        const auto actor=roster.MonsterActor(0);
        Check(actor!=1 && actor!=player_token,"Monster token used local index");
        auto& model=*roster.Monsters().at(0);
        auto& live=model.BindStats(stats);model.CleanupSkills(skills);(void)model.RebuildStats();
        pal4::NativeScriptEventRouter router;
        services.scene_subscription=router.Subscribe(router.Key("me_join_scene"),3,[&](std::uint32_t actor){
            Check(actor==roster.MonsterActor(0),"scene event actor mismatch");services.events.emplace_back("me_join_scene");
        });
        CombatStageEntry stage(roster,router,services);
        const auto observer=router.Subscribe(router.Key("me_join_stage"),3,[&](std::uint32_t received){
            Check(received==actor && stage.Stage()==std::vector<std::uint32_t>{actor},"mode 2 stage subscriber did not precede mode 3");
            services.events.emplace_back("me_join_stage");
        });
        const auto correct=services.scene_subscription;
        const auto wrong_mode=router.Subscribe(router.Key("me_join_scene"),2,[](std::uint32_t){});
        const auto wrong_event=router.Subscribe(router.Key("unrelated"),3,[](std::uint32_t){});
        for(const auto wrong:{wrong_mode,wrong_event}){
            services.scene_subscription=wrong;bool rejected=false;
            try{stage.Join(actor);}catch(const std::logic_error&){rejected=true;}
            Check(rejected && stage.Stage().empty() && services.events.empty(),"wrong scene subscriber accepted");
        }
        Check(router.Unsubscribe(wrong_mode) && router.Unsubscribe(wrong_event),"test subscriptions leaked");
        services.scene_subscription=correct;
        stage.Join(actor);
        Check((services.events==std::vector<std::string>{"refresh","me_join_stage","me_join_scene"}),"join order mismatch");
        Check(stage.Stage()==std::vector<std::uint32_t>{actor} && live.CurrentStat(7)==70 && live.CurrentStat(9)==37,"real M01 stage or health mismatch");
        unsigned visited=0;bool mutation_rejected=false;
        stage.VisitMonsters([&](std::uint32_t id){
            Check(id==actor,"stage visitor actor mismatch");++visited;
            try{(void)router.Dispatch("me_leave_stage",id);}catch(const std::logic_error&){mutation_rejected=true;}
        });
        Check(visited==1 && mutation_rejected && stage.Stage()==std::vector<std::uint32_t>{actor},"stage traversal mutation guard failed");
        try{stage.VisitMonsters([](std::uint32_t){throw std::runtime_error("visitor failure");});}catch(const std::runtime_error&){}
        stage.VisitMonsters([&](std::uint32_t){++visited;});
        Check(visited==2,"stage traversal guard did not release after exception");
        bool wrong_kind=false;
        try{(void)router.Dispatch("me_join_stage",player_token);}catch(const std::out_of_range&){wrong_kind=true;}
        Check(wrong_kind && stage.Stage()==std::vector<std::uint32_t>{actor},"Player token entered Monster stage");
        registry.Unregister(player_token);
        wrong_kind=false;try{(void)router.Dispatch("me_join_stage",player_token);}catch(const std::out_of_range&){wrong_kind=true;}
        Check(wrong_kind,"retired actor token accepted");
        bool rejected=false;try{roster.Clear();}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"bound roster cleared");
        Check(router.Unsubscribe(observer),"join observer did not unsubscribe");
        (void)router.Dispatch("me_join_stage",actor);
        model.ModelBinding().Detach();
        (void)router.Dispatch("me_leave_stage",actor);
        Check(stage.Stage()==std::vector<std::uint32_t>{actor},"leave must erase first matching entry");
        rejected=false;try{registry.Unregister(actor);}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"remaining stage membership did not retain actor");
        (void)router.Dispatch("me_leave_stage",actor);
        Check(router.Unsubscribe(services.scene_subscription),"scene subscriber did not unsubscribe");rejected=false;
        try{stage.Join(actor);}catch(const std::logic_error&){rejected=true;}
        Check(rejected && stage.Stage().empty(),"missing scene subscriber accepted");
        stage.Close();roster.Clear();
        Check(router.SubscriptionCount()==0,"stage subscriptions leaked");
        std::cout<<"M01 Combat stage entry contract passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
