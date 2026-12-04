#include "core/combat/combat_stunt_impact_consumer.h"

#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player.h"
#include "core/objects/game_object_animation_event_data.h"
#include "core/objects/game_object_animation_event_loader.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/base/random_number_generator.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

using namespace pal4;
using namespace pal4::portable;
namespace {
CombatSkillExecution* execution{};
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct StatEvents final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t)override{}
    void HealthStateChanged(std::int32_t,std::int32_t)override{}
    void BecameAlive()override{}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t)override{}
};
struct ModelLifecycle final:ICombatModelLifecycle {
    bool CombatInactive()const override{return false;}
    void InitializeFrame(Actor&,ActorPlayback&)override{}
    void DisableCamera(Actor&,ActorPlayback&)override{}
    void Deactivate(Actor&,ActorPlayback&,std::uint32_t)override{}
};
struct TempDirectory final {
    std::filesystem::path path;
    explicit TempDirectory(std::filesystem::path p):path(std::move(p)){Check(std::filesystem::create_directory(path),"temporary directory");}
    ~TempDirectory(){std::error_code e;std::filesystem::remove_all(path,e);}
};
std::uint32_t Number(const OriginalCombatRecord& record,std::string_view key){
    const auto* value=record.Find(key);if(!value || !std::holds_alternative<std::uint32_t>(*value))throw std::runtime_error("missing numeric Stunt field: "+std::string(key));return std::get<std::uint32_t>(*value);
}
bool HasSkill(const CombatSkillCollection& skills,std::int32_t id,std::uint64_t context){
    const auto contains=[&](const auto& list){return std::any_of(list.begin(),list.end(),[&](const auto& skill){return skill.id==id && skill.context==context;});};
    return contains(skills.Timed()) || contains(skills.Permanent());
}
}
int main(int argc,char** argv){
    try {
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path game_data(argv[1]);
        const auto database=ReadOriginalDatabasePackage(game_data);
        const auto combat=ReadOriginalCombatData(database);
        const auto player_data=ReadOriginalPlayerData(database);
        const auto& stunt=combat.stunt.at(15001);
        Check(Number(stunt,"ATTACHED_SKILL")==17057u,"original Stunt15001 no longer attaches Skill17057");
        const auto target_kind=Number(stunt,"TARGET");
        const auto* animation_value=stunt.Find("ANIMATION");
        Check(animation_value && std::holds_alternative<std::string>(*animation_value),"original Stunt15001 animation is absent");
        const auto animation=std::get<std::string>(*animation_value);

        auto actor_source=std::make_shared<ArenaSource>(game_data);
        PlayerRoster players;players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view model){
            return actor_source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(model)+"\\",model,{},true);
        });
        CombatActorRegistry registry;ModelLifecycle model_lifecycle;CombatModelPool model_pool(actor_source,model_lifecycle);
        StatEvents player_events,monster_events;
        const auto& slot=players.Slots()[0];
        CombatPlayerModel player(slot,{},slot.role.Text("RA_MODEL"),player_events);
        CombatMonsterModel monster(combat,2501,0u);(void)monster.BindStats(monster_events);
        const auto source=registry.Register(monster),target=registry.Register(player);
        monster.BindModel(registry,source,model_pool);monster.ModelBinding().Refresh();
        struct RegistryCleanup final {
            CombatMonsterModel& monster;bool active{true};
            void Reset()noexcept{if(!active)return;try{monster.ModelBinding().Detach();}catch(...){}active=false;}
            ~RegistryCleanup(){Reset();}
        } registry_cleanup{monster};

        RandomNumberGenerator random;random.Seed(0x12345678u);
        const auto suffix=std::chrono::steady_clock::now().time_since_epoch().count();
        TempDirectory output(std::filesystem::temp_directory_path()/
            ("pal4-combat-stunt-impact-"+std::to_string(suffix)));
        CombatSkillSystemOwner skill_system(combat,random,output.path,[]{return 0x13572468u;});
        (void)skill_system.Construct();NativeScriptEventRouter router;
        std::vector<std::int32_t> callback_ids;std::vector<std::string> order;
        const auto function_token=router.Subscribe(router.Key("ae_call_fun_id"),1u,[&](std::uint32_t token){
            const auto payload=execution->ReadEventPayload(token);Check(payload.size()==4u,"Skill callback payload width");
            callback_ids.push_back(std::bit_cast<std::int32_t>(payload[3]));order.push_back("skill");
        });
        {
            CombatSkillExecution skill_execution(skill_system,registry,router,random);execution=&skill_execution;
            struct SkillCleanup final {
                CombatSkillExecution& execution;std::uint32_t source,target;
                ~SkillCleanup(){try{execution.CleanupActorSkills(source);}catch(...){}try{execution.CleanupActorSkills(target);}catch(...){}}
            } skill_cleanup{skill_execution,source,target};
            std::vector<std::uint32_t> stage{target};
            CombatStuntImpactServices services;
            services.stage_order=[&](std::uint32_t){return stage;};
            services.actor_property=[](std::uint32_t,std::uint32_t){return true;};
            services.actor_ready=[](std::uint32_t){return true;};
            services.apply_hit=[&](auto hit,auto from,auto id){Check(hit==target && from==source && id==15001u,"Stunt target hit identity");order.push_back("hit");};
            services.set_state12=[](auto,auto){};services.set_state_one=[](auto){};
            services.group_damage_scale=[] {return 1.f;};
            CombatStuntImpactConsumer consumer(registry,skill_execution,[&](auto id)->ActorPlayback&{
                Check(id==source,"playback resolver got another actor");return monster.Playback();
            },std::move(services));
            const auto schema=NativePlayerBasicFieldSchema::Build();
            const auto water=std::find_if(schema.begin(),schema.end(),[](const auto& field){return field.name=="EASA_WATER_IMMUNITY";});
            Check(water!=schema.end(),"original Skill17057 immunity property is absent");
            const auto state=player.ActorState();const auto water_bits=state.current[(water->slot_offset-0x658u)/4u];
            const auto water_value=water->type==2u?std::bit_cast<float>(water_bits):static_cast<float>(std::bit_cast<std::int32_t>(water_bits));
            Check(std::fabs(std::fabs(static_cast<double>(water_value))-1.0)>1.0e-4,
                  "original Player unexpectedly matches Skill17057 immunity condition");
            const auto hp=player.CurrentStat(7u);
            const auto draws=skill_execution.RandomDraws();
            const auto source_borrows=registry.BorrowCount(source),target_borrows=registry.BorrowCount(target);
            consumer.Begin({15001u,17057u,target_kind,0u},source,target,animation);
            for(unsigned i=0;i<2400u && !consumer.ImpactCount(source) && !monster.Playback().Completed();++i)monster.Playback().Advance(1.f/60.f);
            if(!consumer.ImpactCount(source)){std::ostringstream report;monster.Playback().WriteReport(report,true);std::cerr<<"Stunt playback before missing atk: "<<report.str()<<'\n';}
            Check(consumer.ImpactCount(source)==1u,"original Stunt atk event did not execute once");
            Check(!order.empty() && order.front()=="hit" && order.size()>1u && order[1]=="skill",
                  "shared Stunt hit did not precede attached SkillSystem callbacks");
            Check(callback_ids.size()>=3u && callback_ids[0]==9136 && callback_ids[1]==9118 && callback_ids[2]==9000,
                  "Stunt15001 attached Skill callback order differs");
            Check(HasSkill(player.Skills(),17006,source),"SkillSystem did not retain the attached skill on the Player with the Monster context");
            Check(skill_execution.RandomDraws()>draws && player.CurrentStat(7u)<hp,
                  "Stunt15001 did not execute the actual Skill17057 target effect");
            for(unsigned i=0;i<2400u && !consumer.PlaybackFinished(source);++i)monster.Playback().Advance(1.f/60.f);
            Check(consumer.PlaybackFinished(source),"original Stunt animation did not finish");
            {std::ostringstream report;monster.Playback().WriteReport(report,true);std::cout<<"Stunt playback finish: "<<report.str()<<'\n';}
            consumer.Retire(source);consumer.Close();
            Check(registry.BorrowCount(source)==source_borrows+1u && registry.BorrowCount(target)==target_borrows,
                  "Stunt consumer actor leases differ from the SkillSystem's observed source context lease");
            skill_execution.CleanupActorSkills(source);skill_execution.CleanupActorSkills(target);execution=nullptr;
            Check(registry.BorrowCount(source)==source_borrows && registry.BorrowCount(target)==target_borrows,
                  "Combat Skill cleanup did not release the source context lease");
        }
        (void)router.Unsubscribe(function_token);skill_system.Destroy();
        registry_cleanup.Reset();
        std::cout<<"original Stunt15001 ActorPlayback impact -> shared StuntTask -> Skill17057 consumer passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
