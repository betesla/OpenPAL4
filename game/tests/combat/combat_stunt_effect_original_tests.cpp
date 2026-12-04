#include "core/combat/combat_stunt_effect.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include "core/combat/stunt_task.h"
#include <stdexcept>
#include <string>
#include <vector>
using namespace pal4::portable;
int main(int argc,char** argv){
    if(argc!=2)throw std::invalid_argument("original game data path required");
    const auto db=ReadOriginalDatabasePackage(argv[1]);const auto data=ReadOriginalCombatData(db);
    const auto record=CombatStuntEffectRecord::FromOriginal(data.stunt.at(15001));
    if(record.id!=15001u || record.attached_skill!=17057u || record.rage_cost!=10u || record.money_cost || record.target_kind!=2u)throw std::logic_error("original Stunt record mismatch");
    CombatMonsterModel first(data,2501,0),second(data,2501,1);CombatActorRegistry actors;
    const auto source=actors.Register(first),target=actors.Register(second);std::vector<std::string> order;
    CombatStuntEffectServices services;
    services.notify_stunt=[&](auto a,auto id,auto t){if(a!=source || id!=record.id || t!=target)throw std::logic_error("Stunt notification operands");order.emplace_back("notify");};
    services.change_stat=[&](auto a,auto field,auto delta){if(a!=source || field!=8u || delta!=-10)throw std::logic_error("Stunt cost operands");order.emplace_back("cost");};
    services.change_money=[](auto,auto){throw std::logic_error("unexpected Stunt money cost");};
    services.change_item=[](auto,auto,auto)->std::uint32_t{throw std::logic_error("unexpected Stunt item cost");};
    services.group_scale=[](){return 0.5f;};services.same_stage=[&](auto){return std::vector<std::uint32_t>{target};};
    services.eligible=[](auto){return true;};services.allows_action=[](auto,auto mode){return mode==2u;};services.ready=[](auto){return true;};
    services.notify_hit=[&](auto t,auto a,auto id){if(t!=target || a!=source || id!=15001u)throw std::logic_error("Stunt hit operands");order.emplace_back("hit");};
    services.trigger_skill=[&](auto a,auto skill,auto t){if(a!=source || skill!=17057u || t!=target)throw std::logic_error("Stunt skill operands");order.emplace_back("skill");};
    services.set_state12=[&](auto t,auto a){if(t!=target || a!=source)throw std::logic_error("Stunt state operands");order.emplace_back("state12");return 1u;};
    services.set_state_one=[](auto)->std::uint32_t{throw std::logic_error("unexpected Stunt state one");};
    CombatStuntEffect effect(actors,std::move(services));effect.Begin(record,source,target);effect.BindEmbedded(0x3100u,0x4100u);
    (void)effect.Prepare();if(order!=std::vector<std::string>{"notify","cost"})throw std::logic_error("Stunt prepare order");
    (void)pal4::StuntTask::HandleActorInternal(0x3100u,0x80000000u+target*0x1000u,effect.EmbeddedRuntime());if(order!=std::vector<std::string>{"notify","cost","hit","skill","state12"})throw std::logic_error("Stunt impact order");
    effect.Close();if(actors.BorrowCount(source) || actors.BorrowCount(target))throw std::logic_error("Stunt leases remain");actors.Unregister(target);actors.Unregister(source);
}
