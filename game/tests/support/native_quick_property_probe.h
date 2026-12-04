#pragma once
#include "core/combat/native_combat_property_domain.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_system_image.h"
#include "core/inventory/native_inventory_session.h"
#include "core/combat/native_skill_record_catalog.h"
#include "core/combat/combat_use_property_sequence_task.h"
#include "core/combat/combat_end_action_task.h"
#include "native_combat_property_probe.h"
#include <bit>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::test {
// Explicit component fixture on actual normal-battle actors. Stock and HP/MP
// operands are local to the private installation; no natural Quick claim.
inline void VerifyNativeQuickProperty(NativeCombatPropertyDomain& domain,
    NativeCombatActorSkillRuntime& source,NativeInventorySession& inventory,
    NativeSkillRecordCatalog& catalog,NativeCombatSystemImage& image,
    const std::filesystem::path& output){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
    check(!image.Mode()&&image.State()>=2u&&image.State()<=5u&&!domain.Count(),"Quick Property fixture requires idle actual normal battle domain");
    const auto record=inventory.PropertyAddress(FindNativeCombatPropertyForUi(inventory,catalog));
    check(record!=0u,"original single-target9118 recovery record exists");
    const auto id=word(record),stock=inventory.ItemCount(id);
    const auto hp=source.CurrentStat(7u),mp=source.CurrentStat(9u);
    struct Restore {
        NativeCombatSystemImage& image;NativeCombatActorSkillRuntime& source;NativeInventorySession& inventory;
        unsigned id,stock;int hp,mp;
        ~Restore(){image.Mode()=0u;(void)source.SetCurrentStat(7u,hp);(void)source.SetCurrentStat(9u,mp);
            const auto now=inventory.ItemCount(id);if(now>stock)(void)inventory.RemoveItem(id,now-stock);}
    } restore{image,source,inventory,id,stock,hp,mp};
    (void)inventory.AddItem(id,1);(void)source.SetCurrentStat(7u,1);(void)source.SetCurrentStat(9u,1);
    const auto allocations=domain.OwnedAllocations(),texts=domain.OwnedTexts(),subscriptions=domain.Subscriptions();
    image.Mode()=1u;
    auto task=domain.Create(record,source.ActorAddress());
    check(task&&word(task)==QuickUsePropertySequenceTask::kVtable,"actual factory selects QuickUseProperty");
    domain.Cancel(task);
    check(inventory.ItemCount(id)==stock+1u&&!domain.Count(),"cancel before preparation consumes no stock");
    task=domain.Create(record,source.ActorAddress());
    unsigned ticks{},parents{};
    try{
        while(task){
            check(domain.Owns(task)&&++parents<=2u,"quick Property successor belongs to actual domain");
            check(word(task)==(parents==1u?QuickUsePropertySequenceTask::kVtable:CombatEndActionTask::kVtable),"Quick Property then EndAction order");
            domain.Prepare(task);domain.BeginWaiting(task);
            while(!domain.Ready(task)){check(++ticks<50u,"standalone Property completes without animation messages");domain.Update(task,.017f);}
            const auto next=domain.ResultEvent(task);
            bool rejected{};try{(void)domain.ResultEvent(task);}catch(const std::logic_error&){rejected=true;}
            check(rejected,"Quick Property successor transfers once");
            domain.Cancel(task);task=next;
        }
    }catch(...){if(task&&domain.Owns(task))domain.Cancel(task);throw;}
    check(parents==2u&&inventory.ItemCount(id)==stock,"Quick Property consumes exactly one item");
    const auto healed_hp=source.CurrentStat(7u),healed_mp=source.CurrentStat(9u);
    check(healed_hp>1||healed_mp>1,"actual attached skill restores actual Player HP/MP");
    check(!domain.Count()&&domain.OwnedAllocations()==allocations&&domain.OwnedTexts()==texts&&domain.Subscriptions()==subscriptions,
          "Quick Property parent/child/containers/name and subscriptions retire");
    std::ofstream report(output/"quick-property-parent.json");
    report<<"{\"status\":\"passed\",\"direct_mode_stock_stats_fixture\":true,\"property_id\":"<<id
        <<",\"stock_before\":"<<stock<<",\"stock_after\":"<<inventory.ItemCount(id)
        <<",\"hp_after\":"<<healed_hp<<",\"mp_after\":"<<healed_mp<<",\"gom_ticks\":"<<ticks
        <<",\"parents\":"<<parents<<",\"cancel_preserved_stock\":true,\"ownership_retired\":true,\"actual_quick_combat\":false}";
    check(bool(report),"Quick Property evidence written");
}
}
