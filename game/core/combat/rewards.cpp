#include "core/combat/rewards.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/inventory/inventory.h"
#include "core/resources/original_database.h"
#include "core/characters/player_equipment.h"
#include "core/session/system_ui.h"
#include "core/combat/combat_reward_processor.h"
#include "core/combat/combat_reward_record_layout.h"
#include "core/session/game_data_role_database.h"
#include "core/combat/native_skill_numeric.h"
#include "core/base/random_number_generator.h"
#include <bit>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
class Runtime final:public pal4::ICombatRewardProcessingRuntime {
    static constexpr std::uint32_t destination=0x10000000u,source=0x11000000u,scratch=0x12000000u,
        actor_base=0x30000000u,item_base=0x40000000u,node_base=0x50000000u,stride=0x1000u,iterator=1u,learned_token=2u;
    ChapterCombatReport output{},input,temporary{};ChapterCombatSystemOwner& system;CombatStartOwner& start;
    CombatSkillSystemOwner& skills;const CombatFormulaCatalog& formulas;GameDataEntries& game;Inventory& inventory;
    PlayerEquipment& equipment;const EquipmentCatalog& equipment_catalog;const OriginalDatabaseCatalogs& database;
    IChapterCombatRewardGrowth& growth;CombatActorStateQueries queries;std::vector<ChapterCombatRewardItem> items;
    std::vector<pal4::GameDataUpgradeRecordView> upgrades;std::vector<std::uint32_t> learned;
    struct Node{unsigned report{},tree{};std::int32_t key{};};std::map<std::uint32_t,Node> nodes;
    std::uint32_t next_node{};std::size_t cursor{};bool iterating{},learning{};
    ChapterCombatReport& Report(unsigned i){if(i==0)return output;if(i==1)return input;if(i==2)return temporary;throw std::invalid_argument("Combat reward report");}
    std::uint32_t Base(unsigned i)const{return i==0?destination:i==1?source:scratch;}
    unsigned ReportIndex(std::uint32_t a)const{for(unsigned i=0;i<3u;++i)if(a>=Base(i) && a<Base(i)+212u)return i;throw std::out_of_range("Combat reward field");}
    std::pair<unsigned,unsigned> Tree(std::uint32_t a)const{
        for(unsigned i=0;i<3u;++i)for(unsigned t=0;t<2u;++t)if(a==Base(i)+20u+t*16u)return {i,t};
        throw std::invalid_argument("Combat reward tree");
    }
    std::pair<unsigned,unsigned> Record(std::uint32_t a)const{
        for(unsigned i=0;i<3u;++i)for(unsigned n=0;n<4u;++n)if(a==Base(i)+52u+n*40u)return {i,n};
        throw std::invalid_argument("Combat reward record");
    }
    std::uint32_t NodeFor(unsigned report,unsigned tree,std::int32_t key){
        for(const auto& [id,n]:nodes)if(n.report==report && n.tree==tree && n.key==key)return id;
        if(next_node>=0x7fffffu)throw std::overflow_error("Combat reward nodes");
        const auto id=node_base+(++next_node)*0x20u;nodes.emplace(id,Node{report,tree,key});return id;
    }
    std::uint32_t ActorAddress(std::uint32_t id)const{if(!id || id>0x1ffffu)throw std::out_of_range("Combat reward actor");return actor_base+id*stride;}
    std::uint32_t ActorId(std::uint32_t address)const{if(address<actor_base || (address-actor_base)%stride)throw std::invalid_argument("Combat reward actor address");return (address-actor_base)/stride;}
    CombatPlayerModel& Player(std::uint32_t address){return start.Registry().Player(ActorId(address));}
public:
    Runtime(ChapterCombatReport report,ChapterCombatSystemOwner& s,CombatStartOwner& b,CombatSkillSystemOwner& k,
        const CombatFormulaCatalog& f,GameDataEntries& g,Inventory& inv,PlayerRoster& party,PlayerEquipment& equip,
        const EquipmentCatalog& ec,const OriginalDatabaseCatalogs& db,std::span<const UpgradeRecord> rows,IChapterCombatRewardGrowth& grow,
        CombatSkillExecution& execution)
        :input(std::move(report)),system(s),start(b),skills(k),formulas(f),game(g),inventory(inv),equipment(equip),equipment_catalog(ec),database(db),growth(grow),queries(execution),items(ReadChapterCombatRewardItems(db)){
        if(!skills.IsConstructed() || !execution.Uses(start.Registry(),skills) || !start.OwnsPlayers(party) || !equipment.OwnsRoster(party))throw std::invalid_argument("Combat rewards require live matching owners");
        for(const auto& item:items)if(!inventory.HasDefinition(item.id))throw std::invalid_argument("Combat reward inventory catalog mismatch");
        if(rows.empty())throw std::invalid_argument("Combat rewards require original UpgradeData");
        upgrades.reserve(rows.size());for(const auto& row:rows){
            const auto id=static_cast<std::uint32_t>(upgrades.size()+1u);
            upgrades.push_back({id,row.role_id,std::bit_cast<std::int32_t>(row.level),std::bit_cast<std::int32_t>(row.experience)});
        }
    }
    ChapterCombatReport Run(){(void)pal4::CombatRewardProcessor::Process(destination,source,scratch,*this);return std::move(output);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>=node_base && (a-node_base)%0x20u>=12u && (a-node_base)%0x20u<=16u){
            const auto base=a-(a-node_base)%0x20u;const auto& n=nodes.at(base);
            return a-base==12u?std::bit_cast<std::uint32_t>(n.key):Report(n.report).items[n.tree].at(n.key);
        }
        if(a>=item_base && a<node_base){const auto offset=a-item_base,index=offset/0x100u,field=offset%0x100u;
            if(index>=items.size())throw std::out_of_range("Combat reward item");
            if(field==0u)return items[index].id;
            if(field==152u)return items[index].prize_level;
            throw std::out_of_range("Combat reward item field");}
        if(a>=actor_base && a<item_base){const auto offset=a-actor_base;const auto id=offset/stride,field=offset%stride;
            if(field==1192u)return start.Registry().Player(id).RoleData().words[4];
            throw std::out_of_range("Combat reward actor field");}
        const auto index=ReportIndex(a),offset=a-Base(index);return Report(index).Word(offset);
    }
    std::int32_t ReadInt(std::uint32_t a)override{return std::bit_cast<std::int32_t>(ReadWord(a));}
    void WriteWord(std::uint32_t a,std::uint32_t value)override{
        if(a>=node_base && (a-node_base)%0x20u==16u){const auto& n=nodes.at(a-16u);Report(n.report).items[n.tree].at(n.key)=value;return;}
        const auto i=ReportIndex(a),offset=a-Base(i);if(offset%4u)throw std::invalid_argument("Combat reward word alignment");Report(i).words[offset/4u]=value;
    }
    void WriteByte(std::uint32_t a,std::uint8_t value)override{
        const auto i=ReportIndex(a),offset=a-Base(i),shift=(offset%4u)*8u;auto& word=Report(i).words[offset/4u];
        word=(word&~(0xffu<<shift))|(static_cast<std::uint32_t>(value)<<shift);
    }
    void CopyTree(std::uint32_t to,std::uint32_t from)override{const auto [d,dt]=Tree(to);const auto [s,st]=Tree(from);Report(d).items[dt]=Report(s).items[st];}
    void CopyReward(std::uint32_t to,std::uint32_t from)override{const auto [d,di]=Record(to);const auto [s,si]=Record(from);
        for(unsigned i=0;i<10u;++i)Report(d).words[13u+di*10u+i]=Report(s).words[13u+si*10u+i];
        Report(d).learned[di]=Report(s).learned[si];}
    void CopyResult(std::uint32_t to,std::uint32_t from)override{if(to!=destination || from!=scratch)throw std::invalid_argument("Combat reward result copy");output=temporary;}
    void DestroyReport(std::uint32_t a)override{if(a==source)input={};else if(a==scratch)temporary={};else throw std::invalid_argument("Combat reward report release");}
    void DestroyPartialReport(std::uint32_t a,std::uint32_t trees,std::uint32_t records)override{if(trees>2u || records>4u)throw std::invalid_argument("Combat reward partial release");DestroyReport(a);}
    std::uint32_t GetGameCounter(std::uint32_t i)override{const auto value=game.Get(i);if(!value)throw std::logic_error("Combat reward game counter unavailable");return *value;}
    void SetGameCounter(std::uint32_t i,std::uint32_t value)override{game.Set(i,value);}
    std::uint32_t ItemCount()override{return static_cast<std::uint32_t>(items.size());}
    std::uint32_t ItemAt(std::uint32_t i)override{if(i>=items.size() || i>=0xfffffu)throw std::out_of_range("Combat reward item index");return item_base+i*0x100u;}
    std::uint32_t ItemId(std::uint32_t id)override{return ReadWord(id);}
    std::uint32_t RandomNumber()override{return skills.Random().Next();}
    std::int32_t FloatToInt(double v)override{return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(pal4::TruncateSkillFloat(v)));}
    std::uint32_t FindOrInsertReward(std::uint32_t tree,std::uint32_t id)override{const auto [r,t]=Tree(tree);const auto key=std::bit_cast<std::int32_t>(id);Report(r).items[t].try_emplace(key,0u);return NodeFor(r,t,key);}
    void UpdateInventoryCounter(std::uint32_t v)override{(void)inventory.AdjustMoney(std::bit_cast<std::int32_t>(v));}
    std::uint32_t TreeFirst(std::uint32_t tree)override{const auto [r,t]=Tree(tree);const auto& values=Report(r).items[t];return values.empty()?0u:NodeFor(r,t,values.begin()->first);}
    std::uint32_t TreeEnd(std::uint32_t tree)override{(void)Tree(tree);return 0u;}
    std::uint32_t TreeNext(std::uint32_t node)override{const auto& n=nodes.at(node);const auto& values=Report(n.report).items[n.tree];const auto next=values.upper_bound(n.key);return next==values.end()?0u:NodeFor(n.report,n.tree,next->first);}
    bool IsInventoryItem(std::uint32_t id)override{return database.properties.contains(id);}
    bool IsCollectionItem(std::uint32_t id)override{return equipment_catalog.definitions.contains(id);}
    void AddInventoryItem(std::uint32_t id,std::int32_t count)override{inventory.Add(id,count);}
    void AddCollectionItem(std::uint32_t id)override{if(!equipment.Acquire(id))throw std::logic_error("Combat equipment reward unavailable");}
    std::uint32_t FirstPlayerIterator()override{if(iterating)throw std::logic_error("Combat reward iterator reentered");iterating=true;cursor=0;return iterator;}
    bool IteratorDone(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Combat reward iterator");return cursor>=start.Roster().BaseCount();}
    std::uint32_t IteratorActor(std::uint32_t i)override{if(IteratorDone(i))throw std::out_of_range("Combat reward iterator end");return ActorAddress(start.Roster().Players()[cursor].actor);}
    void AdvanceIterator(std::uint32_t i)override{if(IteratorDone(i))throw std::out_of_range("Combat reward iterator end");++cursor;}
    void DestroyIterator(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Combat reward iterator release");iterating=false;cursor=0;}
    bool ActorReady(std::uint32_t actor)override{const auto id=ActorId(actor),state=start.ManagerEvents().ActionState(id);return (state==1u || state==2u || state==5u) && queries.SecondaryState(id)!=3u;}
    bool CombatInactive()override{return system.ReadByte(system.Token()+516u)!=0u;}
    bool IsFocusActor(std::uint32_t actor)override{return ActorId(actor)==growth.FocusActor();}
    float ExperienceFactor(std::uint32_t i)override{return formulas.FloatAt(static_cast<std::int32_t>(i));}
    bool ActorStateThree(std::uint32_t actor)override{return queries.SecondaryState(ActorId(actor))==3u;}
    std::int32_t ActorMetric(std::uint32_t actor,std::uint32_t index)override{return Player(actor).CurrentStat(index);}
    void ApplyExperience(std::uint32_t actor,std::int32_t amount)override{(void)Player(actor).AddCurrentStat(5u,amount);}
    std::int32_t IndexedExperience(std::uint32_t actor)override{return Player(actor).IndexedStat(5u);}
    void SetIndexedExperience(std::uint32_t actor,std::int32_t value)override{Player(actor).SetIndexedStat(5u,value);}
    std::int32_t NextLevel(std::uint32_t actor,std::int32_t experience)override{
        const auto id=pal4::GameDataUpgradeSelector::FindNextRecord(upgrades,Player(actor).RoleId(),experience);
        return id?upgrades.at(id-1u).level:0;
    }
    void SetActorLevel(std::uint32_t actor,std::int32_t level)override{(void)Player(actor).SetCurrentStat(4u,level);}
    void UpdateActorState(std::uint32_t actor)override{growth.UpdatePlayerGrowth(ActorId(actor));}
    std::uint32_t BuildMatchingRecords(std::uint32_t actor)override{if(learning)throw std::logic_error("Combat learned records already borrowed");learned=growth.LearnPlayerStunts(ActorId(actor));learning=true;return learned_token;}
    void CopyMatchingRecords(std::uint32_t record,std::uint32_t token)override{if(!learning || token!=learned_token)throw std::invalid_argument("Combat learned records");const auto [r,i]=Record(record);Report(r).learned[i]=learned;}
    void ReleaseMatchingRecords(std::uint32_t token)override{if(!learning || token!=learned_token)throw std::invalid_argument("Combat learned release");learned.clear();learning=false;}
};
}
ChapterCombatReport ProcessChapterCombatRewards(ChapterCombatReport source_report,ChapterCombatSystemOwner& system,CombatStartOwner& start,
    CombatSkillSystemOwner& skills,CombatSkillExecution& execution,const CombatFormulaCatalog& formulas,GameDataEntries& game,Inventory& inventory,PlayerRoster& party,
    PlayerEquipment& equipment,const EquipmentCatalog& equipment_catalog,const OriginalDatabaseCatalogs& database,
    std::span<const UpgradeRecord> upgrades,IChapterCombatRewardGrowth& growth){
    // The host's extension transaction owns any rewards. Do not run base
    // counters, loot, growth or item discovery for a detached challenge.
    if(start.Roster().TemporaryParty()) {
        // The ending UI computes gained experience from the previous value.
        // Zero-filled records would fabricate an entire level-up sequence.
        ChapterCombatReport result;
        result.words[1]=source_report.words[1];
        result.words[2]=source_report.words[2];
        using Record=pal4::CombatRewardRecordLayout;
        for(const auto& member:start.Roster().Players()) {
            if(member.source_index>=4)continue;
            const auto offset=52u+member.source_index*Record::kBytes;
            const auto level=static_cast<std::uint32_t>(member.model->CurrentStat(4u));
            const auto experience=static_cast<std::uint32_t>(member.model->CurrentStat(5u));
            const auto set=[&](auto field,auto value){result.words.at((offset+field)/4u)=value;};
            set(Record::kPreviousLevel,level);set(Record::kTargetLevel,level);
            set(Record::kPreviousExperience,experience);set(Record::kUpdatedExperience,experience);
            set(Record::kActive,1u);
        }
        return result;
    }
    Runtime runtime(std::move(source_report),system,start,skills,formulas,game,inventory,party,equipment,equipment_catalog,database,upgrades,growth,execution);
    return runtime.Run();
}
}
