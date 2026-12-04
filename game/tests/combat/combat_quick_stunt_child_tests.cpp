#include "core/combat/combat_quick_stunt_child.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include <stdexcept>
#include <vector>
using namespace pal4::portable;
int main(int argc,char** argv){
    if(argc!=2)throw std::invalid_argument("original game data path required");
    const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(argv[1]));
    const auto original_group=CombatStuntEffectRecord::FromOriginal(data.stunt.at(15002));
    if(original_group.target_kind!=3u || original_group.attached_skill!=7607u || original_group.rage_cost!=10u)
        throw std::logic_error("original monster Stunt15002 group record changed");
    auto record=CombatStuntEffectRecord::FromOriginal(data.stunt.at(15001));
    record.money_cost=17;record.item_ids[0]=3006;record.item_counts[0]=2;record.target_kind=3;
    CombatMonsterModel a(data,2552,0),b(data,2501,1),c(data,2501,2);CombatActorRegistry actors;
    auto source=actors.Register(a),target=actors.Register(b),other=actors.Register(c);
    int stat{},money{},items{},hits{},skills{},notifies{};
    CombatStuntEffectServices s;
    s.notify_stunt=[&](auto x,auto id,auto y){if(x!=source||id!=record.id||y!=target)throw std::logic_error("notify operands");++notifies;};
    s.change_stat=[&](auto x,auto field,auto delta){if(x!=source||field!=8)throw std::logic_error("stat operands");stat+=delta;};
    s.change_money=[&](auto x,auto delta){if(x!=source)throw std::logic_error("money owner");money+=delta;};
    s.change_item=[&](auto x,auto id,auto delta){if(x!=source||id!=3006)throw std::logic_error("item operands");items+=delta;return 1u;};
    s.group_scale=[](){return 0.5f;};s.same_stage=[&](auto x){if(x!=target)throw std::logic_error("target stage");return std::vector<std::uint32_t>{target,other};};
    s.eligible=[&](auto x){return x==other;};s.allows_action=[](auto,auto){return true;};s.ready=[](auto){return true;};
    s.notify_hit=[&](auto x,auto y,auto id){if(x!=other||y!=source||id!=record.id)throw std::logic_error("group hit");++hits;};
    s.trigger_skill=[&](auto x,auto id,auto y){if(x!=source||id!=record.attached_skill||y!=other)throw std::logic_error("skill operands");++skills;};
    s.set_state12=[](auto,auto){return 1u;};s.set_state_one=[](auto){return 1u;};
    {CombatQuickStuntChild child(actors,s,0x3100,0x4100,record,source,target);child.Start();
     if(notifies!=1||stat!=-static_cast<int>(record.rage_cost)||money!=-17||items!=-2||hits!=1||skills!=1)throw std::logic_error("Quick Stunt costs or group dispatch");
     bool rejected=false;try{child.Start();}catch(const std::logic_error&){rejected=true;}if(!rejected)throw std::logic_error("Quick Stunt repeated");child.Close();}
    const auto previous_stat=stat;
    record=CombatStuntEffectRecord::FromOriginal(data.stunt.at(15057));
    if(record.target_kind!=4 || record.attached_skill!=7622 || record.rage_cost!=10 || record.money_cost)
        throw std::logic_error("original 2552 Stunt15057 record changed");
    const auto formulas=CombatFormulaCatalog::ReadFromGameData(argv[1]);
    s.group_scale=[&]{return formulas.FloatAt(26u);};
    unsigned state12{};
    s.set_state12=[&](auto victim,auto attacker){
        if(victim!=other || attacker!=source)throw std::logic_error("enemy group status owner");
        ++state12;return 1u;
    };
    s.set_state_one=[](auto)->std::uint32_t{throw std::logic_error("enemy group used ally state path");};
    {
        CombatStuntEffect impact(actors,s);
        impact.Begin(record,source,target);
        (void)impact.Prepare();
        (void)impact.Impact();
        if(impact.Scale()!=formulas.FloatAt(26u) || state12!=1 || hits!=2 || skills!=2 || notifies!=2 ||
           stat!=previous_stat-10 || money!=-17 || items!=-2)
            throw std::logic_error("Stunt15057 group scale, eligibility or state12");
        const auto paid=stat;
        (void)impact.ImpactTarget(other);
        if(impact.Scale()!=1.f || state12!=2 || hits!=3 || skills!=3 || notifies!=2 || stat!=paid)
            throw std::logic_error("per-target effect impact did not preserve single cast cost");
        impact.Close();
    }
    if(actors.BorrowCount(source)||actors.BorrowCount(target))throw std::logic_error("Quick Stunt leases remain");
    actors.Unregister(other);actors.Unregister(target);actors.Unregister(source);
}
