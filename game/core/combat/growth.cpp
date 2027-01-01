#include "core/combat/growth.h"
#include "core/characters/growth_rules.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_start_owner.h"
#include "core/resources/original_database.h"
#include "core/characters/actor_manager_player_state_records.h"
#include "core/combat/combat_event_state_updater.h"
#include "core/session/game_data_collection.h"
#include "core/session/game_data_role_database.h"
#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
constexpr std::uint32_t actor=0x10000000u,db=0x20000000u,table=0x21000000u,rows=0x22000000u,
    matches=0x23000000u,learning_owner=0x24000000u,learning_rows=0x25000000u,
    output=0x26000000u,output_data=0x27000000u;
std::array<std::uint32_t,36> Stats(const PlayerStats& s){
    std::array<std::uint32_t,36> w{};
    std::copy(s.core.begin(),s.core.end(),w.begin()+1);
    for(unsigned i=0;i<4;++i)w[9+i]=std::bit_cast<std::uint32_t>(s.rates[i]);
    for(unsigned i=0;i<6;++i){w[13+i]=s.attack[i];w[19+i]=std::bit_cast<std::uint32_t>(s.react[i]);w[25+i]=std::bit_cast<std::uint32_t>(s.extract[i]);}
    std::copy(s.elements.begin(),s.elements.end(),w.begin()+31);return w;
}
}
struct ChapterCombatGrowth::Impl {
    CombatStartOwner& start;CombatSkillExecution& execution;std::function<std::uint32_t()> focus;
    std::vector<UpgradeRecord> upgrades;std::vector<pal4::GameDataUpgradeRecordView> views;
    std::vector<std::array<std::uint32_t,5>> stunts;bool busy{};
    Impl(CombatStartOwner& s,CombatSkillExecution& e,const OriginalDatabaseCatalogs& dbs,
         std::span<const UpgradeRecord> u,std::function<std::uint32_t()> f):start(s),execution(e),focus(std::move(f)),upgrades(u.begin(),u.end()){
        if(!focus || upgrades.empty())throw std::invalid_argument("Combat growth requires focus and UpgradeData");
        for(std::size_t i=0;i<upgrades.size();++i){const auto& r=upgrades[i];views.push_back({static_cast<std::uint32_t>(i+1),r.role_id,std::bit_cast<std::int32_t>(r.level),std::bit_cast<std::int32_t>(r.experience)});}
        const auto& source=dbs.combat_tables.at("Stunt");
        constexpr std::array names{"ID","ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
        std::array<std::size_t,5> columns{};
        for(unsigned i=0;i<5;++i){const auto it=std::find_if(source.fields.begin(),source.fields.end(),[&](const auto& v){return v.name==names[i] && v.type==1u;});
            if(it==source.fields.end())throw std::invalid_argument("Combat Stunt learning schema");
            columns[i]=static_cast<std::size_t>(it-source.fields.begin());}
        for(const auto& row:source.rows){if(row.size()!=source.fields.size())throw std::invalid_argument("Combat Stunt learning row");std::array<std::uint32_t,5> v{};for(unsigned i=0;i<5;++i)v[i]=std::get<std::uint32_t>(row[columns[i]]);stunts.push_back(v);}
        if(stunts.size()>=0x100000u/208u || upgrades.size()>=0x100000u/160u)throw std::length_error("Combat growth catalog size");
    }
    CombatPlayerModel& Player(std::uint32_t id){return start.Registry().Player(id);}
};
ChapterCombatGrowth::ChapterCombatGrowth(CombatStartOwner& s,CombatSkillExecution& e,const OriginalDatabaseCatalogs& d,std::span<const UpgradeRecord> u,std::function<std::uint32_t()> f)
    :impl_(std::make_unique<Impl>(s,e,d,u,std::move(f))){}
ChapterCombatGrowth::~ChapterCombatGrowth()=default;
std::uint32_t ChapterCombatGrowth::FocusActor()const{return impl_->focus();}
void ChapterCombatGrowth::UpdatePlayerGrowth(std::uint32_t id){
    auto& p=*impl_;if(p.busy)throw std::logic_error("Combat growth reentered");
    struct Guard{bool& b;explicit Guard(bool& v):b(v){b=true;}~Guard(){b=false;}} guard(p.busy);
    auto& player=p.Player(id);
    class Runtime final:public pal4::IActorManagerPlayerStateUpdateRuntime,public pal4::ICombatEventStateUpdateRuntime,public pal4::ICombatEventDataRuntime {
        Impl& p;CombatPlayerModel& player;std::uint32_t id;std::vector<std::uint32_t> selected;
    public:
        Runtime(Impl& v,CombatPlayerModel& m,std::uint32_t a):p(v),player(m),id(a){}
        std::uint32_t ReadWord(std::uint32_t a)override{
            if(a==actor+1192u)return player.RoleData().words[4];
            if(a>=actor+4u && a<actor+4u+336u && (a-actor-4u)%4u==0u)return player.BasePropertyWord((a-actor-4u)/4u);
            if(a==db+44u)return table;
            if(a==table+96u)return rows;
            if(a>=rows && a<rows+p.upgrades.size()*160u){const auto off=a-rows;const auto& r=p.upgrades.at(off/160u);const auto field=off%160u;if(field==148u)return r.role_id;if(field==152u)return r.level;}
            throw std::out_of_range("Combat growth read");
        }
        void WriteWord(std::uint32_t a,std::uint32_t v)override{if(a>=actor+4u && a<actor+4u+336u && (a-actor-4u)%4u==0u){player.SetBasePropertyWord((a-actor-4u)/4u,v);return;}throw std::out_of_range("Combat growth write");}
        std::uint32_t ActorSlot52(std::uint32_t a,std::uint32_t i)override{if(a!=actor)throw std::invalid_argument("Combat growth actor");return std::bit_cast<std::uint32_t>(player.CurrentStat(i));}
        std::uint32_t UpdateStateAndProcess(std::uint32_t a,std::uint32_t level,std::uint32_t role)override{return std::bit_cast<std::uint32_t>(pal4::CombatEventStateUpdater::Process(a,std::bit_cast<std::int32_t>(level),role,*this,*this));}
        std::int32_t SetSlot(std::uint32_t a,std::uint32_t i,std::int32_t v)override{if(a!=actor)throw std::invalid_argument("Combat growth actor");return player.SetCurrentStat(i,v);}
        std::int32_t QuerySlot(std::uint32_t a,std::uint32_t i)override{if(a!=actor || i>=5u)throw std::invalid_argument("Combat growth element");return std::bit_cast<std::int32_t>(player.CurrentPropertyWord(31u+i));}
        void RestoreSlot(std::uint32_t a,std::uint32_t i,std::int32_t v)override{if(a!=actor)throw std::invalid_argument("Combat growth actor");player.SetElementRaw(i,std::bit_cast<std::uint32_t>(v));}
        void Notify(std::uint32_t a)override{if(a!=actor)throw std::invalid_argument("Combat growth actor");(void)p.execution.RebuildPlayerStats(id);}
        std::int32_t BaseStat(std::uint32_t a,std::uint32_t i)override{if(a!=actor)throw std::invalid_argument("Combat growth actor");return player.Stat(i);}
        std::uint32_t GameDatabase()override{return db;}
        std::uint32_t InitializeMatches(std::uint8_t)override{selected.clear();return matches;}
        std::uint32_t UpgradeRecordCount(std::uint32_t a)override{if(a!=table+92u)throw std::invalid_argument("Combat growth count");return static_cast<std::uint32_t>(p.upgrades.size());}
        void InsertMatch(std::uint32_t a,std::uint32_t v)override{if(a!=matches)throw std::invalid_argument("Combat growth matches");selected.push_back(v);}
        std::uint32_t MatchCount(std::uint32_t a)override{if(a!=matches)throw std::invalid_argument("Combat growth matches");return static_cast<std::uint32_t>(selected.size());}
        std::uint32_t FirstMatch(std::uint32_t a)override{if(a!=matches || selected.empty())throw std::invalid_argument("Combat growth matches");return selected.front();}
        std::int32_t LowerBound(std::uint32_t a,std::uint32_t role,std::uint32_t level)override{if(a!=db+32u)throw std::invalid_argument("Combat growth bounds");return pal4::GameDataUpgradeSelector::NextValue(p.views,role,std::bit_cast<std::int32_t>(level));}
        std::int32_t UpperBound(std::uint32_t a,std::uint32_t role,std::uint32_t level)override{if(a!=db+32u)throw std::invalid_argument("Combat growth bounds");return pal4::GameDataUpgradeSelector::PreviousValue(p.views,role,std::bit_cast<std::int32_t>(level));}
        void SetValidatedProperty(std::uint32_t a,std::uint32_t i,std::int32_t v)override{if(a!=actor+4u)throw std::invalid_argument("Combat growth base");player.SetIndexedStat(i,v);}
        void CopyBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n)override{
            if(d!=actor+4u || s<rows || (s-rows)%160u || n!=144u)
                throw std::invalid_argument("Combat growth copy");
            const auto& row=p.upgrades.at((s-rows)/160u);
            auto values=row.stats;
            growth_rules::Stats(row.role_id,std::bit_cast<std::int32_t>(row.level),values.core);
            const auto stats=Stats(values);
            for(unsigned i=0;i<stats.size();++i)player.SetBasePropertyWord(i,stats[i]);
        }
        void CleanupMatchRange(std::uint32_t a)override{if(a!=matches)throw std::invalid_argument("Combat growth cleanup");selected.clear();}
        int FreeMatches(std::uint32_t a)override{if(a!=matches)throw std::invalid_argument("Combat growth free");selected.clear();return 0;}
    } runtime(p,player,id);
    (void)pal4::ActorManagerPlayerStateRecords::Update(actor,runtime);
}
std::vector<std::uint32_t> ChapterCombatGrowth::LearnPlayerStunts(std::uint32_t id){
    auto& p=*impl_;if(p.busy)throw std::logic_error("Combat growth reentered");
    struct Guard{bool& b;explicit Guard(bool& v):b(v){b=true;}~Guard(){b=false;}} guard(p.busy);
    auto& player=p.Player(id);
    class Runtime final:public pal4::IActorManagerPlayerStateLearningRuntime,public pal4::IGameDataCollectionRuntime {
        Impl& p;CombatPlayerModel& player;std::array<std::uint32_t,4> header{};
    public:
        std::vector<std::uint32_t> values;
        Runtime(Impl& v,CombatPlayerModel& m):p(v),player(m){}
        std::uint32_t ReadWord(std::uint32_t a)override{
            if(a==actor+1192u)return player.RoleData().words[4];
            if(a==learning_owner+0x60u)return learning_rows;
            if(a>=learning_rows && a<learning_rows+p.stunts.size()*208u){const auto off=a-learning_rows;const auto& r=p.stunts.at(off/208u);const auto field=off%208u;if(!field)return r[0];if(field>=56u && field<72u && field%4u==0u)return r[1u+(field-56u)/4u];}
            throw std::out_of_range("Combat Stunt learning read");
        }
        std::uint32_t ActorSlot52(std::uint32_t a,std::uint32_t i)override{if(a!=actor || i!=4u)throw std::invalid_argument("Combat Stunt actor");return std::bit_cast<std::uint32_t>(player.CurrentStat(i));}
        void BuildMatchingRecords(std::uint32_t set,std::uint32_t out,std::uint32_t level,std::uint32_t role)override{if(set!=actor+920u || out!=output || role>=4u)throw std::invalid_argument("Combat Stunt matching");(void)pal4::GameDataCollection::BuildNewMatches(set,out,{static_cast<std::int32_t>(role),std::bit_cast<std::int32_t>(level)},role,*this);}
        std::uint32_t GameDataOwner()override{return learning_owner;}
        std::uint32_t RecordCount(std::uint32_t a)override{if(a!=learning_owner)throw std::invalid_argument("Combat Stunt catalog");return static_cast<std::uint32_t>(p.stunts.size());}
        bool ContainsId(std::uint32_t set,std::uint32_t id)override{if(set!=actor+920u)throw std::invalid_argument("Combat Stunt set");return player.HasLearnedStunt(id);}
        void InsertUniqueId(std::uint32_t set,std::uint32_t id)override{if(set!=actor+920u)throw std::invalid_argument("Combat Stunt set");player.InsertLearnedStunt(id);}
        std::uint32_t AllocateMemory(std::uint32_t bytes)override{if(bytes%4u || !values.empty())throw std::invalid_argument("Combat Stunt allocation");values.resize(bytes/4u);return values.empty()?0u:output_data;}
        void WriteWord(std::uint32_t a,std::uint32_t v)override{if(a>=output+4u && a<output+16u && a%4u==0u){header[(a-output)/4u]=v;return;}if(a>=output_data && a<output_data+values.size()*4u && a%4u==0u){values[(a-output_data)/4u]=v;return;}throw std::out_of_range("Combat Stunt write");}
        void WriteByte(std::uint32_t a,std::uint8_t v)override{if(a!=output)throw std::invalid_argument("Combat Stunt header");header[0]=v;}
    } runtime(p,player);
    (void)pal4::ActorManagerPlayerStateRecords::BuildMatching(actor,output,runtime);
    for(auto& value:runtime.values)value=runtime.ReadWord(value);
    return std::move(runtime.values);
}
}
