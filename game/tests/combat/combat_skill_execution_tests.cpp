#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"

#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/scene/arena_source.h"
#include "core/characters/player.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/combat/native_skill_numeric.h"
#include "core/base/random_number_generator.h"

#include <bit>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace pal4;
using namespace pal4::portable;

namespace pal4::portable { void TestConcurrentSkillRouter(CombatSkillSystemOwner&); }

namespace {
CombatSkillExecution* execution_ptr{};

void Check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}

struct StatEvents final : ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override {}
    void HealthStateChanged(std::int32_t,std::int32_t) override {}
    void BecameAlive() override {}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override {}
};

class TempDirectory final {
public:
    explicit TempDirectory(std::filesystem::path path):path_(std::move(path)) {
        Check(std::filesystem::create_directory(path_),"temporary directory creation");
    }
    ~TempDirectory(){std::error_code error;std::filesystem::remove_all(path_,error);}
    const std::filesystem::path& Path()const noexcept{return path_;}
private:
    std::filesystem::path path_;
};

bool HasSkill(const CombatSkillCollection& skills,std::int32_t id,std::uint64_t context) {
    const auto matches=[&](const auto& list){return std::any_of(list.begin(),list.end(),[&](const auto& skill){
        return skill.id==id && skill.context==context;
    });};
    return matches(skills.Timed()) || matches(skills.Permanent());
}
}

int main(int argc,char** argv) {
    try {
        if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
        const std::filesystem::path game_data(argv[1]);
        const auto database=ReadOriginalDatabasePackage(game_data);
        auto combat=ReadOriginalCombatData(database);
        auto player_data=ReadOriginalPlayerData(database);
        Check(combat.stunt.contains(15001) && combat.skills.contains(17057) &&
              combat.skills.contains(17011) && combat.skills.contains(17001) &&
              combat.skills.contains(17006),"original M01 Stunt skill chain records are absent");
        Check(std::get<std::uint32_t>(*combat.stunt.at(15001).Find("ATTACHED_SKILL"))==17057u &&
              std::get<std::uint32_t>(*combat.skills.at(17057).Find("FUNCTION"))==9136u &&
              std::get<std::uint32_t>(*combat.skills.at(17011).Find("FUNCTION"))==9118u &&
              std::get<std::uint32_t>(*combat.skills.at(17001).Find("FUNCTION"))==9000u &&
              std::get<std::uint32_t>(*combat.skills.at(17006).Find("FUNCTION"))==9105u,
              "original M01 callback chain changed");
        for(unsigned i=2;i<=9;++i){
            const auto* parameter=combat.skills.at(17001).Find("SKILL_PARAM_"+std::to_string(i));
            if(!parameter || !std::holds_alternative<float>(*parameter))throw std::logic_error("original 17001 outcome field missing");
            const auto id=static_cast<std::int32_t>(TruncateSkillFloat(std::get<float>(*parameter)));
            if(!id)continue;
            const auto found=combat.skills.find(id);
            if(found==combat.skills.end())throw std::logic_error("original 17001 outcome skill missing");
            std::cout<<"M01 17001 outcome="<<id<<" exist_time="<<std::get<std::uint32_t>(*found->second.Find("EXIST_TIME"))
                     <<" mutex="<<std::get<std::uint32_t>(*found->second.Find("MUTEX_ID"))<<'\n';
        }
        auto extended=combat.skills.at(17057);
        extended.fields["ID"]=18000u;
        extended.fields["FUNCTION"]=9001u;
        extended.fields["SKILL_PARAM_1"]=1.0f;
        extended.fields["SKILL_PARAM_2"]=40.0f;
        extended.fields["SKILL_PARAM_3"]=0.0f;
        extended.fields["SKILL_PARAM_4"]=0.0f;
        combat.skills.emplace(18000,std::move(extended));
        for(const auto id : {18001u,18002u,18003u}) {
            auto batch=combat.skills.at(17057);
            batch.fields["ID"]=id;
            batch.fields["FUNCTION"]=9101u;
            batch.fields["TRIGER"]=id==18003u?8u:7u;
            batch.fields["ATTACHED_SKILL"]=0u;
            combat.skills.emplace(static_cast<std::int32_t>(id),std::move(batch));
        }

        CombatActorRegistry registry;
        StatEvents monster_events,player_events;
        CombatMonsterModel monster(combat,2501,0u);
        (void)monster.BindStats(monster_events);
        const auto monster_id=registry.Register(monster);
        const auto basic_schema=NativePlayerBasicFieldSchema::Build();
        const auto event_field=std::find_if(basic_schema.begin(),basic_schema.end(),
            [](const auto& field){return field.name=="EAST_B";});
        Check(event_field!=basic_schema.end(),"original event 40 BASIC field is absent");
        const auto monster_state=monster.ActorState();
        const auto event_word=monster_state.current[(event_field->slot_offset-0x658u)/4u];
        const auto event_value=event_field->type==2u?std::bit_cast<float>(event_word):
            static_cast<float>(std::bit_cast<std::int32_t>(event_word));
        const auto expected_event=static_cast<std::int32_t>(TruncateSkillFloat(event_value));
        combat.skills.at(18000).fields["SKILL_PARAM_3"]=static_cast<float>(expected_event);

        ArenaSource arena(game_data);
        PlayerRoster players;
        players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view model){
            return arena.ReadOriginalActorResource(
                "gamedata\\PALActor\\"+std::string(model)+"\\",model,{},true);
        });
        const auto& player=players.Slots()[0];
        CombatPlayerModel combat_player(player,{},player.role.Text("RA_MODEL"),player_events);
        const auto player_hp_before=combat_player.CurrentStat(7u);
        const auto player_id=registry.Register(combat_player);
        const auto water_field=std::find_if(basic_schema.begin(),basic_schema.end(),
            [](const auto& field){return field.name=="EASA_WATER_IMMUNITY";});
        Check(water_field!=basic_schema.end(),"original event 58 BASIC field is absent");
        const auto player_before=combat_player.ActorState();
        const auto water_word=player_before.current[(water_field->slot_offset-0x658u)/4u];
        const auto water_value=water_field->type==2u?std::bit_cast<float>(water_word):
            static_cast<float>(std::bit_cast<std::int32_t>(water_word));
        Check(std::fabs(std::fabs(static_cast<double>(water_value))-1.0)>1.0e-4,
              "original M01 target unexpectedly matches Skill17057's immunity condition");
        const auto source_sp_before=monster.CurrentStat(8u);

        RandomNumberGenerator random;
        random.Seed(0x12345678u);
        const auto suffix=std::chrono::steady_clock::now().time_since_epoch().count();
        TempDirectory output(std::filesystem::temp_directory_path()/
            ("pal4-combat-skill-execution-"+std::to_string(suffix)));
        CombatSkillSystemOwner skill_system(combat,random,output.Path(),[]{return 0x13572468u;});
        (void)skill_system.Construct();
        NativeScriptEventRouter router;
        {
            StatEvents dynamic_monster_events,dynamic_player_events;
            CombatMonsterModel dynamic_monster(combat,2501,0u);
            (void)dynamic_monster.BindStats(dynamic_monster_events);
            CombatPlayerModel dynamic_player(player,{},player.role.Text("RA_MODEL"),dynamic_player_events);
            CombatActorRegistry dynamic_registry;
            CombatSkillExecution dynamic(skill_system,dynamic_registry,router,random);
            const auto first=dynamic_registry.Register(dynamic_monster);
            const auto second=dynamic_registry.Register(dynamic_player);
            bool rejected=false;
            try{(void)dynamic.Property(first);}catch(const std::out_of_range&){rejected=true;}
            Check(rejected,"unregistered dynamic Skill actor accepted");
            const auto index_before=random.Index();rejected=false;
            try{dynamic.ProcessSkill(17057,first,first,second);}catch(const std::out_of_range&){rejected=true;}
            Check(rejected && random.Index()==index_before,"unregistered Skill actor executed or consumed RNG");
            dynamic.RegisterActor(first);dynamic.RegisterActor(second);
            const auto* first_property=&dynamic.Property(first);
            rejected=false;try{dynamic.RegisterActor(first);}catch(const std::logic_error&){rejected=true;}
            Check(rejected && &dynamic.Property(first)==first_property,"dynamic Skill actor duplicated or replaced property");
            const auto saved_random=random;
            dynamic.ProcessSkill(17057,first,first,second);
            Check(HasSkill(dynamic_player.Skills(),17006,first),"dynamic actor context skill missing");
            rejected=false;try{dynamic.RetireActor(first);}catch(const std::logic_error&){rejected=true;}
            Check(rejected && &dynamic.Property(first)==first_property,"dynamic Skill actor retired with incoming context");
            dynamic.CleanupActorSkills(second);random=saved_random;
            dynamic.RetireActor(first);dynamic_registry.Unregister(first);
            Check(dynamic.Property(second).ActorId()==second,"retiring one actor lost another property");
            const auto replacement=dynamic_registry.Register(dynamic_monster);
            dynamic.RegisterActor(replacement);
            Check(replacement!=first && dynamic.Property(replacement).ActorId()==replacement,
                  "dynamic Skill actor re-registration failed");
            dynamic.RetireActor(replacement);dynamic_registry.Unregister(replacement);
            dynamic.RetireActor(second);dynamic_registry.Unregister(second);
            Check(dynamic_registry.Size()==0u,"dynamic Skill actor retirement leaked owners");
        }
        {
            RandomNumberGenerator foreign_random;
            bool rejected = false;
            try { CombatSkillExecution invalid(skill_system, registry, router, foreign_random); }
            catch (const std::invalid_argument&) { rejected = true; }
            Check(rejected, "Skill execution accepted a different RNG than its SkillSystem");
        }
        std::vector<std::int32_t> callback_ids;
        std::size_t batch_callback_start{};
        const auto subscription=router.Subscribe(router.Key("ae_call_fun_id"),1u,[&](std::uint32_t token){
            const auto payload=execution_ptr->ReadEventPayload(token);
            Check(payload.size()==4u,"SkillSystem function event payload width");
            callback_ids.push_back(std::bit_cast<std::int32_t>(payload[3]));
        });
        std::exception_ptr primary_error;
        {
            CombatSkillExecution execution(skill_system,registry,router,random);
            execution_ptr=&execution;
            try {
                TestConcurrentSkillRouter(skill_system);
                std::uint32_t immunity_token{};
                const auto immunity=router.Subscribe(router.Key("ae_immunity_normal"),3u,[&](std::uint32_t token){
                    immunity_token=token;
                    Check(execution.EventPayloadActor(token)==player_id,"immunity payload decoded the wrong actor");
                });
                (void)execution.NotifyImmunityNormal(player_id);
                Check(router.Unsubscribe(immunity) && immunity_token!=0u,"immunity event was not dispatched");
                bool expired_rejected{};
                try{(void)execution.EventPayloadActor(immunity_token);}catch(const std::invalid_argument&){expired_rejected=true;}
                Check(expired_rejected,"expired immunity payload was accepted");
                const auto draws_before=execution.RandomDraws();
                execution.ProcessSkill(17057,monster_id,monster_id,player_id);
                Check(execution.RandomDraws()>draws_before,"original event/skill callbacks did not use the shared RNG");
                Check(registry.BorrowCount(monster_id)>0u && registry.BorrowCount(player_id)>0u,
                      "SkillSystem provider did not retain real actor property owners");

                const auto draws_before_extended=execution.RandomDraws();
                const auto hp_before_extended=combat_player.CurrentStat(7u);
                execution.ProcessSkill(18000,monster_id,monster_id,player_id);
                Check(execution.RandomDraws()==draws_before_extended+1u &&
                      combat_player.CurrentStat(7u)==hp_before_extended,
                      "9001 extended callback did not consume one roll and preserve the matching zero outcome");
                Check(HasSkill(combat_player.Skills(),17006,monster_id),
                      "9000 ApplyOutcome did not retain the selected Player skill context");
                execution.CleanupActorSkills(player_id);
                Check(combat_player.Skills().Empty(),"Player model skill cleanup retained the selected action context");

                monster.Skills().Adopt({18001,player_id,true,0u});
                monster.Skills().Adopt({18002,monster_id,false,0u});
                monster.Skills().Adopt({18003,0xdeadbeefu,false,0u});
                const auto icon=[&](std::int32_t id){return std::bit_cast<std::int32_t>(skill_system.ReadSkillWord(skill_system.FindSkill(id)+64u));};
                Check(execution.StatusIconIds(monster_id,true)==std::vector<std::int32_t>{icon(18001)} &&
                      execution.StatusIconIds(monster_id,false)==std::vector<std::int32_t>({icon(18002),icon(18003)}),
                      "Role status icons did not preserve real skill collection order");
                std::vector<std::uint32_t> batch_ids,batch_contexts;
                const auto trigger_subscription=router.Subscribe(router.Key("ae_triger_skill"),1u,[&](std::uint32_t token){
                    const auto values=execution.ReadEventPayload(token);
                    Check(values.size()==5u && values[0]==0x20000000u+monster_id*0x1000u+716u && values[4]==7u,
                          "batch trigger event actor or trigger mismatch");
                    batch_ids.push_back(skill_system.ReadSkillWord(values[1]));
                    batch_contexts.push_back(values[3]);
                });
                batch_callback_start=callback_ids.size();
                execution.ProcessActorSkillBatch(monster_id,7u,player_id);
                Check(router.Unsubscribe(trigger_subscription),"batch trigger observer did not retire");
                Check(batch_ids==std::vector<std::uint32_t>({18001u,18002u}) &&
                      batch_contexts==std::vector<std::uint32_t>({0x20000000u+player_id*0x1000u,0x20000000u+monster_id*0x1000u}),
                      "batch did not use original permanent/timed order and live source contexts");
                bool context_rejected{};
                try {execution.ProcessActorSkillBatch(monster_id,8u,player_id);}
                catch(const std::exception&){context_rejected=true;}
                Check(context_rejected,"batch accepted a matching skill with no live source actor");
                const auto mutator=router.Subscribe(router.Key("ae_triger_skill"),1u,[&](std::uint32_t){
                    monster.Skills().Adopt({18003,monster_id,false,0u});
                });
                bool mutation_rejected{};
                try {execution.ProcessActorSkillBatch(monster_id,7u,player_id);}
                catch(const std::logic_error&){mutation_rejected=true;}
                Check(router.Unsubscribe(mutator) && mutation_rejected,
                      "batch did not reject source collection mutation");
            } catch (...) {
                primary_error=std::current_exception();
            }
            try { execution.CleanupActorSkills(player_id); }
            catch (...) { if (!primary_error) primary_error=std::current_exception(); }
            try { execution.CleanupActorSkills(monster_id); }
            catch (...) { if (!primary_error) primary_error=std::current_exception(); }
            execution_ptr=nullptr;
        }
        (void)router.Unsubscribe(subscription);
        if(primary_error) {
            skill_system.Destroy();
            registry.Unregister(player_id);
            registry.Unregister(monster_id);
            std::rethrow_exception(primary_error);
        }
        const auto factor=std::bit_cast<float>(combat_player.CurrentPropertyWord(63u));
        const auto scaled=static_cast<float>(static_cast<double>(player_hp_before)*static_cast<double>(-0.15f));
        const auto increment=static_cast<float>(scaled*factor);
        const auto expected_hp=TruncateSkillFloat(static_cast<float>(player_hp_before)+increment);
        Check(combat_player.CurrentStat(7u)==static_cast<std::int32_t>(expected_hp),
              "M01 Skill17057 did not apply the original CA_HP percentage event");
        Check(monster.CurrentStat(8u)==source_sp_before,
              "SkillSystem callbacks changed Stunt rage outside the Stunt action owner");
        const auto function_id=[&](std::int32_t id) {
            const auto* field=combat.skills.at(id).Find("FUNCTION");
            Check(field && std::holds_alternative<std::uint32_t>(*field),
                  "original Skill FUNCTION field is absent");
            return std::bit_cast<std::int32_t>(std::get<std::uint32_t>(*field));
        };
        Check(batch_callback_start>=4u && callback_ids.size()==batch_callback_start+2u &&
              callback_ids[0]==function_id(17057) &&
              callback_ids[1]==function_id(17011) &&
              callback_ids[2]==function_id(17001) &&
              callback_ids[batch_callback_start-1u]==function_id(18000) &&
              callback_ids[callback_ids.size()-2u]==9101 && callback_ids.back()==9101,
              "original SkillSystem FUNCTION callback payloads were not delivered in chain order");
        Check(registry.BorrowCount(monster_id)==0u && registry.BorrowCount(player_id)==0u,
              "SkillSystem provider retained actors after destruction");

        skill_system.Destroy();
        registry.Unregister(player_id);
        registry.Unregister(monster_id);
        std::cout<<"original M01 Combat SkillSystem execution passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
