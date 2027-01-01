#include "core/characters/player_magic_learning.h"
#include "core/characters/study_rules.h"
#include "core/characters/player.h"
#include "core/characters/magic_refund.h"
#include "core/combat/magic_window_click_handler.h"
#include "core/base/indexed_key_value_collection.h"
#include "core/base/indexed_sorted_value_arrays.h"
#include "core/objects/game_object_property_access.h"
#include "core/combat/combat_actor_status.h"
#include "core/characters/player_stat_slots.h"
#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
// Logical addresses exist only while a shared collection algorithm executes.
class Memory final : public IIndexedKeyValueCollectionRuntime, public IIndexedSortedValueArrayRuntime {
public:
    std::uint32_t ReadDword(std::uint32_t a) override { return words.at(a); }
    void WriteDword(std::uint32_t a,std::uint32_t v) override { words.at(a)=v; }
    std::uint32_t Allocate(std::uint32_t bytes) override {
        if(!bytes || bytes%4)throw std::invalid_argument("magic collection allocation");
        const auto result=next;next+=bytes+16;
        for(std::uint32_t i=0;i<bytes;i+=4)words.emplace(result+i,0);
        allocations.emplace(result,bytes);return result;
    }
    void Free(std::uint32_t a) override {
        if(!a)return;
        const auto bytes=allocations.at(a);for(std::uint32_t i=0;i<bytes;i+=4)words.erase(a+i);
        allocations.erase(a);
    }
private:
    std::uint32_t next=0x1000;
    std::map<std::uint32_t,std::uint32_t> words,allocations;
};
class Collections final {
public:
    explicit Collections(const PlayerCollections& input) {
        for(unsigned i=0;i<5;++i){
            const auto& p=input.properties[i];auto& s=pairs.slots[i];
            if(!p.empty()){s.begin=memory.Allocate(static_cast<std::uint32_t>(p.size()*8));s.end=s.capacity_end=s.begin+static_cast<std::uint32_t>(p.size()*8);
                for(std::size_t j=0;j<p.size();++j){memory.WriteDword(s.begin+static_cast<std::uint32_t>(j*8),p[j][0]);memory.WriteDword(s.begin+static_cast<std::uint32_t>(j*8+4),p[j][1]);}}
            const auto& v=input.indexed[i];auto& t=values.slots[i];
            if(!v.empty()){t.begin=memory.Allocate(static_cast<std::uint32_t>(v.size()*4));t.end=t.capacity_end=t.begin+static_cast<std::uint32_t>(v.size()*4);
                for(std::size_t j=0;j<v.size();++j)memory.WriteDword(t.begin+static_cast<std::uint32_t>(j*4),v[j]);}
        }
    }
    void Store(PlayerCollections& output) {
        for(unsigned i=0;i<5;++i){auto& p=output.properties[i];p.clear();const auto& s=pairs.slots[i];
            for(auto a=s.begin;a!=s.end;a+=8)p.push_back({memory.ReadDword(a),memory.ReadDword(a+4)});
            auto& v=output.indexed[i];v.clear();const auto& t=values.slots[i];
            for(auto a=t.begin;a!=t.end;a+=4)v.push_back(memory.ReadDword(a));}
    }
    Memory memory;IndexedKeyValueCollectionState pairs;IndexedSortedValueArrayState values;
};
class Runtime final : public MagicWindowClickRuntimeStub, public IGameObjectPropertyRuntime, public ICombatActorStatusRuntime {
public:
    Runtime(PlayerActorState& s,PlayerCollections& c,const PlayerRoleState& r,const MagicDbSkillRecord& skill)
        :state(s),collections(c),role(r),record(skill),arrays(c) {}
    std::uint32_t ButtonKey(std::uint32_t) override{return record.key;}
    std::optional<MagicDbSkillRecord> FindSkill(std::uint32_t key) override{return key==record.key?std::optional(record):std::nullopt;}
    std::uint32_t GetPlayer(std::int32_t i) override{return i==0?1u:0u;}
    std::int32_t SkillValue(std::uint32_t,std::uint32_t category,std::uint32_t key) override {
        return std::bit_cast<std::int32_t>(IndexedKeyValueCollection::GetValue(arrays.pairs,static_cast<int>(category),std::bit_cast<int>(key),arrays.memory));}
    study::Student Student()const noexcept {
        return {std::bit_cast<int>(role.words[5]),std::bit_cast<int>(state.current[55])};
    }
    std::int32_t NativeAllowance() {
        return CombatActorStatus::QueryConditionalStatus(1,Student().role,*this);
    }
    std::int32_t Available() {
        // Runtime is invocation-local: the budget gate and the click handler
        // see one quote even if the provider is stateful.
        if(!allowance)allowance=study::Allowance(Student(),NativeAllowance());
        return *allowance;
    }
    std::int32_t RemainingValue(std::uint32_t) override {
        return std::bit_cast<std::int32_t>(IndexedKeyValueCollection::RemainingValue(arrays.pairs,std::bit_cast<unsigned>(Available()),arrays.memory));}
    std::int32_t Invested(std::uint32_t category) {
        return std::bit_cast<std::int32_t>(IndexedKeyValueCollection::TotalValue(arrays.pairs,static_cast<int>(category),arrays.memory));}
    void AddSkillDelta(std::uint32_t,std::uint32_t c,std::uint32_t k,std::uint32_t n) override {
        IndexedKeyValueCollection::AddDelta(arrays.pairs,static_cast<int>(c),std::bit_cast<int>(k),n,arrays.memory);}
    void UpdatePlayerCollection(std::uint32_t,std::uint32_t c,std::uint32_t n) override {
        GameObjectPropertyState object;std::copy(state.base.begin(),state.base.end(),object.words.begin()+1);
        std::copy(state.current.begin(),state.current.end(),object.words.begin()+85);property=&object;
        (void)GameObjectPropertyAccess::AdjustIndexed(object,1,c,n,*this);property=nullptr;
        std::copy_n(object.words.begin()+85,84,state.current.begin());}
    std::uint32_t PlayerStatBase(std::uint32_t,std::uint32_t c) override{return state.base.at(31+c);}
    void SetPlayerStat(std::uint32_t,std::uint32_t c,std::uint32_t value) override {
        PlayerStatSlots slots;for(unsigned i=0;i<5;++i)(void)slots.Set(i,std::bit_cast<int>(state.base[31+i]));
        (void)slots.Set(static_cast<int>(c),std::bit_cast<int>(value));
        for(unsigned i=0;i<5;++i)state.base[31+i]=std::bit_cast<unsigned>(slots.At(i));}
    void InsertLearnedSkill(std::uint32_t,std::uint32_t c,std::uint32_t key) override {
        (void)IndexedSortedValueArrays::InsertUnique(arrays.values,static_cast<int>(c),std::bit_cast<int>(key),arrays.memory);learned=true;}
    void ShowCastDialog(bool,std::uint32_t&,std::uint32_t) override {throw std::logic_error("magic cast dialog is not bound");}
    std::uint32_t CallGetter(std::uint32_t,std::uint32_t slot,std::uint32_t,std::uint32_t i) override {
        if(!property || slot!=0x1c)throw std::logic_error("magic property getter");
        return GameObjectPropertyAccess::GetIndexed116(*property,i);}
    std::uint32_t CallSetter(std::uint32_t,std::uint32_t slot,std::uint32_t,std::uint32_t i,std::uint32_t v) override {
        if(!property || slot!=0x20)throw std::logic_error("magic property setter");
        return GameObjectPropertyAccess::SetIndexed116(*property,i,v);}
    void NotifyHealthStatus(std::uint32_t) override {throw std::logic_error("magic health notification");}
    std::int32_t Query(std::uint32_t,std::uint32_t) override {throw std::logic_error("magic scalar query");}
    std::int32_t Set(std::uint32_t,std::uint32_t,std::int32_t) override {throw std::logic_error("magic scalar setter");}
    std::int32_t QueryIndexed(std::uint32_t,std::uint32_t slot,std::uint32_t i) override {
        if(slot!=0x34 || i!=4)throw std::logic_error("magic level query");
        return std::bit_cast<int>(state.current[55]);}
    void Store(){arrays.Store(collections);}
    PlayerActorState& state;PlayerCollections& collections;const PlayerRoleState& role;const MagicDbSkillRecord& record;
    Collections arrays;GameObjectPropertyState* property{};bool learned{};
    std::optional<std::int32_t> allowance;
};
}
std::int32_t PlayerMagicLearning::Remaining(std::uint32_t index) const {
    if(!players_.prepared_ || index>=players_.slots_.size())throw std::logic_error("magic player unavailable");
    const auto& source=players_.slots_[index].combat_source;auto state=source.State();auto collections=source.Collections();
    MagicDbSkillRecord unused;Runtime runtime(state,collections,source.Role(),unused);return runtime.RemainingValue(1);
}
PlayerMagicPoints PlayerMagicLearning::Points(std::uint32_t index,std::uint32_t category) const {
    if(!players_.prepared_ || index>=players_.slots_.size() || category>=5)
        throw std::invalid_argument("invalid magic points query");
    const auto& source=players_.slots_[index].combat_source;
    auto state=source.State();auto collections=source.Collections();
    MagicDbSkillRecord unused;Runtime runtime(state,collections,source.Role(),unused);
    return {runtime.Available(),runtime.RemainingValue(1),runtime.Invested(category)};
}
bool PlayerMagicLearning::Refund(std::uint32_t index,unsigned schools) {
    if(!players_.prepared_ || index>=players_.slots_.size() || !schools || (schools&~31u))return false;
    auto& slot=players_.slots_[index];
    if(!slot.inventory_enabled)return false;
    auto state=slot.combat_source.State();
    auto collections=slot.combat_source.Collections();
    auto progress=slot.progress;
    for(unsigned i=0;i<5;++i)if(schools&(1u<<i)){
        const auto paid=state.base[31+i],effective=state.current[31+i];
        auto& ledger=collections.properties[i];
        auto& spells=collections.indexed[i];
        if(paid>500 || effective>0x7fffffffu || effective<paid || ledger.size()>64 || spells.size()>64 ||
           std::any_of(ledger.begin(),ledger.end(),[](const auto& row){return row[1]>50;}))return false;
        // Available points are derived from the spending ledger. Equipment
        // contributes to the effective element, never to this base counter.
        ledger.clear();spells.clear();
        progress.base.elements[i]=state.base[31+i]=0;
        progress.effective.elements[i]=state.current[31+i]=effective-paid;
    }
    auto role=slot.combat_source.Role();
    slot.combat_source.ApplyCombatState(std::move(state),std::move(role),std::move(collections));
    slot.progress=std::move(progress);
    return true;
}
bool PlayerMagicLearning::RefundInvestments(std::uint32_t index,unsigned schools,
                                              std::span<const MagicDbSkillRecord> catalog) {
    if(!players_.prepared_ || index>=players_.slots_.size())return false;
    auto& slot=players_.slots_[index];
    if(!slot.inventory_enabled)return false;
    auto state=slot.combat_source.State();
    auto lists=slot.combat_source.Collections();
    auto role=slot.combat_source.Role();
    PlayerCollections empty;
    MagicDbSkillRecord unused;
    Runtime query(state,empty,role,unused);
    MagicRefundPlan plan;
    // A tighter policy must not invalidate points earned before it was
    // enabled. Still validate every actual paid amount against the live DB.
    const auto original=query.NativeAllowance();
    const auto ceiling=std::max(original,study::Allowance(query.Student(),original));
    if(!plan.prepare(schools,ceiling,state,lists,catalog))return false;
    plan.apply(state,lists);
    auto progress=slot.progress;
    for(unsigned i=0;i<5;++i)if(plan.paid[i]){
        progress.base.elements[i]=state.base[31+i];
        progress.effective.elements[i]=state.current[31+i];
    }
    slot.combat_source.ApplyCombatState(std::move(state),std::move(role),std::move(lists));
    slot.progress=std::move(progress);
    return true;
}
bool PlayerMagicLearning::Learn(std::uint32_t index,const MagicDbSkillRecord& record) {
    if(!players_.prepared_ || index>=players_.slots_.size() || record.category>=5 || !record.key || std::bit_cast<std::int32_t>(record.threshold_3c)<=0)
        throw std::invalid_argument("invalid magic learning request");
    auto& slot=players_.slots_[index];auto state=slot.combat_source.State();auto collections=slot.combat_source.Collections();
    auto role=slot.combat_source.Role();Runtime runtime(state,collections,role,record);
    if(mods::rules::bound(study::api)){
        const auto paid=runtime.SkillValue(1,record.category,record.key);
        const auto cost=std::bit_cast<int>(record.threshold_3c);
        if(paid<cost){
            const PlayerMagicPoints points{runtime.Available(),runtime.RemainingValue(1),runtime.Invested(record.category)};
            const bool native=points.remaining>=cost && points.invested>=std::bit_cast<int>(record.minimum_total_40);
            if(!study::Admission(runtime.Student(),record,paid,points,native))return false;
        }
    }
    MagicWindowState window;window.slot_order[0]=record.category;MagicWindowPanelState panel;
    for(unsigned i=0;i<6;++i)panel.At(0xf0+4*i)=i+1;
    (void)MagicWindowClickHandler::Handle(1,1,window,panel,runtime);
    if(!runtime.learned)return false;
    runtime.Store();auto progress=slot.progress;
    for(unsigned i=0;i<5;++i){progress.base.elements[i]=state.base[31+i];progress.effective.elements[i]=state.current[31+i];}
    slot.combat_source.ApplyCombatState(std::move(state),std::move(role),std::move(collections));slot.progress=std::move(progress);
    return true;
}
}
