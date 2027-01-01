#include "core/characters/player.h"
#include "core/characters/growth_rules.h"
#ifdef PAL4_MOD_ACTORS
#include "core/extensions/actors/render_policy.h"
#endif
#include "core/scene/scene_object_resource.h"
#include "core/objects/game_object_property_access.h"
#include "core/session/game_manager_property_access.h"
#include "core/combat/combat_actor_status.h"
#include "core/characters/player_manager_object.h"
#include "core/characters/player_manager_active_slots.h"
#include "core/resources/resource_rotation_angle.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <ostream>
#include <iomanip>
#include <stdexcept>
#include <type_traits>
#include <unordered_set>

namespace pal4::portable {
void PlayerRoster::RefillSavePointVitals() {
    if(!prepared_)throw std::logic_error("SavePoint requires a live player roster");
    for(auto& slot:slots_)if(slot.inventory_enabled){
        const auto health=slot.progress.effective.core[0];
        const auto mana=slot.progress.effective.core[2];
        slot.combat_source.RestoreVitalProperties(health,mana);
        slot.progress.hp=std::bit_cast<std::int32_t>(health);
        slot.progress.mp=std::bit_cast<std::int32_t>(mana);
        slot.progress.dead=slot.progress.hp<=0;
    }
}
void PlayerRoster::LearnStunt(std::uint32_t player,std::uint32_t id) {
    if(!prepared_ || player>=slots_.size())throw std::logic_error("Stunt acquisition requires a live player slot");
    slots_[player].combat_source.LearnStunt(id);
}
void PlayerRoster::SetSkillForbidden(std::int32_t player,std::int32_t id,bool forbidden) {
    if(!prepared_ || player<0 || static_cast<std::size_t>(player)>=slots_.size())return;
    slots_[player].combat_source.SetSkillForbidden(id,forbidden);
}
void PlayerRoster::AdjustFavor(std::int32_t first,std::int32_t second,std::int32_t delta) {
    if(!prepared_ || first<0 || second<0 ||
       static_cast<std::size_t>(first)>=slots_.size() || static_cast<std::size_t>(second)>=slots_.size())return;
    const auto role_index=slots_[second].combat_source.Role().words[4];
    slots_[first].combat_source.AdjustFavor(role_index,delta);
}
std::int32_t PlayerRoster::AdjustRage(std::uint32_t index,std::int32_t delta){
    RequireGraphicsRunning();
    if(!prepared_||index>=slots_.size())throw std::logic_error("rage player owner unavailable");
    auto& slot=slots_[index];const auto& source=slot.combat_source.State();
    pal4::GameObjectPropertyState state;
    std::copy(source.base.begin(),source.base.end(),state.words.begin()+1);
    std::copy(source.current.begin(),source.current.end(),state.words.begin()+85);
    if(std::bit_cast<std::int32_t>(state.words[144])!=slot.progress.rage)throw std::logic_error("player rage sources disagree");
    struct Runtime final:pal4::IGameObjectPropertyRuntime {
        pal4::GameObjectPropertyState& state;explicit Runtime(pal4::GameObjectPropertyState& s):state(s){}
        std::uint32_t CallGetter(std::uint32_t,std::uint32_t slot,std::uint32_t,std::uint32_t index)override{
            if(slot!=0x34)throw std::logic_error("rage getter slot");
            return pal4::GameObjectPropertyAccess::GetIndexed136(state,index);
        }
        std::uint32_t CallSetter(std::uint32_t,std::uint32_t slot,std::uint32_t object,std::uint32_t index,std::uint32_t value)override{
            if(slot!=0x44)throw std::logic_error("rage setter slot");
            return pal4::GameObjectPropertyAccess::SetIndexed136(state,object,index,std::bit_cast<std::int32_t>(value),*this);
        }
        void NotifyHealthStatus(std::uint32_t)override{throw std::logic_error("rage cannot modify health status");}
    } runtime(state);
    (void)pal4::GameObjectPropertyAccess::AdjustProperty(state,1u,8u,std::bit_cast<std::uint32_t>(delta),runtime);
    auto progress=slot.progress;progress.rage=std::bit_cast<std::int32_t>(state.words[144]);
    auto updated=slot.combat_source;updated.UpdateProgress(progress);slot.progress=progress;slot.combat_source=std::move(updated);return progress.rage;
}
std::int32_t PlayerRoster::AdjustMana(std::uint32_t index,std::int32_t delta){
    RequireGraphicsRunning();
    if(!prepared_||index>=slots_.size())throw std::logic_error("mana player owner unavailable");
    auto& slot=slots_[index];const auto& source=slot.combat_source.State();
    pal4::GameObjectPropertyState state;
    std::copy(source.base.begin(),source.base.end(),state.words.begin()+1);
    std::copy(source.current.begin(),source.current.end(),state.words.begin()+85);
    if(std::bit_cast<std::int32_t>(state.words[145])!=slot.progress.mp)
        throw std::logic_error("player mana sources disagree");
    struct Runtime final:pal4::IGameObjectPropertyRuntime {
        pal4::GameObjectPropertyState& state;explicit Runtime(pal4::GameObjectPropertyState& s):state(s){}
        std::uint32_t CallGetter(std::uint32_t,std::uint32_t slot,std::uint32_t,std::uint32_t index)override{
            if(slot!=0x34)throw std::logic_error("mana getter slot");
            return pal4::GameObjectPropertyAccess::GetIndexed136(state,index);
        }
        std::uint32_t CallSetter(std::uint32_t,std::uint32_t slot,std::uint32_t object,std::uint32_t index,std::uint32_t value)override{
            if(slot!=0x44)throw std::logic_error("mana setter slot");
            return pal4::GameObjectPropertyAccess::SetIndexed136(state,object,index,std::bit_cast<std::int32_t>(value),*this);
        }
        void NotifyHealthStatus(std::uint32_t)override{throw std::logic_error("mana cannot modify health status");}
    } runtime(state);
    (void)pal4::GameObjectPropertyAccess::AdjustProperty(state,1u,9u,std::bit_cast<std::uint32_t>(delta),runtime);
    auto progress=slot.progress;progress.mp=std::bit_cast<std::int32_t>(state.words[145]);
    auto updated=slot.combat_source;updated.UpdateProgress(progress);slot.progress=progress;slot.combat_source=std::move(updated);return progress.mp;
}
std::int32_t PlayerRoster::AdjustHealth(std::uint32_t index,std::int32_t delta) {
    RequireGraphicsRunning();
    if(!prepared_ || index>=slots_.size())throw std::logic_error("health player owner unavailable");
    auto& slot=slots_[index];const auto& source=slot.combat_source.State();
    pal4::GameObjectPropertyState state;
    std::copy(source.base.begin(),source.base.end(),state.words.begin()+1);
    std::copy(source.current.begin(),source.current.end(),state.words.begin()+85);
    if(std::bit_cast<std::int32_t>(state.words[143])!=slot.progress.hp)
        throw std::logic_error("player health sources disagree");
    struct Runtime final:pal4::IGameObjectPropertyRuntime,pal4::ICombatActorStatusRuntime {
        pal4::GameObjectPropertyState& s;
        explicit Runtime(pal4::GameObjectPropertyState& value):s(value){}
        std::uint32_t CallGetter(std::uint32_t,std::uint32_t slot,std::uint32_t,std::uint32_t index) override{
            if(slot!=0x34)throw std::logic_error("health getter slot");
            return pal4::GameObjectPropertyAccess::GetIndexed136(s,index);
        }
        std::uint32_t CallSetter(std::uint32_t,std::uint32_t slot,std::uint32_t object,std::uint32_t index,std::uint32_t value) override{
            if(slot!=0x44)throw std::logic_error("health setter slot");
            return pal4::GameObjectPropertyAccess::SetIndexed136(s,object,index,std::bit_cast<std::int32_t>(value),*this);
        }
        void NotifyHealthStatus(std::uint32_t object) override{(void)pal4::CombatActorStatus::UpdateHealthStatus(object,*this);}
        std::int32_t Query(std::uint32_t,std::uint32_t) override{throw std::logic_error("unsupported health query");}
        std::int32_t QueryIndexed(std::uint32_t,std::uint32_t offset,std::uint32_t index) override{
            if(offset==0x30)return std::bit_cast<std::int32_t>(pal4::GameObjectPropertyAccess::GetIndexed86(s,index));
            if(offset==0x34)return std::bit_cast<std::int32_t>(pal4::GameObjectPropertyAccess::GetIndexed136(s,index));
            throw std::logic_error("unsupported health query slot");
        }
        std::int32_t Set(std::uint32_t,std::uint32_t offset,std::int32_t value) override{
            if(offset!=0xac)throw std::logic_error("unsupported health status setter");
            pal4::GameManagerPropertyState manager;std::copy_n(s.words.begin(),manager.words.size(),manager.words.begin());
            (void)pal4::GameManagerPropertyAccess::Set162(manager,value);s.words[162]=manager.words[162];return value;
        }
    } runtime(state);
    (void)pal4::GameObjectPropertyAccess::AdjustProperty(state,1,7,std::bit_cast<std::uint32_t>(delta),runtime);
    auto progress=slot.progress;progress.hp=std::bit_cast<std::int32_t>(state.words[143]);progress.dead=progress.hp<=0;
    auto updated=slot.combat_source;updated.UpdateProgress(progress);
    if(updated.State().current[77]!=state.words[162])throw std::logic_error("health status sources disagree");
    slot.progress=progress;slot.combat_source=std::move(updated);return progress.hp;
}
void PlayerRoster::RestoreSavedProgress(
    const std::array<PlayerSavedProgress,4>& progress) {
    RequireGraphicsRunning();
    if (!prepared_)
        throw std::logic_error("saved player progress owner unavailable");
    for (const auto& slot : slots_)
        if (!slot.combat_source.Ready())
            throw std::logic_error("saved player combat record owner unavailable");
    for (std::size_t index = 0u; index < slots_.size(); ++index) {
        slots_[index].combat_source.RestoreSavedRecords(
            progress[index].base_words, progress[index].current_words);
        slots_[index].progress = progress[index].progress;
    }
}
void PlayerRoster::RestoreSavedOwnerState(
    const std::array<PlayerSavedOwnerState,4>& state) {
    RequireGraphicsRunning();
    if (!prepared_)
        throw std::logic_error("saved player owner state requires prepared players");
    std::array<ScenePlayerCombatSource,4> staged;
    for (std::size_t index = 0u; index < slots_.size(); ++index) {
        if (!slots_[index].combat_source.Ready())
            throw std::logic_error("saved player role/collection owner unavailable");
        staged[index] = slots_[index].combat_source;
        staged[index].RestoreSavedRoleAndCollections(
            state[index].role, state[index].collections);
    }
    static_assert(std::is_nothrow_move_assignable_v<ScenePlayerCombatSource>);
    for (std::size_t index = 0u; index < slots_.size(); ++index) {
        slots_[index].combat_source = std::move(staged[index]);
        slots_[index].mine_skill_words = state[index].mine_skill_words;
        slots_[index].inventory_enabled = state[index].inventory_enabled;
    }
}
void PlayerRoster::ApplyCombatResult(std::uint32_t index,ScenePlayerCombatSource source,
    const std::array<std::uint32_t,6>& equipment,PlayerProgress progress){
    RequireGraphicsRunning();
    if(!prepared_ || index>=slots_.size() || !slots_[index].inventory_enabled || !source.Ready())
        throw std::logic_error("Combat Player settlement target unavailable");
    slots_[index].combat_source=std::move(source);slots_[index].equipment=equipment;slots_[index].progress=std::move(progress);
}
namespace {
void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
std::uint32_t Word(std::istream& input) {
    unsigned char bytes[4]{};
    Require(bool(input.read(reinterpret_cast<char*>(bytes),4)), "truncated UpgradeData resource");
    return bytes[0] | (std::uint32_t(bytes[1])<<8) | (std::uint32_t(bytes[2])<<16) | (std::uint32_t(bytes[3])<<24);
}
struct NumericRow {
    std::array<std::string,39> names;
    std::array<std::uint32_t,39> types{}, values{};
    std::uint32_t Get(std::string_view name, unsigned type) const {
        for (std::size_t i=0;i<names.size();++i) if (names[i]==name) {
            Require(types[i]==type,"incorrect UpgradeData field type"); return values[i];
        }
        throw std::runtime_error("missing UpgradeData field "+std::string(name));
    }
    std::uint32_t Number(std::string_view name) const { return Get(name,1); }
    float Real(std::string_view name) const {
        const auto value=std::bit_cast<float>(Get(name,3));
        Require(std::isfinite(value),"non-finite UpgradeData value"); return value;
    }
};
template<class Row> PlayerStats Stats(const Row& row) {
    PlayerStats result;
    constexpr std::array core={"CA_MAX_HP","CA_ADDITIONAL_RAGE","CA_MAX_MP","CA_PHYSICAL","CA_TOUGHNESS","CA_SPEED","CA_LUCKY","CA_WILL"};
    constexpr std::array rates={"CA_ADDITIONAL_CRITICAL","CA_FEND_OFF","CA_ADDITIONAL_HITTING","CA_PAY_FOR_SPARE"};
    constexpr std::array channels={"PHYSICAL","WATER","FIRE","THUNDER","AIR","EARTH"};
    constexpr std::array elements={"EFE_WATER","EFE_FIRE","EFE_THUNDER","EFE_AIR","EFE_EARTH"};
    for (std::size_t i=0;i<core.size();++i) result.core[i]=row.Number(core[i]);
    for (std::size_t i=0;i<rates.size();++i) result.rates[i]=row.Real(rates[i]);
    for (std::size_t i=0;i<channels.size();++i) {
        const auto prefix=std::string("CA_ATTACK_")+channels[i];
        result.attack[i]=row.Number(prefix+"_ADDITIONAL");
        result.react[i]=row.Real(prefix+"_REACT"); result.extract[i]=row.Real(prefix+"_EXTRACT");
    }
    for (std::size_t i=0;i<elements.size();++i) result.elements[i]=row.Number(elements[i]);
    return result;
}
std::int32_t Signed(std::uint32_t value) { return std::bit_cast<std::int32_t>(value); }
std::int32_t Health(std::int32_t value, std::uint32_t maximum) {
    return value>Signed(maximum)?Signed(maximum):(value<0?0:value);
}
}
std::vector<UpgradeRecord> ReadUpgrades(std::istream& input) {
    Require(Word(input)==0x50553450 && Word(input)==1,"unsupported UpgradeData resource");
    const auto count=Word(input); Require(count>0 && count<=4096 && Word(input)==39,"invalid UpgradeData counts");
    NumericRow row; std::unordered_set<std::string> names;
    for (std::size_t i=0;i<row.names.size();++i) {
        const auto size=Word(input); Require(size>0 && size<=64,"invalid UpgradeData field name length");
        row.names[i].resize(size); Require(bool(input.read(row.names[i].data(),size)),"truncated UpgradeData schema");
        Require(row.names[i].find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos,
                "invalid UpgradeData field name");
        Require(names.insert(row.names[i]).second,"duplicate UpgradeData field");
        row.types[i]=Word(input); Require(row.types[i]==1 || row.types[i]==3,"invalid UpgradeData field type");
    }
    std::vector<UpgradeRecord> records; records.reserve(count); std::unordered_set<std::uint32_t> ids;
    for (std::uint32_t i=0;i<count;++i) {
        for (auto& value:row.values) value=Word(input);
        UpgradeRecord record{row.Number("ID"),row.Number("ROLE_ID"),row.Number("CA_LEVEL"),row.Number("CA_EXPERIENCE"),Stats(row)};
        Require(record.role_id>=1001 && record.role_id<=1004 && record.level>=1 && record.level<=99 && Signed(record.experience)>=0,
                "invalid UpgradeData role/level/experience");
        Require(ids.insert(record.id).second,"duplicate UpgradeData ID"); records.push_back(record);
    }
    Require(input.peek()==std::char_traits<char>::eof() && !input.bad(),"trailing UpgradeData bytes");
    return records;
}
PlayerProgress InitialPlayerProgress(const RoleRecord& role, std::span<const UpgradeRecord> upgrades) {
    PlayerProgress result; result.base=Stats(role); result.level=1;
    const auto id=role.Number("ROLE_ID");
    const auto found=std::find_if(upgrades.begin(),upgrades.end(),[&](const auto& r){return r.role_id==id && r.level==1;});
    Require(found!=upgrades.end(),"missing initial player UpgradeData");
    // 57DB70保留原首字/类型；581690另行恢复五灵字段。本结构不存虚表。
    const auto elements=result.base.elements; result.base=found->stats; result.base.elements=elements;
    growth_rules::Stats(id,1,result.base.core);
    result.effective=result.base;
    // 一级的前一级经验下界为0，上界为该级CA_EXPERIENCE-1。
    const auto upper=growth_rules::Upper(id,1,found->experience);
    result.experience=growth_rules::Carry(id,1,result.experience,0,upper);
    result.hp=Health(Signed(result.effective.core[0]),result.effective.core[0]);
    result.mp=Health(Signed(result.effective.core[2]),result.effective.core[2]);
    result.hp=growth_rules::Restore(id,1,7u,result.hp);
    result.mp=growth_rules::Restore(id,1,9u,result.mp);
    result.dead=result.hp<=0;
    return result;
}
void PlayerRoster::RequireGraphicsRunning()const{Require(!graphics_suspended_,"canonical player gameplay is frozen for graphics retirement");}
void PlayerRoster::Clear() noexcept {
    SetCombatFormation({});
    for(auto& resource:resources_){resource.owner.reset();resource.words.reset();}
    resource_entered_={};slots_={};world_.clear();scene_.clear();leader_=0;prepared_=false;graphics_suspended_=false;
}
std::uint32_t PlayerRoster::ActorIdentityValue(std::uint32_t index) {
    if(index>=4)throw std::invalid_argument("invalid player identity index");
    return 0x10000u+index*pal4::PlayerManagerObject::kElementBytes;
}
pal4::BaseObjectState& PlayerRoster::ScriptHandState(std::uint32_t index){
    if(!prepared_ || index>=slots_.size())throw std::out_of_range("invalid script hand player");
    return slots_[index].script_hand_state;
}
std::uint32_t PlayerRoster::ActorIdentity(std::uint32_t index) const {
    if(!prepared_)throw std::logic_error("player identity owner is not prepared");
    return ActorIdentityValue(index);
}
std::optional<std::uint32_t> PlayerRoster::FindActorIdentity(std::uint32_t identity) const noexcept {
    constexpr auto stride=pal4::PlayerManagerObject::kElementBytes;
    if(!prepared_ || identity<0x10000u || (identity-0x10000u)%stride)return std::nullopt;
    const auto index=(identity-0x10000u)/stride;
    return index<slots_.size()?std::optional{index}:std::nullopt;
}
namespace {
std::uint32_t MineSkillIndex(std::uint32_t slot_offset){
    if(slot_offset<2796u || slot_offset>2820u || (slot_offset-2796u)%4u)
        throw std::out_of_range("invalid PlayerManager mine-skill schema offset");
    return (slot_offset-2796u)/4u;
}
}
std::uint32_t PlayerRoster::MineSkillProperty(std::uint32_t player,std::uint32_t slot_offset)const{
    const auto field=MineSkillIndex(slot_offset);
    if(!prepared_||player>=slots_.size())
        throw std::out_of_range("invalid PlayerManager mine-skill field");
    const auto& value=slots_[player].mine_skill_words[field];
    if(!value)throw std::logic_error("PlayerManager mine-skill owner is uninitialized");
    return *value;
}
void PlayerRoster::SetMineSkillProperty(std::uint32_t player,std::uint32_t slot_offset,std::uint32_t value){
    RequireGraphicsRunning();
    const auto field=MineSkillIndex(slot_offset);
    if(!prepared_||player>=slots_.size())
        throw std::out_of_range("invalid PlayerManager mine-skill field");
    slots_[player].mine_skill_words[field]=value;
}
void PlayerRoster::SetPartyOrder(std::uint32_t player,std::uint32_t order) {
    Require(order<slots_.size(),"invalid prepared party order");
    SetScriptPriority(player,static_cast<std::int32_t>(order));
}
void PlayerRoster::SetScriptPriority(std::uint32_t player,std::int32_t priority) {
    RequireGraphicsRunning();
    Require(prepared_ && player<slots_.size(),"invalid player script priority owner");
    const auto bits=std::bit_cast<std::uint32_t>(priority);
    slots_[player].combat_source.SetPriority(bits);
    slots_[player].script_index=bits;
}
void PlayerRoster::Prepare(const RoleCatalog& roles, std::span<const UpgradeRecord> upgrades, const ActorLoader& load) {
    RequireGraphicsRunning();
    Clear(); std::array<PlayerSlot,4> next;
    constexpr std::array names={"Player-TIANHE","Player-LINSHA","Player-MENGLI","Player-ZIYING"};
    for (std::uint32_t index=0;index<next.size();++index) {
        auto& slot=next[index]; slot.name=names[index]; slot.role=roles[index];
        Require(slot.role.Number("ROLE_ID")==1001+index,"invalid player Role ordering");
        slot.actor=std::make_unique<Actor>(load(slot.role.Text("RA_MODEL")));
        Require(!slot.actor->frames.empty() && !slot.actor->mesh.vertices.empty(),"empty player actor resource");
#ifdef PAL4_MOD_ACTORS
        if(auto service=actors::Active();service && actors::ModelOf(*slot.actor).empty())
            service->ApplyMaterial(slot.role.Text("RA_MODEL"),*slot.actor);
#endif
        slot.script_index=index;
    }
    for (auto& slot:next) {
        slot.progress=InitialPlayerProgress(slot.role,upgrades);
        slot.combat_source.Initialize(slot.role,slot.progress);
        slot.combat_source.SetPriority(slot.script_index);
        // PlayerManagerSlot::Reset clears the seven mine-skill words at
        // offsets 0xAEC..0xB04. A cold load replaces them with saved values.
        for(auto& value:slot.mine_skill_words)value=0u;
    }
    next[0].inventory_enabled=true;
    slots_=std::move(next); prepared_=true;
}
void WritePlayerReport(std::ostream& output, const PlayerRoster& roster) {
    output<<"{\"prepared\":"<<(roster.Prepared()?"true":"false")<<",\"leader\":"<<roster.Leader()<<",\"gameplay_initialized\":false,\"players\":[";
    if (roster.Prepared()) for (std::size_t i=0;i<roster.Slots().size();++i) {
        const auto& slot=roster.Slots()[i]; const auto& p=slot.progress;
        if (i) output<<',';
        output<<"{\"index\":"<<i<<",\"name\":\""<<slot.name<<"\",\"role_id\":"<<slot.role.Number("ROLE_ID")<<",\"model\":\""<<slot.role.Text("RA_MODEL")
            <<"\",\"frames\":"<<slot.actor->frames.size()<<",\"vertices\":"<<slot.actor->mesh.vertices.size()
            <<",\"script_index\":"<<slot.script_index<<",\"active\":"<<(slot.active?"true":"false")
            <<",\"script_priority\":"<<std::bit_cast<std::int32_t>(slot.script_index)<<",\"auto_seek\":"<<(slot.auto_seek?"true":"false")
            <<",\"inventory_enabled\":"<<(slot.inventory_enabled?"true":"false")<<",\"level\":"<<p.level<<",\"experience\":"<<p.experience
            <<",\"hp\":"<<p.hp<<",\"mp\":"<<p.mp<<",\"rage\":"<<p.rage<<",\"stats_bits\":[";
        bool first=true;
        const auto words=[&](const auto& values) { for (auto value:values) {if(!first)output<<',';first=false;output<<value;} };
        const auto floats=[&](const auto& values) { for(float value:values) {if(!first)output<<',';first=false;output<<std::bit_cast<std::uint32_t>(value);} };
        words(p.base.core);floats(p.base.rates);words(p.base.attack);floats(p.base.react);floats(p.base.extract);words(p.base.elements);
        output<<"],\"effective_stats_bits\":[";first=true;
        words(p.effective.core);floats(p.effective.rates);words(p.effective.attack);floats(p.effective.react);floats(p.effective.extract);words(p.effective.elements);
        output<<"],\"position\":[";
        for (std::size_t n=0;n<slot.position.size();++n) {if(n)output<<',';output<<slot.position[n];}
        output<<"],\"rotation\":[";
        for (std::size_t n=0;n<slot.rotation.size();++n) {if(n)output<<',';output<<slot.rotation[n];}
        output<<"],\"equipment\":[";
        for (std::size_t n=0;n<slot.equipment.size();++n) {if(n)output<<',';output<<slot.equipment[n];}
        output<<"],\"bind_sphere\":";
        if(const auto sphere=ActorBindSphere(*slot.actor)) {
            output<<std::setprecision(9)<<'[';for(unsigned n=0;n<4;++n){if(n)output<<',';output<<(*sphere)[n];}output<<']';
        } else output<<"null";
        output<<'}';
    }
    output<<"]}";Require(bool(output),"cannot write player report");
}
void WritePlayerNavigationReport(std::ostream& output,const PlayerRoster& roster) {
    const auto precision=output.precision();output<<std::setprecision(9);
    output<<"{\"prepared\":"<<(roster.Prepared()?"true":"false")<<",\"leader\":"<<roster.Leader()<<",\"players\":[";
    if(roster.Prepared())for(std::size_t i=0;i<roster.Slots().size();++i) {
        const auto& slot=roster.Slots()[i];if(i)output<<',';
        output<<"{\"index\":"<<i<<",\"active\":"<<(slot.active?"true":"false")<<",\"position\":[";
        for(unsigned axis=0;axis<3;++axis){if(axis)output<<',';output<<slot.position[axis];}
        output<<"],\"position_bits\":[";
        for(unsigned axis=0;axis<3;++axis){if(axis)output<<',';output<<std::bit_cast<std::uint32_t>(slot.position[axis]);}
        output<<"],\"rotation\":[";
        for(unsigned axis=0;axis<3;++axis){if(axis)output<<',';output<<slot.rotation[axis];}
        output<<"]}";
    }
    output<<"]}";output.precision(precision);Require(bool(output),"cannot write player navigation report");
}
void PlayerRoster::EnterScene(std::string_view world,std::string_view scene){EnterScene(world,scene,leader_);}
void PlayerRoster::EnterScene(std::string_view world,std::string_view scene,std::uint32_t index) {
    RequireGraphicsRunning();
    Require(prepared_ && index<slots_.size(),"player scene binding requires a prepared player");
    auto& selected=slots_[index];bool found=false;
    for(const auto& clip:selected.actor->clips)if(clip.name=="C01")found=true;
    Require(found,"initial player C01 animation is missing");
    world_=world;scene_=scene;
    for(auto& slot:slots_){slot.active=false;slot.world.clear();slot.scene.clear();}
    selected.world=world;selected.scene=scene;selected.animation="C01";selected.active=true;
}
void PlayerRoster::SelectAction(std::uint32_t index,std::string_view action) {
    RequireGraphicsRunning();
    Require(prepared_ && index<slots_.size(),"player action requires prepared slot");
    auto& player=slots_[index];
    Require(std::any_of(player.actor->clips.begin(),player.actor->clips.end(),[&](const auto& clip){return clip.name==action;}),"player action is missing");
    player.animation=action;
}
void PlayerRoster::SetPosition(std::uint32_t index,std::array<float,3> position) {
    RequireGraphicsRunning();
    Require(prepared_ && index<slots_.size(),"player position requires prepared slot");
    for(float v:position)Require(std::isfinite(v),"non-finite player position");
    if(auto& resource=resources_[index].owner)resource->SetActorPosition(position);
    slots_[index].position=position;
}
void PlayerRoster::SetRotation(std::uint32_t index,std::array<float,3> rotation) {
    RequireGraphicsRunning();
    Require(prepared_ && index<slots_.size(),"player rotation requires prepared slot");
    for(float value:rotation)Require(std::isfinite(value),"non-finite player rotation");
    if(auto& resource=resources_[index].owner)resource->SetActorRotation(rotation);
    for(auto& value:rotation)value=pal4::NormalizeResourceRotationAngle(value);
    slots_[index].rotation=rotation;
}
void PlayerRoster::BindResource(std::uint32_t index,PlayerResourceBinding binding){
    RequireGraphicsRunning();
    Require(prepared_&&index<slots_.size(),"player resource requires prepared slot");
    Require(!resources_[index].owner&&binding.owner&&binding.words&&!binding.owner->GraphicsRetired()&&!binding.owner->WorldHandle().value,
            "player resource requires a fresh actual explicit resource owner");
    const auto& words=*binding.words;
    Require(words[0]&&words[9]&&words[5]==ActorIdentity(index)&&words[6]==1,"player resource prefix identity/load/mode mismatch");
    for(unsigned axis=0;axis<3;++axis)Require(words[40+axis]==std::bit_cast<std::uint32_t>(slots_[index].rotation[axis])&&
        words[43+axis]==std::bit_cast<std::uint32_t>(slots_[index].position[axis]),"player resource transform differs from logical source");
    resources_[index]=std::move(binding);resource_entered_[index]=false;
}
void PlayerRoster::ReplaceDetachedModel(std::uint32_t index,std::string model,std::unique_ptr<Actor> actor){
    RequireGraphicsRunning();
    auto& slot=slots_.at(index);
    Require(prepared_ && actor && !resource_entered_.at(index) && !slot.script_collision_attached,
            "player model replacement requires a detached roster slot");
    resources_[index]={};
    slot.combat_source.SetModel(model);
    slot.role.SetModel(std::move(model));
    slot.actor=std::move(actor);
    slot.animation.clear();
}
std::shared_ptr<SceneObjectResource> PlayerRoster::Resource(std::uint32_t index)const{
    if(!prepared_||index>=slots_.size())throw std::logic_error("player resource requires prepared slot");
    return resources_[index].owner;
}
std::span<const std::uint32_t> PlayerRoster::ResourceWords(std::uint32_t index)const{
    (void)Resource(index);const auto& words=resources_[index].words;return words?std::span<const std::uint32_t>(*words):std::span<const std::uint32_t>{};
}
std::size_t PlayerRoster::ResourceCount()const noexcept{return std::count_if(resources_.begin(),resources_.end(),[](const auto& value){return bool(value.owner);});}
void PlayerRoster::EnterResource(std::uint32_t index){
    RequireGraphicsRunning();
    const auto owner=Resource(index);if(!owner||!slots_[index].active||slots_[index].world.empty()||slots_[index].scene.empty()||resource_entered_[index])return;
    (void)owner->SetShadowEnabled(true);resource_entered_[index]=true;
}
void PlayerRoster::LeaveResource(std::uint32_t index){
    RequireGraphicsRunning();
    const auto owner=Resource(index);if(!owner||!resource_entered_[index])return;
    (void)owner->SetShadowEnabled(false);resource_entered_[index]=false;
}
void PlayerRoster::LeaveResourceScene(){if(prepared_)for(unsigned i=0;i<resources_.size();++i)LeaveResource(i);}
void PlayerRoster::UpdateResource(std::uint32_t index,float elapsed){
    RequireGraphicsRunning();
    const auto owner=Resource(index);if(owner&&slots_[index].active)(void)owner->UpdateActorResources(elapsed);
}
void PlayerRoster::VisitActive(const std::function<void(std::uint32_t)>& visit)const{
    RequireGraphicsRunning();
    Require(bool(visit),"active player visitor unavailable");if(!prepared_)return;
    pal4::VisitActivePlayerSlots(ActorIdentityValue(0),[&](std::uint32_t index){return slots_[index].active;},
        [&](std::uint32_t identity){visit(*FindActorIdentity(identity));});
}
} // namespace pal4::portable
