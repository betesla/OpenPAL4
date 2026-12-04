#include "core/combat/report.h"
#include "core/combat/game_stats.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/resources/original_database.h"
#include "core/combat/combat_report_preparer.h"
#include "core/combat/combat_result_data_lifecycle.h"
#include "core/combat/native_skill_numeric.h"
#include "core/base/random_number_generator.h"
#include <bit>
#include <limits>
#include <stdexcept>
#include <string>

namespace pal4::portable {
std::vector<ChapterCombatRewardItem> ReadChapterCombatRewardItems(const OriginalDatabaseCatalogs& catalogs){
    const auto& table=catalogs.property_table;std::size_t id=table.fields.size(),level=id;
    for(std::size_t i=0;i<table.fields.size();++i){
        if(table.fields[i].name=="ID" && table.fields[i].type==1u)id=i;
        if(table.fields[i].name=="PRIZE_LEVEL" && table.fields[i].type==1u)level=i;
    }
    if(id==table.fields.size() || level==table.fields.size() || table.rows.empty())throw std::invalid_argument("Combat reward Property table is incomplete");
    std::vector<ChapterCombatRewardItem> result;result.reserve(table.rows.size());
    for(const auto& row:table.rows){
        if(row.size()!=table.fields.size())throw std::invalid_argument("Combat reward Property row size");
        const auto* key=std::get_if<std::uint32_t>(&row[id]);const auto* value=std::get_if<std::uint32_t>(&row[level]);
        if(!key || !value || !catalogs.properties.contains(*key))throw std::invalid_argument("Combat reward Property row identity");
        result.push_back({*key,*value});
    }
    return result;
}
std::uint32_t ChapterCombatReport::Word(std::uint32_t offset)const{
    if(offset>=212u || offset%4u)throw std::out_of_range("Combat report field");
    return words[offset/4u];
}
void ChapterCombatReport::SetResult(std::uint32_t result){words[4]=result;}
namespace {
class Runtime final:public pal4::ICombatReportRuntime,public pal4::ICombatResultFieldRuntime {
    static constexpr std::uint32_t dest=0x10000000u,scratch=0x11000000u,actor_base=0x30000000u,
        stride=0x1000u,node_base=0x60000000u,iterator=1u;
    ChapterCombatSystemOwner& system;ChapterCombatGameStats& stats;CombatStartOwner& start;CombatSkillSystemOwner& skills;
    ChapterCombatReport output{},temporary{};std::size_t cursor{};bool iterating{};
    struct Node{unsigned tree;std::int32_t item;};std::map<std::uint32_t,Node> nodes;std::uint32_t next_node{};
    ChapterCombatReport& Report(std::uint32_t a){if(a==dest)return output;if(a==scratch)return temporary;throw std::invalid_argument("foreign Combat report");}
    ChapterCombatReport* Owning(std::uint32_t a){if(a>=dest && a<dest+212u)return &output;if(a>=scratch && a<scratch+212u)return &temporary;return nullptr;}
    std::uint32_t Offset(std::uint32_t a,const ChapterCombatReport& r)const{return a-(&r==&output?dest:scratch);}
    std::uint32_t ActorAddress(std::uint32_t id)const{
        if(!id || id>(std::numeric_limits<std::uint32_t>::max()-actor_base-0x400u)/stride)throw std::overflow_error("Combat report actor identity");
        return actor_base+id*stride;
    }
    std::uint32_t ActorId(std::uint32_t a)const{if(a<actor_base || (a-actor_base)%stride)throw std::invalid_argument("Combat report actor");return (a-actor_base)/stride;}
    std::uint32_t Field(const OriginalCombatRecord& data,const std::string& name)const{
        const auto* value=data.Find(name);if(!value)throw std::runtime_error("missing Combat reward field: "+name);
        if(const auto* v=std::get_if<std::uint32_t>(value))return *v;
        if(const auto* v=std::get_if<float>(value))return std::bit_cast<std::uint32_t>(*v);
        throw std::runtime_error("non-numeric Combat reward field: "+name);
    }
public:
    Runtime(ChapterCombatSystemOwner& s,ChapterCombatGameStats& g,CombatStartOwner& b,CombatSkillSystemOwner& k):system(s),stats(g),start(b),skills(k){
        if(!stats.Address() || system.ReadWord(system.Token()+416u)!=stats.Address() || !skills.IsConstructed())
            throw std::invalid_argument("Combat report requires live statistics and SkillSystem");
    }
    ChapterCombatReport Run(){(void)pal4::CombatReportPreparer::Prepare(dest,scratch,0u,0u,*this);return std::move(output);}
    void ConstructReport(std::uint32_t a,std::uint8_t tree,std::uint8_t record)override{
        if(tree || record)throw std::invalid_argument("Combat report seeds");
        Report(a)={};
        for(unsigned i=0;i<4u;++i)pal4::CombatResultDataLifecycle::InitializeRecord(a+52u+40u*i,record,*this);
        pal4::CombatResultDataLifecycle::InitializeScalars(a,*this);
    }
    void DestroyReport(std::uint32_t a)override{Report(a)={};}
    std::uint32_t CombatStats()override{return stats.Address();}
    std::int32_t TotalStat(std::uint32_t a)override{if(a!=stats.Address())throw std::invalid_argument("Combat report stats");return std::bit_cast<std::int32_t>(stats.Total());}
    std::int32_t BattleRank(std::uint32_t a,std::int32_t total)override{if(a!=stats.Address())throw std::invalid_argument("Combat report rank");return std::bit_cast<std::int32_t>(stats.Rank(total));}
    std::uint32_t FirstMonsterIterator()override{if(iterating)throw std::logic_error("Combat report iterator reentered");iterating=true;cursor=0;return iterator;}
    bool IteratorDone(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Combat report iterator");return cursor>=start.Roster().Monsters().size();}
    std::uint32_t IteratorActor(std::uint32_t i)override{if(IteratorDone(i))throw std::out_of_range("Combat report iterator end");return ActorAddress(start.Roster().MonsterActor(cursor));}
    void AdvanceIterator(std::uint32_t i)override{if(IteratorDone(i))throw std::out_of_range("Combat report iterator end");++cursor;}
    void DestroyIterator(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Combat report iterator release");iterating=false;cursor=0;}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(auto* report=Owning(a)){const auto offset=Offset(a,*report);return report->Word(offset);}
        if(a>=node_base && (a-node_base)%0x20u==16u){const auto& node=nodes.at(a-16u);return temporary.items[node.tree].at(node.item);}
        if(a>=actor_base){const auto relative=a-actor_base;const auto id=ActorId(actor_base+(relative/stride)*stride);const auto offset=relative%stride;
            auto& monster=start.Registry().Monster(id);const auto& data=monster.BaseProperties();
            if(offset==828u)return start.ManagerEvents().ActionState(id);
            if(offset==916u)return Field(data,"MA_MAX_DROP_MONEY");
            if(offset==920u)return Field(data,"MA_MIN_DROP_MONEY");
            if(offset>=928u && offset<=940u && !(offset%4u))return Field(data,"MDT_"+std::to_string((offset-928u)/4u+1u)+"_ID");
            if(offset>=944u && offset<=956u && !(offset%4u))return Field(data,"MDT_"+std::to_string((offset-944u)/4u+1u)+"_RATE");
        }
        throw std::out_of_range("Combat report word");
    }
    std::int32_t ReadInt(std::uint32_t a)override{return std::bit_cast<std::int32_t>(ReadWord(a));}
    float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(ReadWord(a));}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{
        if(auto* report=Owning(a)){const auto offset=Offset(a,*report);if(offset%4u)throw std::invalid_argument("Combat report alignment");report->words[offset/4u]=v;return;}
        if(a>=node_base && (a-node_base)%0x20u==16u){const auto& node=nodes.at(a-16u);temporary.items[node.tree].at(node.item)=v;return;}
        throw std::out_of_range("Combat report word write");
    }
    void WriteByte(std::uint32_t a,std::uint8_t v)override{
        auto* report=Owning(a);if(!report)throw std::out_of_range("Combat report byte write");const auto offset=Offset(a,*report),shift=(offset%4u)*8u;
        auto& word=report->words[offset/4u];word=(word&~(0xffu<<shift))|(static_cast<std::uint32_t>(v)<<shift);
    }
    std::uint32_t RandomNumber()override{return skills.Random().Next();}
    std::int32_t FloatToInt(double v)override{return static_cast<std::int32_t>(static_cast<std::uint32_t>(pal4::TruncateSkillFloat(v)));}
    std::int32_t ActorMetric(std::uint32_t actor,std::uint32_t key)override{return start.Registry().Monster(ActorId(actor)).CurrentStat(key);}
    std::uint32_t FindOrInsertReward(std::uint32_t tree,std::uint32_t item,std::uint32_t zero)override{
        if(zero || (tree!=scratch+20u && tree!=scratch+36u))throw std::invalid_argument("Combat report reward tree");
        const auto index=(tree-scratch-20u)/16u;const auto key=std::bit_cast<std::int32_t>(item);temporary.items[index].try_emplace(key,0u);
        for(const auto& [id,node]:nodes)if(node.tree==index && node.item==key)return id;
        if(next_node>=0x7fffffu)throw std::overflow_error("Combat report reward nodes");
        const auto id=node_base+(++next_node)*0x20u;nodes.emplace(id,Node{index,key});return id;
    }
    void AssignTree(std::uint32_t to,std::uint32_t from)override{
        if(to<dest+20u || to>dest+36u || from<scratch+20u || from>scratch+36u || (to-dest-20u)%16u || (from-scratch-20u)%16u)throw std::invalid_argument("Combat report tree copy");
        output.items[(to-dest-20u)/16u]=temporary.items[(from-scratch-20u)/16u];
    }
    void CopyReward(std::uint32_t to,std::uint32_t from)override{
        if(to<dest+52u || from<scratch+52u || (to-dest-52u)%40u || (from-scratch-52u)%40u)throw std::invalid_argument("Combat report record copy");
        const auto d=(to-dest-52u)/40u,s=(from-scratch-52u)/40u;if(d>=4u || s>=4u)throw std::out_of_range("Combat report record index");
        for(unsigned i=0;i<10u;++i)output.words[13u+d*10u+i]=temporary.words[13u+s*10u+i];
        output.learned[d]=temporary.learned[s];
    }
};
}
ChapterCombatReport PrepareChapterCombatReport(ChapterCombatSystemOwner& system,ChapterCombatGameStats& stats,CombatStartOwner& start,CombatSkillSystemOwner& skills){
    Runtime runtime(system,stats,start,skills);return runtime.Run();
}
}
