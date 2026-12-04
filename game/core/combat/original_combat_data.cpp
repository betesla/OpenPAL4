#include "core/combat/original_combat_data.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/session/game_data_race_stats.h"
#include "core/session/game_data_structure_state.h"
#include "core/session/game_data_monster_collection_processor.h"
#include "core/session/game_data_est_registry.h"
#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {
class PrizeSchema final : public IGameDataEstRegistryRuntime {
public:
    // This instance owns the schema collection; it is not the process singleton.
    void InitializeGlobalStorage(std::uint32_t) override {}
    void RegisterGlobalCleanup(std::uint32_t) override {}
    void CleanupGlobalStorage(std::uint32_t) override {}
    void AppendField(std::vector<GameDataFieldDescriptor>& fields,GameDataFieldDescriptor field) override {fields.push_back(std::move(field));}
    void Sort(std::vector<GameDataFieldDescriptor>& fields) override {
        std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return a.name<b.name;});
    }
    std::uint8_t ProcessCollection(std::uint32_t,const std::vector<GameDataFieldDescriptor>&) override {
        throw std::logic_error("CombatPrize schema is not a live collection processor");
    }
};
std::map<std::int32_t,std::array<std::uint32_t,32>> ReadPrizes(const OriginalDatabaseCatalogs& database) {
    std::map<std::int32_t,std::array<std::uint32_t,32>> result;
    const auto table=database.combat_tables.find("CombatPrize");
    // Older limited fixtures may omit this table. The stats owner rejects it;
    // other combat data consumers do not pretend that statistics are available.
    if(table==database.combat_tables.end())return result;
    PrizeSchema schema;GameDataEstRegistry registry;
    const auto& fields=registry.Initialize(schema);const auto& source=table->second;
    std::vector<std::size_t> columns;
    for(const auto& field:fields){
        const auto column=std::find_if(source.fields.begin(),source.fields.end(),[&](const auto& c){return c.name==field.name;});
        if(column==source.fields.end() || column->type!=1u || field.kind!=GameDataFieldKind::numeric || field.offset%4u || field.offset>=128u)
            throw std::runtime_error("CombatPrize schema mismatch: "+field.name);
        columns.push_back(static_cast<std::size_t>(column-source.fields.begin()));
    }
    for(const auto& row:source.rows){
        if(row.size()!=source.fields.size())throw std::runtime_error("CombatPrize record width mismatch");
        std::array<std::uint32_t,32> record{};
        for(std::size_t i=0;i<fields.size();++i){
            const auto* value=std::get_if<std::uint32_t>(&row[columns[i]]);
            if(!value)throw std::runtime_error("CombatPrize integer field mismatch");
            record[fields[i].offset/4u]=*value;
        }
        if(!result.emplace(std::bit_cast<std::int32_t>(record[0]),record).second)
            throw std::runtime_error("duplicate CombatPrize key");
    }
    return result;
}
class Defaults final : public IGameDataStructureStateRuntime {
public:
    std::array<std::uint32_t,84> words{};
    void InitializeOuterBase(std::uint32_t object) override { InitializeInnerBase(object); }
    void InitializeInnerBase(std::uint32_t object) override {
        if(object!=1)throw std::logic_error("invalid Monster defaults owner");
        GameDataRaceStats stats;(void)stats.Reset();
        std::copy(stats.Data().begin(),stats.Data().end(),words.begin());
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address<1 || (address-1)%4 || (address-1)/4>=words.size())
            throw std::out_of_range("invalid Monster defaults field");
        words[(address-1)/4]=value;
    }
};
const OriginalTable& Table(const OriginalDatabaseCatalogs& database,const char* name) {
    const auto it=database.combat_tables.find(name);
    if(it==database.combat_tables.end())throw std::runtime_error(std::string("missing combat table ")+name);
    return it->second;
}
std::map<std::int32_t,OriginalCombatRecord> ReadTable(const OriginalTable& table,
    std::string_view key,const std::map<std::string,RoleValue,std::less<>>& defaults) {
    std::map<std::int32_t,OriginalCombatRecord> result;
    for(const auto& row:table.rows){
        if(row.size()!=table.fields.size())throw std::runtime_error("incomplete combat row");
        OriginalCombatRecord record{defaults};
        std::map<std::string,bool,std::less<>> seen;
        for(std::size_t i=0;i<row.size();++i){
            const auto& field=table.fields[i];
            if(!seen.emplace(field.name,true).second)throw std::runtime_error("duplicate combat field");
            if((field.type==1 && !std::holds_alternative<std::uint32_t>(row[i])) ||
               (field.type==2 && !std::holds_alternative<std::string>(row[i])) ||
               (field.type==3 && !std::holds_alternative<float>(row[i])) || field.type<1 || field.type>3)
                throw std::runtime_error("combat field type mismatch");
            auto existing=record.fields.find(field.name);
            if(existing!=record.fields.end() && existing->second.index()!=row[i].index())
                throw std::runtime_error("Monster base field schema mismatch");
            record.fields.insert_or_assign(field.name,row[i]);
        }
        const auto id=record.fields.find(key);
        if(id==record.fields.end() || !std::holds_alternative<std::uint32_t>(id->second))
            throw std::runtime_error("missing combat record ID");
        if(!result.emplace(std::bit_cast<std::int32_t>(std::get<std::uint32_t>(id->second)),std::move(record)).second)
            throw std::runtime_error("duplicate combat record ID");
    }
    return result;
}
}
const RoleValue* OriginalCombatRecord::Find(std::string_view name) const noexcept {
    const auto it=fields.find(name);return it==fields.end()?nullptr:&it->second;
}
OriginalCombatData ReadOriginalCombatData(const OriginalDatabaseCatalogs& database){
    Defaults initial;(void)GameDataStructureState::Construct(1,initial);
    std::map<std::string,RoleValue,std::less<>> defaults;
    for(const auto& field:NativePlayerBasicFieldSchema::Build()){
        if(field.slot_offset<0x658u || field.slot_offset-0x658u>=336u || (field.slot_offset-0x658u)%4)
            throw std::logic_error("invalid Monster base schema offset");
        const auto word=initial.words[(field.slot_offset-0x658u)/4];
        if(field.type==2u)defaults.emplace(field.name,std::bit_cast<float>(word));
        else defaults.emplace(field.name,word);
    }
    return {ReadTable(Table(database,"Monster"),"MONSTER_ID",defaults),
            ReadTable(Table(database,"Skill"),"ID",{}),
            ReadTable(Table(database,"Magic"),"ID",{}),
            ReadTable(Table(database,"Stunt"),"ID",{}),ReadPrizes(database)};
}
std::vector<std::int32_t> MonsterPassiveSkills(const OriginalCombatData& data,const OriginalCombatRecord& monster) {
    auto integer=[](const OriginalCombatRecord& record,std::string_view name) {
        const auto* value=record.Find(name);
        if(!value || !std::holds_alternative<std::uint32_t>(*value))
            throw std::runtime_error("missing integer combat field " + std::string(name));
        return std::get<std::uint32_t>(*value);
    };
    std::array<std::uint32_t,5> keys{};
    for(std::size_t i=0;i<keys.size();++i)
        keys[i]=integer(monster,"MONSTER_MAGIC_"+std::to_string(i+1));
    class Runtime final : public IGameDataMonsterCollectionRuntime {
    public:
        const OriginalCombatData& data;
        std::uint32_t skill{};
        std::vector<std::int32_t> values;
        explicit Runtime(const OriginalCombatData& d):data(d) {}
        std::uint32_t GetDatabase() override{return 1;}
        bool StopSound(std::uint32_t,std::uint32_t id) override{return data.stunt.contains(std::bit_cast<std::int32_t>(id));}
        std::uint32_t PlaySound(std::uint32_t,std::uint32_t id) override{return Select(data.stunt,id);}
        std::uint32_t ResolveSound(std::uint32_t) override{return data.skills.contains(std::bit_cast<std::int32_t>(skill))?1u:0u;}
        bool StopMusic(std::uint32_t,std::uint32_t id) override{return data.magic.contains(std::bit_cast<std::int32_t>(id));}
        std::uint32_t PlayMusic(std::uint32_t,std::uint32_t id) override{return Select(data.magic,id);}
        std::uint32_t ResolveMusic(std::uint32_t token) override{return ResolveSound(token);}
        bool FadeIn(std::uint32_t) override {
            const auto* v=data.skills.at(std::bit_cast<std::int32_t>(skill)).Find("EXIST_TIME");
            if(!v || !std::holds_alternative<std::uint32_t>(*v))throw std::runtime_error("invalid Skill EXIST_TIME");
            return std::get<std::uint32_t>(*v)==0xffffffffu;
        }
        std::uint32_t CollectionEnd(std::uint32_t) override{return static_cast<std::uint32_t>(values.size());}
        std::uint8_t DispatchSound(std::uint32_t,std::uint32_t,std::uint32_t value) override{values.push_back(std::bit_cast<std::int32_t>(value));return 1;}
        std::uint32_t ReadRecordValue(std::uint32_t) override{return skill;}
        std::uint32_t InsertMusicAtFront(std::uint32_t,std::uint32_t value) override{values.push_back(std::bit_cast<std::int32_t>(value));return 1;}
    private:
        std::uint32_t Select(const std::map<std::int32_t,OriginalCombatRecord>& table,std::uint32_t id) {
            const auto* v=table.at(std::bit_cast<std::int32_t>(id)).Find("ATTACHED_SKILL");
            if(!v || !std::holds_alternative<std::uint32_t>(*v))throw std::runtime_error("invalid attached Skill");
            skill=std::get<std::uint32_t>(*v);return 1;
        }
    } runtime(data);
    (void)GameDataMonsterCollectionProcessor::Process(keys,1,runtime);
    return std::move(runtime.values);
}
}
