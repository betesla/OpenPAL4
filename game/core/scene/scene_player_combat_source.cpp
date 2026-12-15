#include "core/scene/scene_player_combat_source.h"
#include "core/characters/player.h"
#include "core/characters/actor_manager_player_data_transfer.h"
#include "core/combat/combat_health_state.h"
#include "core/session/game_data_race_stats.h"
#include "core/session/game_data_structure_state.h"
#include "core/objects/game_object_property_access.h"
#include "core/session/game_data_role_record.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/scripting/script_skill_collection.h"
#include "core/scripting/script_player_favor.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
void ScenePlayerCombatSource::AdjustFavor(std::uint32_t role_index,std::int32_t delta) {
    (void)Role(); // Require the live/saved role block to have been initialized.
    if(role_index<4u) {
        auto& value=role_.words[role_index];
        value=pal4::ScriptPlayerFavor::AdjustValue(value,delta);
    }
}
void ScenePlayerCombatSource::RestoreVitalProperties(std::uint32_t health,std::uint32_t mana) {
    (void)State();
    state_.current[58]=health;
    state_.current[60]=mana;
    state_.current[77]=CombatHealthState(std::bit_cast<std::int32_t>(health),
                                        std::bit_cast<std::int32_t>(health));
}
namespace {
class Defaults final : public IScriptSkillCollectionInitRuntime {
public:
    PlayerActorState& state;
    explicit Defaults(PlayerActorState& s):state(s) {}
    std::array<std::uint32_t,84>& Record(std::uint32_t a) {
        if(a==0x1004u)return state.base;
        if(a==0x1154u)return state.current;
        throw std::logic_error("Player default owner");
    }
    void InitializeOuterBase(std::uint32_t a) override {InitializeInnerBase(a);}
    void InitializeInnerBase(std::uint32_t a) override {
        auto& words=Record(a);
        GameDataRaceStats race;(void)race.Reset();std::copy(race.Data().begin(),race.Data().end(),words.begin());
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {
        if(a>=0x1004u && a<0x1154u && (a-0x1004u)%4==0){state.base[(a-0x1004u)/4]=v;return;}
        if(a>=0x1154u && a<0x12a4u && (a-0x1154u)%4==0){state.current[(a-0x1154u)/4]=v;return;}
        if(a==0x1000u)return; // The portable owner has no x86 vtable.
        if(a>=0x12a8u && a<=0x12b0u && a%4==0 && v==0){state.timed.clear();return;}
        if(a>=0x12b8u && a<=0x12c0u && a%4==0 && v==0){state.permanent.clear();return;}
        throw std::out_of_range("Player default field");
    }
    void WriteByte(std::uint32_t a,std::uint8_t) override {
        if(a!=0x12a4u && a!=0x12b4u)throw std::out_of_range("Player skill container marker");
    }
};
void WriteStats(std::array<std::uint32_t,84>& words,const PlayerStats& s) {
    std::copy(s.core.begin(),s.core.end(),words.begin()+1);
    for(std::size_t i=0;i<s.rates.size();++i)words[9+i]=std::bit_cast<std::uint32_t>(s.rates[i]);
    for(std::size_t i=0;i<s.attack.size();++i){words[13+i]=s.attack[i];words[19+i]=std::bit_cast<std::uint32_t>(s.react[i]);words[25+i]=std::bit_cast<std::uint32_t>(s.extract[i]);}
    std::copy(s.elements.begin(),s.elements.end(),words.begin()+31);
}
void WriteCurrent(std::array<std::uint32_t,84>& words,const PlayerProgress& p) {
    words[55]=std::bit_cast<std::uint32_t>(p.level);words[56]=std::bit_cast<std::uint32_t>(p.experience);
    words[58]=std::bit_cast<std::uint32_t>(p.hp);words[59]=std::bit_cast<std::uint32_t>(p.rage);words[60]=std::bit_cast<std::uint32_t>(p.mp);
}
PlayerRoleState InitializeRole(const RoleRecord& role) {
    PlayerRoleState result;
    class Runtime final : public IGameDataRoleRecordRuntime {
    public:
        PlayerRoleState& value;
        std::uint32_t race;
        Runtime(PlayerRoleState& v,std::uint32_t r):value(v),race(r) {}
        std::uint32_t ReadWord(std::uint32_t a) override {
            if(a==0x1000u)return race;
            if(a>=0x10d0u && a<=0x10ecu && (a-0x10d0u)%4==0)return value.words[(a-0x10d0u)/4];
            throw std::out_of_range("Player Role scalar read");
        }
        void WriteWord(std::uint32_t a,std::uint32_t word) override {
            if(a<0x10d0u || a>0x10ecu || (a-0x10d0u)%4)throw std::out_of_range("Player Role scalar write");
            value.words[(a-0x10d0u)/4]=word;
        }
        void InitializeText(std::uint32_t a) override {
            if(a>=0x1090u && a<0x10d0u && (a-0x1090u)%16==0){value.texts[(a-0x1090u)/16].clear();return;}
            if(a>=0x10f0u && a<0x1140u && (a-0x10f0u)%16==0){value.sounds[(a-0x10f0u)/16].clear();return;}
            throw std::out_of_range("Player Role text initialize");
        }
    } runtime(result,role.Number("RACE"));
    (void)GameDataRoleRecord::Initialize(0x1090u,runtime);
    constexpr std::array names{"RA_NAME","RA_ICON","RA_MODEL","RA_TEXTURE"};
    constexpr std::array favors{"ePT_TIANHE_FAVOR","ePT_LINSHA_FAVOR","ePT_MENGLI_FAVOR","ePT_ZIYING_FAVOR"};
    constexpr std::array sounds{"SOUND_WOUNDED1","SOUND_WOUNDED2","SOUND_WOUNDED3"};
    for(std::size_t i=0;i<names.size();++i)result.texts[i]=role.Text(names[i]);
    for(std::size_t i=0;i<favors.size();++i)result.words[i]=role.Number(favors[i]);
    for(std::size_t i=0;i<sounds.size();++i)result.sounds[i]=role.Text(sounds[i]);
    result.words[5]=role.Number("ROLE_ID");result.words[6]=role.Number("PHYSICAL_ATK_TARGET");result.words[7]=role.Number("PHYSICAL_ATK_RANGE");
    if(!GameDataRoleRecord::NormalizeAndValidate(0x1000u,runtime))throw std::invalid_argument("invalid Player Role record");
    return result;
}
}
void ScenePlayerCombatSource::SetModel(std::string model) {
    if(!ready_)throw std::logic_error("player model requires initialized Combat source");
    role_.texts[2]=std::move(model);
}
void ScenePlayerCombatSource::Initialize(const RoleRecord& role,const PlayerProgress& progress) {
    auto next_role=InitializeRole(role);
    PlayerActorState next;
    Defaults defaults(next);
    (void)ScriptSkillCollection::Initialize(0x1000u,defaults);
    for(const auto& field:NativePlayerBasicFieldSchema::Build()) {
        if(field.slot_offset<0x658u || field.slot_offset-0x658u>=336u || (field.slot_offset-0x658u)%4)throw std::logic_error("Player source schema offset");
        const auto match=std::find_if(role.Fields().begin(),role.Fields().end(),[&](const auto& f){return f.name==field.name;});
        if(match==role.Fields().end())continue;
        std::uint32_t bits;
        if(field.type==2u) {
            const auto* value=std::get_if<float>(&match->value);
            if(!value)throw std::logic_error("Player BASIC float type mismatch");
            bits=std::bit_cast<std::uint32_t>(*value);
        } else {
            const auto* value=std::get_if<std::uint32_t>(&match->value);
            if(!value)throw std::logic_error("Player BASIC integer type mismatch");
            bits=*value;
        }
        next.base[(field.slot_offset-0x658u)/4]=bits;next.current[(field.slot_offset-0x658u)/4]=bits;
    }
    state_=std::move(next);role_=std::move(next_role);collections_={};ready_=true;
    UpdateProgress(progress);
}
void ScenePlayerCombatSource::UpdateProgress(const PlayerProgress& p) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    if(std::any_of(p.element_bonus.begin(),p.element_bonus.end(),[](auto value){return value!=0;}))
        throw std::logic_error("Player element bonus source is not bound");
    WriteStats(state_.base,p.base);WriteStats(state_.current,p.effective);
    state_.base[55]=std::bit_cast<std::uint32_t>(p.level);
    state_.base[56]=std::bit_cast<std::uint32_t>(p.experience);
    WriteCurrent(state_.current,p);
    const auto maximum=std::bit_cast<std::int32_t>(p.effective.core[0]);
    state_.current[77]=static_cast<std::uint32_t>(p.hp<=0?3:CombatHealthState(p.hp,maximum));
}
void ScenePlayerCombatSource::SetPriority(std::uint32_t value) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    GameObjectPropertyState object;
    std::copy(state_.base.begin(),state_.base.end(),object.words.begin()+1);
    std::copy(state_.current.begin(),state_.current.end(),object.words.begin()+85);
    (void)GameObjectPropertyAccess::Set167And83(object,value);
    std::copy_n(object.words.begin()+1,84,state_.base.begin());
    std::copy_n(object.words.begin()+85,84,state_.current.begin());
}
const PlayerActorState& ScenePlayerCombatSource::State() const {
    if(!ready_)throw std::logic_error("Player source not initialized");
    return state_;
}
void ScenePlayerCombatSource::SetTurnValue(std::uint32_t index,std::optional<std::uint32_t> value){
    if(!ready_)throw std::logic_error("Player source not initialized");
    state_.turn_values.at(index)=value;
}
void ScenePlayerCombatSource::ApplyCombatState(PlayerActorState state,PlayerRoleState role,PlayerCollections collections){
    if(!ready_)throw std::logic_error("Player source not initialized");
    state_=std::move(state);role_=std::move(role);collections_=std::move(collections);
}
void ScenePlayerCombatSource::RestoreSavedRecords(
    const std::array<std::uint32_t,84>& base,
    const std::array<std::uint32_t,84>& current) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    state_.base=base;
    state_.current=current;
}
void ScenePlayerCombatSource::RestoreSavedRoleAndCollections(
    const PlayerRoleState& role, const PlayerCollections& collections) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    role_=role;
    collections_=collections;
}
const PlayerRoleState& ScenePlayerCombatSource::Role() const {
    if(!ready_)throw std::logic_error("Player source not initialized");
    return role_;
}
const PlayerCollections& ScenePlayerCombatSource::Collections() const {
    if(!ready_)throw std::logic_error("Player source not initialized");
    return collections_;
}
void ScenePlayerCombatSource::LearnStunt(std::uint32_t id) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    auto& learned=collections_.learned;
    // Original FixedSortedValueArray's descriptor is at player+0x938+0xa0.
    const auto compare=[](auto a,auto b){return std::bit_cast<std::int32_t>(a)<std::bit_cast<std::int32_t>(b);};
    const auto position=std::lower_bound(learned.begin(),learned.end(),id,compare);
    if(position==learned.end() || *position!=id)learned.insert(position,id);
}
void ScenePlayerCombatSource::SetSkillForbidden(std::int32_t id,bool forbidden) {
    if(!ready_)throw std::logic_error("Player source not initialized");
    // Original ConditionValueArray appends new entries and erases in place.
    auto& skills=collections_.forbidden;
    const auto it=std::find(skills.begin(),skills.end(),id);
    if(forbidden && it==skills.end())skills.push_back(id);
    else if(!forbidden && it!=skills.end())skills.erase(it);
}
void ScenePlayerCombatSource::AdoptTimed(PlayerSkillContext skill) {
    if(!ready_ || !skill.context)throw std::invalid_argument("invalid Player timed skill context");
    state_.timed.push_back(skill);
}
void ScenePlayerCombatSource::AdoptPermanent(PlayerSkillContext skill) {
    if(!ready_ || !skill.context)throw std::invalid_argument("invalid Player permanent skill context");
    state_.permanent.push_back(skill);
}
PlayerActorState CopyPlayerActorState(const ScenePlayerCombatSource& source) {
    const auto& input=source.State();PlayerActorState output;
    class Copy final : public IActorManagerPlayerActorStateCopyRuntime {
    public:
        const PlayerActorState& input;PlayerActorState& output;
        Copy(const PlayerActorState& i,PlayerActorState& o):input(i),output(o) {}
        void CopyBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n) override {
            if(n!=336)throw std::logic_error("Player actor copy size");
            if(d==0x2004u && s==0x1004u)output.base=input.base;
            else if(d==0x2154u && s==0x1154u)output.current=input.current;
            else throw std::logic_error("Player actor copy range");
        }
        void CopyProperty2(std::uint32_t d,std::uint32_t s) override {
            if(d!=0x22a4u || s!=0x12a4u)throw std::logic_error("Player timed skill copy");
            output.timed=input.timed;
        }
        void CopyProperty(std::uint32_t d,std::uint32_t s) override {
            if(d!=0x22b4u || s!=0x12b4u)throw std::logic_error("Player permanent skill copy");
            output.permanent=input.permanent;
        }
    } runtime(input,output);
    ActorManagerPlayerDataTransfer::CopyActorState(0x2000u,0x1000u,runtime);
    // CopyFromSource also transfers the two words immediately after the lists.
    output.turn_values=input.turn_values;
    return output;
}
PlayerRoleState CopyPlayerRoleData(const ScenePlayerCombatSource& source) {
    const auto& input=source.Role();PlayerRoleState output;
    class Copy final : public IActorManagerPlayerRoleCopyRuntime {
    public:
        const PlayerRoleState& input;PlayerRoleState& output;
        Copy(const PlayerRoleState& i,PlayerRoleState& o):input(i),output(o) {}
        std::uint32_t ReadWord(std::uint32_t a) override {
            if(a<0x1a38u || a>0x1a54u || (a-0x1a38u)%4)throw std::out_of_range("Player Role copy read");
            return input.words[(a-0x1a38u)/4];
        }
        void WriteWord(std::uint32_t a,std::uint32_t value) override {
            if(a<0x2498u || a>0x24b4u || (a-0x2498u)%4)throw std::out_of_range("Player Role copy write");
            output.words[(a-0x2498u)/4]=value;
        }
        void AssignText(std::uint32_t d,std::uint32_t s) override {
            if(s>=0x19f8u && s<0x1a38u && (s-0x19f8u)%16==0 && d==0x2458u+s-0x19f8u){output.texts[(s-0x19f8u)/16]=input.texts[(s-0x19f8u)/16];return;}
            if(s>=0x1a58u && s<0x1aa8u && (s-0x1a58u)%16==0 && d==0x24b8u+s-0x1a58u){output.sounds[(s-0x1a58u)/16]=input.sounds[(s-0x1a58u)/16];return;}
            throw std::out_of_range("Player Role text copy");
        }
    } runtime(input,output);
    ActorManagerPlayerDataTransfer::CopyRoleData(0x2000u,0x1000u,runtime);
    return output;
}
PlayerCollections CopyPlayerCollections(const PlayerCollections& input) {
    PlayerCollections output;
    class Copy final : public IActorManagerPlayerCollectionCopyRuntime {
    public:
        const PlayerCollections& input;PlayerCollections& output;
        Copy(const PlayerCollections& i,PlayerCollections& o):input(i),output(o) {}
        void CopyArray(std::uint32_t d,std::uint32_t s) override {
            if(s>=0x1938u && s<0x1988u && (s-0x1938u)%16==0 && d==0x2398u+s-0x1938u) {
                auto i=(s-0x1938u)/16;output.indexed[i]=input.indexed[i];return;
            }
            if(s==0x19d8u && d==0x2438u){output.learned=input.learned;return;}
            if(s==0x19e8u && d==0x2448u){output.forbidden=input.forbidden;return;}
            throw std::logic_error("Player collection copy range");
        }
        void CopyCollectionProperty(std::uint32_t d,std::uint32_t s) override {
            if(s<0x1988u || s>=0x19d8u || (s-0x1988u)%16 || d!=0x23e8u+s-0x1988u)
                throw std::logic_error("Player collection property copy range");
            auto i=(s-0x1988u)/16;output.properties[i]=input.properties[i];
        }
    } runtime(input,output);
    ActorManagerPlayerDataTransfer::CopyCollections(0x2000u,0x1000u,runtime);
    return output;
}
PlayerCollections CopyPlayerCollections(const ScenePlayerCombatSource& source) {
    return CopyPlayerCollections(source.Collections());
}
}
