#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_snapshot_property.h"

#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/characters/actor_manager_property_events.h"
#include "core/characters/actor_manager_skill_action.h"
#include "core/characters/actor_manager_skill_events.h"
#include "core/characters/actor_damage_event_setters.h"
#include "core/combat/combat_action_effects.h"
#include "core/combat/combat_effect_handle_action.h"
#include "core/effects/effect_handle.h"
#include "core/combat/combat_event_object_builder.h"
#include "core/combat/combat_event_object_record.h"
#include "core/combat/combat_event_outcome.h"
#include "core/combat/combat_event_property.h"
#include "core/combat/combat_float_comparison_event.h"
#include "core/combat/combat_probability_calculator.h"
#include "core/combat/combat_probability_outcome.h"
#include "core/combat/combat_target_event_handler.h"
#include "core/session/game_manager_property_access.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/characters/native_player_field_schema.h"
#include "core/characters/actor_manager_combat_actor.h"
#include "core/characters/actor_manager_player_combat_actor.h"
#include "core/combat/native_skill_numeric.h"
#include "core/base/random_number_generator.h"
#include "core/scripting/script_skill_collection.h"
#include "core/combat/skill_system_dispatch.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kActorAddressBase=0x20000000u;
constexpr std::uint32_t kSnapshotAddressBase=0x40000000u;
constexpr std::uint32_t kRecordAddressBase=0x60000000u;
constexpr std::uint32_t kPayloadAddressBase=0x70000000u;
constexpr std::uint32_t kAddressStride=0x1000u;
constexpr std::uint32_t kActorStateOffset=340u;
constexpr std::size_t kMaxEventPayloadWords=5u;

std::int32_t Truncate32(float value) {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(TruncateSkillFloat(value)));
}

std::uint32_t FloatWord(float value) { return std::bit_cast<std::uint32_t>(value); }

} // namespace

struct CombatSkillExecution::Impl final {
    struct ActorRef final { std::uint32_t id{},offset{}; };
    struct EventRecord final { std::array<std::uint32_t,3> words{}; };
    struct EventPayload final {
        std::array<std::uint32_t,kMaxEventPayloadWords> words{};
        std::size_t count{};
    };
    struct SkillContextLease final {
        std::uint32_t owner{},skill{},context{};
        CombatActorRegistry::Lease lease;
    };

    CombatSkillSystemOwner& owner;
    CombatActorRegistry& registry;
    NativeScriptEventRouter& events;
    RandomNumberGenerator& random;
    std::map<std::uint32_t,std::unique_ptr<CombatPropertyChainOwner>> properties;
    std::map<std::uint32_t,ActorSkillActionSnapshot*> snapshots;
    std::map<std::uint32_t,EventRecord> records;
    std::map<std::uint32_t,EventPayload> payloads;
    std::vector<SkillContextLease> skill_context_leases;
    std::vector<NativePlayerBasicField> basic{NativePlayerBasicFieldSchema::Build()};
    std::vector<ScriptBindingSpec> bindings{NativePlayerFieldSchema::ScriptBindings()};
    std::uint32_t random_draws{},snapshot_serial{},record_serial{},payload_serial{};
    unsigned dispatch_depth{};
    CombatActorEffectOwner* actor_effects{};
    CombatStageEntry* outcome_targets{};
    DamageCallback skill_damage;
    LootItemTransfer transfer_item;
    LootMoneyTransfer transfer_money;
    bool closed{},execution_bound{};

    Impl(CombatSkillSystemOwner& system,CombatActorRegistry& actors,
         NativeScriptEventRouter& router,RandomNumberGenerator& rng)
        :owner(system),registry(actors),events(router),random(rng) {
        if(!owner.IsConstructed())throw std::logic_error("Combat SkillSystem must be constructed before actor execution");
        if(&rng != &owner.Random())throw std::invalid_argument("Combat Skill execution requires the SkillSystem RNG");
        for(const auto actor:registry.ActorIds())
            properties.emplace(actor,std::make_unique<CombatPropertyChainOwner>(registry,actor));
    }

    ~Impl() { Close(); }

    static std::uint32_t Address(std::uint32_t base,std::uint32_t identity) {
        if(identity>(std::numeric_limits<std::uint32_t>::max()-base)/kAddressStride)
            throw std::overflow_error("Combat Skill logical address space exhausted");
        return base+identity*kAddressStride;
    }
    std::uint32_t ActorAddress(std::uint32_t identity) const {
        if(!registry.Contains(identity) || !properties.contains(identity))throw std::out_of_range("unknown Combat Skill actor");
        return Address(kActorAddressBase,identity);
    }
    ActorRef ResolveActorAddress(std::uint32_t address) const {
        if(address<kActorAddressBase)return {};
        const auto relative=address-kActorAddressBase;
        const auto identity=relative/kAddressStride;
        const auto offset=relative%kAddressStride;
        if(!registry.Contains(identity) || !properties.contains(identity))return {};
        return {identity,offset};
    }
    CombatPropertyChainOwner& Property(std::uint32_t actor) {
        const auto it=properties.find(actor);
        if(it==properties.end() || !registry.Contains(actor))
            throw std::out_of_range("Combat actor property owner is absent");
        return *it->second;
    }
    PlayerActorState State(std::uint32_t actor) const {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor");
        if(registry.Kind(actor)==CombatActorKind::player)return registry.Player(actor).ActorState();
        return registry.Monster(actor).ActorState();
    }
    std::uint32_t ReadCurrentProperty(std::uint32_t actor,std::uint32_t index) const {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor");
        if(registry.Kind(actor)==CombatActorKind::player)return registry.Player(actor).CurrentPropertyWord(index);
        return registry.Monster(actor).CurrentPropertyWord(index);
    }
    std::int32_t CurrentStat(std::uint32_t actor,std::uint32_t index) const {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor");
        if(registry.Kind(actor)==CombatActorKind::player)return registry.Player(actor).CurrentStat(index);
        return registry.Monster(actor).CurrentStat(index);
    }
    std::int32_t SetCurrentStat(std::uint32_t actor,std::uint32_t index,std::int32_t value) {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor");
        if(registry.Kind(actor)==CombatActorKind::player)return registry.Player(actor).SetCurrentStat(index,value);
        return registry.Monster(actor).SetCurrentStat(index,value);
    }
    std::int32_t HealthState(std::uint32_t actor) const {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor");
        if(registry.Kind(actor)==CombatActorKind::player)return std::bit_cast<std::int32_t>(State(actor).current[77]);
        return registry.Monster(actor).HealthState();
    }
    std::uint32_t StateWord(std::uint32_t actor,std::uint32_t index) const {
        if(index>=84u)throw std::out_of_range("Combat Skill actor state word");
        return State(actor).current[index];
    }
    std::uint32_t ReadActorAddress(ActorRef actor) const {
        const auto& state=State(actor.id);
        if(actor.offset==0u)
            return registry.Kind(actor.id)==CombatActorKind::player
                ? ActorManagerPlayerCombatActor::kVtable
                : ActorManagerCombatActor::kVtable;
        if(actor.offset>=kActorStateOffset && actor.offset<kActorStateOffset+336u && (actor.offset-kActorStateOffset)%4u==0u)
            return state.current[(actor.offset-kActorStateOffset)/4u];
        if(actor.offset>=4u && actor.offset<340u && (actor.offset-4u)%4u==0u)
            return state.base[(actor.offset-4u)/4u];
        if(actor.offset==640u)return state.current[75u];
        throw std::out_of_range("unsupported Combat actor image read: actor="+
            std::to_string(actor.id)+" offset="+std::to_string(actor.offset)+
            " address="+std::to_string(ActorAddress(actor.id)+actor.offset));
    }
    std::uint32_t SnapshotAddress(ActorSkillActionSnapshot& snapshot) {
        if(snapshot_serial>=0x000fffffu)throw std::overflow_error("Combat Skill snapshot address space exhausted");
        const auto address=Address(kSnapshotAddressBase,++snapshot_serial);
        snapshots.emplace(address,&snapshot);
        try { owner.RegisterExecutionToken(*owner_execution,address); }
        catch(...) {snapshots.erase(address);throw;}
        return address;
    }
    void RetireSnapshot(std::uint32_t address) {
        owner.UnregisterExecutionToken(*owner_execution,address);snapshots.erase(address);
    }
    ActorSkillActionSnapshot& Snapshot(std::uint32_t address) const {
        const auto base=address&~(kAddressStride-1u);
        const auto it=snapshots.find(base);
        if(it==snapshots.end())throw std::invalid_argument("foreign Combat Skill snapshot");
        return *it->second;
    }
    std::uint32_t ReadSnapshotAddress(std::uint32_t address) const {
        const auto& snapshot=Snapshot(address);
        const auto offset=address& (kAddressStride-1u);
        if(offset>=4u && offset<340u && (offset-4u)%4u==0u) {
            std::uint32_t value{};
            std::memcpy(&value,snapshot.primary.data()+offset-4u,sizeof(value));
            return value;
        }
        if(offset>=340u && offset<676u && (offset-340u)%4u==0u)
            return snapshot.conditions[(offset-340u)/4u];
        throw std::out_of_range("unsupported Combat Skill snapshot read: address="+
            std::to_string(address)+" offset="+std::to_string(offset));
    }
    void WriteSnapshotProperty(std::uint32_t address,std::uint32_t index,std::uint32_t bits) {
        auto& snapshot=Snapshot(address);
        SetCombatSkillSnapshotGroup4(snapshot.primary, snapshot.conditions,
            std::bit_cast<std::int32_t>(index), std::bit_cast<float>(bits));
    }

    std::uint32_t ReadWord(std::uint32_t address) {
        if(address>=kRecordAddressBase && address<kRecordAddressBase+0x100000u) {
            const auto base=address&~(kAddressStride-1u);
            const auto found=records.find(base);
            if(found==records.end())throw std::out_of_range("foreign Combat event record read");
            return found->second.words[(address-base)/4u];
        }
        const auto actor=ResolveActorAddress(address);
        if(actor.id && actor.offset==800u)
            return Property(actor.id).PropertyRoot();
        if(actor.id)return ReadActorAddress(actor);
        if(address>=kSnapshotAddressBase && address<kSnapshotAddressBase+0x100000u)
            return ReadSnapshotAddress(address);
        try {
            return owner.ReadSkillWord(address);
        } catch (const std::exception& error) {
            throw std::out_of_range("unsupported Combat Skill image read: address="+
                std::to_string(address)+" reason="+error.what());
        }
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) {
        if(address>=kRecordAddressBase && address<kRecordAddressBase+0x100000u) {
            const auto base=address&~(kAddressStride-1u);
            const auto found=records.find(base);
            if(found==records.end())throw std::out_of_range("foreign Combat event record write");
            found->second.words[(address-base)/4u]=value;
            return;
        }
        throw std::logic_error("unsupported Combat Skill image write: address="+
            std::to_string(address)+" value="+std::to_string(value));
    }
    std::uint8_t ReadByte(std::uint32_t address) {
        if(address>=kRecordAddressBase && address<kRecordAddressBase+0x100000u) {
            const auto word=ReadWord(address&~3u);
            return static_cast<std::uint8_t>(word>>((address&3u)*8u));
        }
        try {
            return owner.ReadSkillByte(address);
        } catch (const std::exception& error) {
            throw std::out_of_range("unsupported Combat Skill image byte read: address="+
                std::to_string(address)+" reason="+error.what());
        }
    }
    std::uint32_t RandomNumber() { ++random_draws;return random.Next(); }
    static std::int32_t FloatToInt(float value) { return Truncate32(value); }
    static std::int64_t FloatToInt64(float value) { return TruncateSkillFloat(value); }
    float ReadEventAttribute(std::uint32_t event,std::uint32_t actor_data) {
        const auto actor_address=actor_data-kActorStateOffset;
        const auto actor=ResolveActorAddress(actor_address);
        if(!actor.id)throw std::invalid_argument("Combat event value receiver is not registered");
        const auto token=owner.ReadSkillWord(event+4u);
        return Property(actor.id).ReadEventAttribute(actor.id,token);
    }
    std::uint32_t GameTokenForBinding(std::uint32_t binding_token) const {
        if(binding_token<2000u || binding_token-2000u>=bindings.size())
            throw std::invalid_argument("Combat event binding token");
        const auto& name=bindings[binding_token-2000u].name;
        const auto field=std::find_if(basic.begin(),basic.end(),[&](const auto& entry){return entry.name==name;});
        if(field==basic.end())throw std::logic_error("Combat event binding field has no BASIC property: "+name);
        return 1000u+static_cast<std::uint32_t>(field-basic.begin());
    }
    std::int32_t WriteEventAttribute(std::uint32_t event,std::uint32_t actor,
                                     std::uint32_t bits) {
        const auto token=owner.ReadSkillWord(event+8u);
        return Property(actor).WriteEventAttribute(actor,token,bits);
    }
    std::uint32_t NewRecord() {
        if(record_serial>=0x000fffffu)throw std::overflow_error("Combat event record address space exhausted");
        const auto address=Address(kRecordAddressBase,++record_serial);
        if(!records.emplace(address,EventRecord{}).second)std::terminate();
        return address;
    }
    std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,
                           std::uint32_t mode) {
        if(mode!=1u || values.empty() || values.size()>kMaxEventPayloadWords)
            throw std::invalid_argument("Combat Skill notification event payload");
        if(payload_serial>=0x000fffffu)throw std::overflow_error("Combat Skill event payload space exhausted");
        const auto token=Address(kPayloadAddressBase,++payload_serial);
        EventPayload payload;payload.count=values.size();
        std::copy(values.begin(),values.end(),payload.words.begin());
        payloads.emplace(token,payload);
        struct Pop final { std::map<std::uint32_t,EventPayload>& values;std::uint32_t token;~Pop(){values.erase(token);} } pop{payloads,token};
        return events.Dispatch(name,token);
    }
    void Close() noexcept {
        if(closed)return;
        if(dispatch_depth || !skill_context_leases.empty() || !snapshots.empty())std::terminate();
        if(execution_bound) {
            try {
                for(const auto& [actor,property]:properties) {
                    (void)property;owner.UnregisterExecutionToken(*owner_execution,ActorAddress(actor));
                }
                owner.UnbindExecution(*owner_execution);
            }
            catch(...) { std::terminate(); }
            execution_bound=false;
        }
        properties.clear();snapshots.clear();records.clear();payloads.clear();
        skill_context_leases.clear();closed=true;
    }
    ICombatSkillExecutionCallbacks* owner_execution{};

    struct ProbabilityRuntime final : ICombatProbabilityRuntime {
        Impl& p;explicit ProbabilityRuntime(Impl& owner):p(owner){}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
        std::uint32_t GameDatabase()override{throw std::logic_error("Combat skill probability uses original shared records");}
        float FloatArrayElement(std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat skill probability has no legacy table image");}
        float DatabaseFactor(std::uint32_t)override{throw std::logic_error("Combat skill action does not query formula factors");}
        std::uint32_t RandomNumber()override{return p.RandomNumber();}
        std::int32_t ActorStat(std::uint32_t actor,std::uint32_t index)override{
            const auto ref=p.ResolveActorAddress(actor);if(!ref.id)throw std::invalid_argument("probability actor handle");
            if(p.registry.Kind(ref.id)==CombatActorKind::player)return p.registry.Player(ref.id).Stat(index);
            constexpr std::array names{"CA_MAX_HP","CA_ADDITIONAL_RAGE","CA_MAX_MP",
                "CA_PHYSICAL","CA_TOUGHNESS","CA_SPEED","CA_LUCKY","CA_WILL"};
            if(index>=names.size())throw std::out_of_range("Combat Monster base stat index");
            const auto* value=p.registry.Monster(ref.id).BaseProperties().Find(names[index]);
            if(!value || !std::holds_alternative<std::uint32_t>(*value))
                throw std::logic_error("Combat Monster base stat is absent");
            return std::bit_cast<std::int32_t>(std::get<std::uint32_t>(*value));
        }
    };
    struct PropertyDispatch final : IActorManagerPropertyEventDispatchRuntime {
        Impl& p;explicit PropertyDispatch(Impl& owner):p(owner){}
        std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,
                               std::uint32_t mode)override{return p.Dispatch(name,values,mode);}
    };
    struct SkillEventRuntime final : IActorManagerSkillEventRuntime {
        Impl& p;explicit SkillEventRuntime(Impl& owner):p(owner){}
        void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("Combat Skill actor byte setter is not bound");}
        std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,
                               std::uint32_t mode)override{return p.Dispatch(name,values,mode);}
    };

    struct EventRuntime final : ICombatEventObjectBuildRuntime,
        ICombatEventObjectRecordRuntime,ICombatEventPropertyRuntime {
        Impl& p;explicit EventRuntime(Impl& owner):p(owner){}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        void WriteWord(std::uint32_t address,std::uint32_t value)override{p.WriteWord(address,value);}
        std::uint8_t ReadByte(std::uint32_t address)override{return p.ReadByte(address);}
        void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("Combat Skill event guard write is not bound");}
        double ReadEventValue(std::uint32_t event,std::uint32_t source)override{return p.ReadEventAttribute(event,source);}
        float GetAsAttribute(EventAttributeValue& value,std::uint32_t property)override {
            const auto actor_address=value.value_bits;
            auto actor=p.ResolveActorAddress(actor_address);
            if(!actor.id && actor_address>=kActorStateOffset)
                actor=p.ResolveActorAddress(actor_address-kActorStateOffset);
            if(!actor.id)throw std::invalid_argument("Combat event attribute actor");
            const auto token=property>=2000u?p.GameTokenForBinding(property):property;
            return p.Property(actor.id).ReadEventAttribute(actor.id,token);
        }
        int SetFromAttribute(EventAttributeValue& value,std::uint32_t property,std::uint32_t bits)override {
            const auto actor=p.ResolveActorAddress(value.value_bits);
            if(!actor.id)throw std::invalid_argument("Combat event setter actor");
            return p.Property(actor.id).WriteEventAttribute(actor.id,property,bits,[&](std::uint32_t group){p.CleanupConditional(actor.id,group,true);});
        }
        bool ResetWaitable(std::uint32_t)override{throw std::logic_error("Combat events have no waitable owner");}
        std::uint32_t ApplyModeZero(std::uint32_t event,std::uint32_t actor,std::uint32_t bits)override {
            return static_cast<std::uint32_t>(CombatEventProperty::IncrementFloatProperty(event,actor,
                std::bit_cast<float>(bits),*this));
        }
        std::uint32_t ApplyModeOne(std::uint32_t event,std::uint32_t actor,std::uint32_t bits)override {
            return static_cast<std::uint32_t>(CombatEventProperty::SetIntProperty(event,actor,bits,*this));
        }
        std::uint32_t Query(std::uint32_t event,std::uint32_t address,std::uint32_t multiplier)override {
            return CombatEventProperty::MultiplyFloatProperty(event,address,
                std::bit_cast<float>(multiplier),*this)?1u:0u;
        }
    };

    struct ActionRuntime final : IActorManagerSkillActionRuntime {
        Impl& p;ProbabilityRuntime probability;
        explicit ActionRuntime(Impl& owner):p(owner),probability(owner){}
        std::uint32_t FindSkill(std::uint32_t id)override{return p.owner.FindSkill(std::bit_cast<std::int32_t>(id));}
        bool CheckRandom(std::uint32_t actor,std::uint32_t index)override {
            return CombatProbabilityCalculator::CheckPrimaryRandomCondition(actor+kActorStateOffset,index,probability);
        }
        std::uint32_t CurrentState(std::uint32_t actor)override {
            const auto ref=p.ResolveActorAddress(actor);if(!ref.id)throw std::invalid_argument("Combat action actor");
            return p.StateWord(ref.id,75u);
        }
        void InvokeSpecial(std::uint32_t actor,std::uint32_t target,std::uint32_t skill,std::uint32_t index)override {
            const std::array values{actor+716u,target,skill,index};
            (void)p.Dispatch("ae_immunity_state_a",values,1u);
        }
        ActorSkillActionSnapshot CaptureState(std::uint32_t actor)override {
            const auto ref=p.ResolveActorAddress(actor);if(!ref.id)throw std::invalid_argument("Combat action snapshot actor");
            const auto state=p.State(ref.id);ActorSkillActionSnapshot result;
            std::memcpy(result.primary.data(),state.base.data(),result.primary.size());
            result.conditions=state.current;
            return result;
        }
        void ProcessSkillChain(std::uint32_t skill,ActorSkillActionSnapshot& target,
                               ActorSkillActionSnapshot& actor)override {
            const auto target_address=p.SnapshotAddress(target);
            struct Retire final {
                Impl& p;std::uint32_t first,second;
                ~Retire(){if(second)p.RetireSnapshot(second);p.RetireSnapshot(first);}
            } retire{p,target_address,0};
            const auto actor_address=p.SnapshotAddress(actor);retire.second=actor_address;
            p.owner.ProcessSkillRecord(skill,target_address,target_address,
                                       actor_address);
        }
        bool CheckRandomExtended(std::uint32_t actor,std::uint32_t threshold)override {
            return CombatProbabilityCalculator::CheckSecondaryRandomCondition(actor+kActorStateOffset,threshold,probability);
        }
        void InvokeFollowup(std::uint32_t actor,std::uint32_t target,std::uint32_t skill,
                            std::uint32_t threshold)override {
            const std::array values{actor+716u,target,skill,threshold};
            (void)p.Dispatch("ae_immunity_state_b",values,1u);
        }
        std::uint32_t ProcessComplexList(std::uint32_t actor,std::uint32_t skill,
                                        std::uint32_t target)override {
            const auto receiver=p.ResolveActorAddress(actor),context=p.ResolveActorAddress(target);
            if(!receiver.id || !context.id)throw std::invalid_argument("Combat action skill context actor");
            const auto id=std::bit_cast<std::int32_t>(p.owner.ReadSkillWord(skill));
            const auto permanent=p.owner.ReadSkillWord(skill+12u)==0xffffffffu;
            CombatOwnedSkill owned{id,context.id,permanent,0u};
            auto lease=p.registry.Retain(context.id);
            p.skill_context_leases.push_back({receiver.id,std::bit_cast<std::uint32_t>(id),context.id,std::move(lease)});
            try {
                if(p.registry.Kind(receiver.id)==CombatActorKind::player)p.registry.Player(receiver.id).Skills().Adopt(owned);
                else p.registry.Monster(receiver.id).Skills().Adopt(owned);
            } catch(...) {
                p.skill_context_leases.pop_back();
                throw;
            }
            return 1u;
        }
    };

    void SetScalarValue(std::uint32_t actor,std::uint32_t index,std::uint32_t bits) {
        if(index>4u)throw std::out_of_range("Combat scalar index");
        const auto address=ActorAddress(actor);
        class Runtime final : public IActorDamageEventRuntime {
            Impl& p;std::uint32_t actor_,address_;std::array<std::uint32_t,3> record_{};
        public:
            Runtime(Impl& p,std::uint32_t actor,std::uint32_t address):p(p),actor_(actor),address_(address){}
            std::uint32_t ReadWord(std::uint32_t a)override {
                if(a==0x8b6314u || a==0x8b5fc0u)return 1u;
                if(a>=0x100u && a<0x10cu && !(a%4u))return record_[(a-0x100u)/4u];
                throw std::out_of_range("Combat scalar event read");
            }
            void WriteWord(std::uint32_t a,std::uint32_t v)override {
                if(a>=address_+584u && a<=address_+600u && (a-address_-584u)%4u==0u) {
                    const auto index=(a-address_-584u)/4u;
                    if(p.registry.Kind(actor_)==CombatActorKind::player)p.registry.Player(actor_).WriteScalarRaw(index,v);
                    else p.registry.Monster(actor_).WriteScalarRaw(index,v);
                    return;
                }
                if(a>=0x100u && a<0x10cu && !(a%4u)){record_[(a-0x100u)/4u]=v;return;}
                throw std::out_of_range("Combat scalar event write");
            }
            std::uint32_t TemporaryRecord()override{return 0x100u;}
            std::uint32_t EventRouter()override{return 1u;}
            void DispatchEvent(std::uint32_t router,std::uint32_t key,std::uint32_t record,std::uint32_t mode)override {
                if(router!=1u || key!=1u || record!=0x100u || mode!=1u || record_[0]!=address_+716u)
                    throw std::invalid_argument("Combat scalar event identity");
                (void)p.Dispatch(p.registry.Kind(actor_)==CombatActorKind::player?"re_attr_float_ext_changed":"me_attr_float_ext_changed",record_,mode);
            }
            double ActorFloatVirtual(std::uint32_t a,std::uint32_t slot,std::uint32_t i)override {
                if(a!=address_ || slot!=40u || i>4u)throw std::invalid_argument("Combat scalar float query");
                return static_cast<double>(std::bit_cast<float>(p.Property(actor_).ReadActorStateWord(actor_,i)));
            }
            void ResetTemporaryHandle(std::uint32_t&,std::uint32_t&)override{throw std::logic_error("unexpected scalar handle");}
            std::int32_t ActorStateVirtual(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected scalar state query");}
            std::int32_t ActorIntVirtual(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected scalar integer query");}
            void ActorVoidVirtual(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected scalar callback");}
            void SetValidatedProperty(std::uint32_t,std::uint32_t,std::int32_t)override{throw std::logic_error("unexpected scalar validated write");}
            void UpdateHealthStatus(std::uint32_t)override{throw std::logic_error("unexpected scalar health update");}
        } runtime(*this,actor,address);
        if(registry.Kind(actor)==CombatActorKind::player)
            (void)ActorDamageEventSetters::SetCountFloat584(address,static_cast<std::int32_t>(index),std::bit_cast<float>(bits),runtime);
        else (void)ActorDamageEventSetters::SetFloat584(address,static_cast<std::int32_t>(index),std::bit_cast<float>(bits),runtime);
    }

    struct SnapshotScalar final : ICombatScalarEffectsRuntime {
        Impl& p;explicit SnapshotScalar(Impl& owner):p(owner){}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::int64_t FloatToInt(float value)override{return TruncateSkillFloat(value);}
        std::int32_t SetProperty(std::uint32_t target,std::uint32_t kind,std::uint32_t value)override {
            if(target>=kSnapshotAddressBase && target<kSnapshotAddressBase+0x100000u){p.WriteSnapshotProperty(target,kind,value);return static_cast<std::int32_t>(kind);}
            const auto actor=p.ResolveActorAddress(target);if(!actor.id)throw std::invalid_argument("Combat scalar actor");
            p.SetScalarValue(actor.id,kind,value);
            return static_cast<std::int32_t>(kind);
        }
    };

    struct Outcome final : ICombatProbabilityOutcomeRuntime,
                          ICombatProbabilityOutcomeExtendedRuntime {
        Impl& p;
        explicit Outcome(Impl& owner):p(owner){}
        std::uint32_t RandomNumber()override{return p.RandomNumber();}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::int32_t FloatToInt(float value)override{return Truncate32(value);}
        std::int32_t ApplyOutcome(std::uint32_t target,std::int32_t id,std::uint32_t context)override {
            ActionRuntime action(p);
            return ActorManagerSkillAction::Process(target,std::bit_cast<std::uint32_t>(id),context,action);
        }
        float QueryEventValue(std::uint32_t event,std::uint32_t actor_data)override{return p.ReadEventAttribute(event,actor_data);}
        std::uint32_t LookupEvent(std::int32_t index)override{return p.owner.PropertyEvent(std::bit_cast<std::uint32_t>(index));}
    };

    struct Comparison final : ICombatFloatComparisonEventRuntime {
        Impl& p;explicit Comparison(Impl& owner):p(owner){}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::int32_t FloatToInt(float value)override{return Truncate32(value);}
        std::uint32_t LookupEvent(std::int32_t index)override{return p.owner.PropertyEvent(std::bit_cast<std::uint32_t>(index));}
        double ReadEventValue(std::uint32_t event,std::uint32_t context_address)override{return p.ReadEventAttribute(event,context_address);}
        void OnEqualZero(std::uint32_t context,std::uint32_t source)override {
            const auto receiver=p.ResolveActorAddress(context);if(!receiver.id)throw std::invalid_argument("Combat immunity actor");
            const std::array values{context+716u};(void)p.Dispatch("ae_immunity_normal",values,1u);
            (void)source;
        }
        void Dispatch(std::uint32_t source,std::int32_t id,std::uint32_t context)override {
            p.TriggerSkillForTarget(source,std::bit_cast<std::uint32_t>(id),context);
        }
    };

    struct TargetEventRuntime final : ICombatTargetEventRuntime {
        Impl& p;EventRuntime event;
        explicit TargetEventRuntime(Impl& owner):p(owner),event(owner){}
        ~TargetEventRuntime() override {
            for(const auto record:records)if(record)p.records.erase(record);
        }
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::uint32_t RandomNumber()override{return p.RandomNumber();}
        std::int32_t FloatToInt(float value)override{return Truncate32(value);}
        std::uint32_t TargetType(std::uint32_t target)override {
            const auto actor=p.ResolveActorAddress(target);if(!actor.id)throw std::invalid_argument("Combat recovery target");
            return p.StateWord(actor.id,75u);
        }
        std::uint8_t IsStateThree(std::uint32_t target)override {
            const auto actor=p.ResolveActorAddress(target);if(!actor.id)throw std::invalid_argument("Combat recovery target");
            return p.HealthState(actor.id)==3?1u:0u;
        }
        void SetEventData(std::uint32_t slot,std::uint32_t target,std::int32_t id,float scale,std::int32_t mode)override {
            if(slot>=records.size())throw std::out_of_range("Combat recovery event slot");
            const auto record=p.NewRecord();
            records[slot]=record;
            (void)CombatEventObjectBuilder::Build(record,target,std::bit_cast<std::uint32_t>(id),scale,
                std::bit_cast<std::uint32_t>(mode),event);
        }
        double PropertyValue(std::uint32_t target,std::uint32_t index)override {
            const auto actor=p.ResolveActorAddress(target);if(!actor.id)throw std::invalid_argument("Combat recovery property actor");
            const auto word=p.Property(actor.id).ReadActorStateWord(actor.id,index);
            return std::bit_cast<float>(word);
        }
        void ApplyProperty(std::uint32_t slot,float value)override {
            if(slot>=records.size() || !records[slot])throw std::logic_error("Combat recovery event was not built");
            (void)CombatEventObjectRecord::Query(records[slot],FloatWord(value),event);
        }
        std::uint32_t ProcessObject(std::uint32_t slot,std::uint32_t target)override {
            if(slot>=records.size() || !records[slot])throw std::logic_error("Combat recovery event was not built");
            return CombatEventObjectRecord::Process(records[slot],target,event);
        }
        std::array<std::uint32_t,2> records{};
    };

    struct EventOutcome final:pal4::ICombatEventOutcomeRuntime {
        Impl& p;EventRuntime event;std::array<std::uint32_t,2> records{};std::vector<std::uint32_t> targets;bool vector_live{};
        static constexpr std::uint32_t vector_token=0x11000000u,array_token=0x11001000u;
        explicit EventOutcome(Impl& owner):p(owner),event(owner){}
        ~EventOutcome()override{for(auto record:records)if(record)p.records.erase(record);}
        std::uint32_t RandomNumber()override{return p.RandomNumber();}
        std::uint32_t ReadWord(std::uint32_t a)override{if(vector_live && a>=array_token && (a-array_token)%4u==0u && (a-array_token)/4u<targets.size())return targets[(a-array_token)/4u];return p.ReadWord(a);}
        std::int32_t FloatToInt(float f)override{return Truncate32(f);}
        void SetEventData(std::uint32_t slot,std::uint32_t target,std::int32_t id,float scale,std::int32_t mode)override{if(slot>=records.size() || records[slot])throw std::logic_error("Combat9100 event slot");records[slot]=p.NewRecord();(void)CombatEventObjectBuilder::Build(records[slot],target,std::bit_cast<std::uint32_t>(id),scale,std::bit_cast<std::uint32_t>(mode),event);}
        void ProcessObject(std::uint32_t slot,std::uint32_t target)override{if(slot>=records.size() || !records[slot])throw std::logic_error("Combat9100 missing event");(void)CombatEventObjectRecord::Process(records[slot],target,event);}
        bool Matches(std::uint32_t slot,std::uint32_t kind)override{if(slot>=records.size() || !records[slot])throw std::logic_error("Combat9100 missing event");return CombatEventObjectRecord::Query(records[slot],kind,event)!=0;}
        std::uint32_t EnumerateTargets(std::uint32_t target,std::uint8_t)override{
            if(vector_live)throw std::logic_error("Combat9100 vector reentered");
            const auto actor=p.ResolveActorAddress(target);if(!actor.id)throw std::invalid_argument("Combat9100 target actor");
            targets.clear();if(p.registry.Kind(actor.id)==CombatActorKind::monster){if(!p.outcome_targets)throw std::logic_error("Combat9100 related roster not bound");const auto element=p.StateWord(actor.id,82u);
                for(auto id:p.outcome_targets->FirstMonsters()){if(!p.registry.Contains(id))throw std::logic_error("Combat9100 retired roster actor");const auto other=p.StateWord(id,82u);const bool match=(element==0u || element==2u)?other==1u:element==1u?(other==0u || other==2u):(element==3u || element==5u)?other==4u:element==4u?(other==3u || other==5u):false;if(match)targets.push_back(p.ActorAddress(id));}}
            vector_live=true;return vector_token;
        }
        std::uint32_t VectorBegin(std::uint32_t v)override{if(v!=vector_token || !vector_live)throw std::invalid_argument("Combat9100 vector");return targets.empty()?0u:array_token;}
        std::uint32_t VectorEnd(std::uint32_t v)override{const auto begin=VectorBegin(v);return begin?begin+static_cast<std::uint32_t>(4u*targets.size()):0u;}
        std::uint32_t CandidateStatus(std::uint32_t a)override{const auto actor=p.ResolveActorAddress(a);if(!actor.id)throw std::invalid_argument("Combat9100 candidate");return p.Property(actor.id).Query252();}
        std::uint32_t FreeVector(std::uint32_t v)override{if(v!=vector_token || !vector_live)throw std::invalid_argument("Combat9100 vector free");vector_live=false;targets.clear();return 0u;}
    };

    struct Scalar final : ICombatScalarEffectsRuntime {
        Impl& p;SnapshotScalar snapshots;
        explicit Scalar(Impl& owner):p(owner),snapshots(owner){}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::int64_t FloatToInt(float value)override{return TruncateSkillFloat(value);}
        std::int32_t SetProperty(std::uint32_t target,std::uint32_t kind,std::uint32_t value)override{return snapshots.SetProperty(target,kind,value);}
    };

    void TriggerSkillForTarget(std::uint32_t actor_address,std::uint32_t skill_id,
                               std::uint32_t target_address) {
        const auto actor=ResolveActorAddress(actor_address),target=ResolveActorAddress(target_address);
        if(!actor.id || !target.id)throw std::invalid_argument("Combat TriggerSkillForTarget actor");
        class TriggerRuntime final : public IScriptSkillCollectionRuntime,
                                    public IActorManagerSkillEventRuntime {
            Impl& p;
        public:
            explicit TriggerRuntime(Impl& owner):p(owner){}
            void InitializeOuterBase(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger initialization");}
            void InitializeInnerBase(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger initialization");}
            std::uint32_t ReadWord(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger list read");}
            void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected Skill trigger list write");}
            void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("unexpected Skill trigger list byte write");}
            std::uint32_t Allocate(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger allocation");}
            void Free(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger free");}
            std::uint32_t GameDatabase()override{throw std::logic_error("Skill trigger uses the typed original catalog");}
            std::uint32_t FindSkillRecord(std::int32_t id)override{return p.owner.FindSkill(id);}
            std::uint32_t ResolveSkillRecord(std::uint32_t)override{throw std::logic_error("unexpected Skill trigger record resolution");}
            void UpdateHealthStatus(std::uint32_t actor)override {
                const auto receiver=p.ResolveActorAddress(actor);if(!receiver.id)throw std::invalid_argument("Skill trigger health actor");
                const auto hp=p.CurrentStat(receiver.id,7u);
                (void)p.SetCurrentStat(receiver.id,7u,hp);
            }
            std::uint32_t SkillSystemInstance()override{return p.owner.SkillSystemAddress();}
            void ProcessSkillChain(std::uint32_t system,std::uint32_t skill,
                std::uint32_t source,std::uint32_t context,std::uint32_t target)override {
                if(system!=p.owner.SkillSystemAddress())throw std::invalid_argument("foreign Combat SkillSystem chain");
                p.owner.ProcessSkillRecord(skill,context,source,target);
            }
            std::uint32_t InvokeVirtual(std::uint32_t receiver,std::uint32_t slot,
                                        std::span<const std::uint32_t> args)override {
                const auto ref=p.ResolveActorAddress(receiver);if(!ref.id)throw std::invalid_argument("Skill trigger hook receiver");
                if(slot==280u && args.size()==4u) {
                    SkillEventRuntime runtime(p);
                    return ActorManagerSkillEvents::TriggerSkill(receiver,args[0],args[1],args[2],args[3],runtime);
                }
                if(slot==284u && args.size()==4u) {
                    ActorManagerSkillEvents::EmptyFourArgumentCallback(args[0],args[1],args[2],args[3]);return 0u;
                }
                if((slot==308u || slot==312u) && args.size()==3u) {
                    PropertyRuntime runtime(p);
                    return slot==308u?
                        ActorManagerPropertyEvents::ForwardSlot96(receiver,args[0],args[1],args[2],runtime):
                        ActorManagerPropertyEvents::ForwardSlot100(receiver,args[0],args[1],args[2],runtime);
                }
                throw std::logic_error("Combat TriggerSkillForTarget virtual is not bound");
            }
            std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,
                                   std::uint32_t mode)override{return p.Dispatch(name,values,mode);}
        } runtime(*this);
        ++dispatch_depth;
        struct Reset final { unsigned& depth;~Reset(){--depth;} } reset{dispatch_depth};
        (void)ScriptSkillCollection::TriggerSkillForTarget(actor_address,
            std::bit_cast<std::int32_t>(skill_id),target_address,runtime);
    }

    struct PropertyRuntime final : IActorManagerPropertyEventRuntime {
        Impl& p;explicit PropertyRuntime(Impl& owner):p(owner){}
        void WriteByte(std::uint32_t,std::uint8_t)override{throw std::logic_error("Combat property event actor marker write is not bound");}
        void AddSkillNative(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat dynamic skill event is not bound");}
        void RemoveSkillNative(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat dynamic skill event is not bound");}
        std::uint32_t Dispatch(std::string_view name,std::span<const std::uint32_t> values,std::uint32_t mode)override{return p.Dispatch(name,values,mode);}
        std::uint32_t CombatWounded(std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat wounded event is not bound");}
        std::uint32_t RegisterActorEvent(std::uint32_t)override{throw std::logic_error("Combat actor event registration is not bound");}
        std::uint32_t ReadWord(std::uint32_t address)override{return p.ReadWord(address);}
        std::uint32_t InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t actor,
            std::uint32_t first,std::uint32_t second,std::uint32_t third)override {
            const auto ref=p.ResolveActorAddress(actor);if(!ref.id)throw std::invalid_argument("Combat property event actor");
            auto& chain=p.Property(ref.id);
            switch(slot){
            case 96u:if(property!=chain.PropertyRoot())throw std::invalid_argument("foreign Combat property root");return chain.Forward96(ref.id,std::array{chain.ActorImage(),first,second,third}).eax;
            case 100u:if(property!=chain.PropertyRoot())throw std::invalid_argument("foreign Combat property root");return chain.Forward100(ref.id,std::array{chain.ActorImage(),first,second,third}).eax;
            case 104u:if(property!=chain.PropertyRoot())throw std::invalid_argument("foreign Combat property root");return chain.Forward104(ref.id,std::array{chain.ActorImage(),first,second,third}).eax;
            case 108u:if(property!=chain.PropertyRoot())throw std::invalid_argument("foreign Combat property root");return chain.Forward108(ref.id,std::array{chain.ActorImage(),first,second,third}).eax;
            default:throw std::logic_error("Combat property event slot is not bound");
            }
        }
    };

    void ProcessActorSkillBatch(std::uint32_t actor_id,std::uint32_t trigger,std::uint32_t target_id,bool nested=false) {
        if(closed || (dispatch_depth && !nested))throw std::logic_error("Combat Skill batch reentered or closed");
        const auto actor_address=ActorAddress(actor_id),target_address=ActorAddress(target_id);
        auto actor_lease=registry.Retain(actor_id);
        auto target_lease=registry.Retain(target_id);
        auto& collection=registry.Kind(actor_id)==CombatActorKind::player?
            registry.Player(actor_id).Skills():registry.Monster(actor_id).Skills();
        class Batch final : public IScriptSkillContextRuntime {
            enum : std::uint32_t { permanent_base=0x80000000u,timed_base=0x90000000u,
                permanent_context=0xa0000000u,timed_context=0xb0000000u };
            Impl& p;CombatSkillCollection& collection;std::uint32_t actor;
            std::uint64_t generation;
            void Check() const {if(collection.Generation()!=generation)throw std::logic_error("Combat skill collection mutated during batch");}
            const CombatOwnedSkill& Item(std::uint32_t base,std::uint32_t address,std::uint32_t width,bool permanent) const {
                Check();const auto& values=permanent?collection.Permanent():collection.Timed();
                const auto index=(address-base)/width;
                if(index>=values.size())throw std::out_of_range("Combat skill batch entry");
                return values[index];
            }
            std::uint32_t Context(std::uint32_t token) const {
                Check();const bool permanent=token>=permanent_context && token<timed_context;
                const auto base=permanent?permanent_context:timed_context;
                if(token<base || (token-base)%4u)throw std::invalid_argument("foreign Combat skill context token");
                const auto& values=permanent?collection.Permanent():collection.Timed();
                const auto index=(token-base)/4u;
                if(index>=values.size() || values[index].context>std::numeric_limits<std::uint32_t>::max())
                    throw std::logic_error("Combat skill source context has no live actor owner");
                return p.ActorAddress(static_cast<std::uint32_t>(values[index].context));
            }
        public:
            Batch(Impl& owner,CombatSkillCollection& values,std::uint32_t a)
                :p(owner),collection(values),actor(a),generation(values.Generation()) {
                if(collection.Permanent().size()>0x00ffffffu || collection.Timed().size()>0x00ffffffu)
                    throw std::length_error("Combat skill collection address space exhausted");
            }
            std::uint32_t ReadWord(std::uint32_t address) override {
                Check();
                if(address==actor+696u)return permanent_base;
                if(address==actor+700u)return permanent_base+static_cast<std::uint32_t>(collection.Permanent().size()*8u);
                if(address==actor+680u)return timed_base;
                if(address==actor+684u)return timed_base+static_cast<std::uint32_t>(collection.Timed().size()*12u);
                if(address>=permanent_base && address<timed_base) {
                    const auto& item=Item(permanent_base,address,8u,true);
                    const auto offset=(address-permanent_base)%8u;
                    if(offset==0u){if(item.tombstone)return 0u;const auto skill=p.owner.FindSkill(item.id);if(!skill)throw std::out_of_range("Combat permanent skill record missing");return skill;}
                    if(offset==4u)return permanent_context+((address-permanent_base)/8u)*4u;
                }
                if(address>=timed_base && address<permanent_context) {
                    const auto& item=Item(timed_base,address,12u,false);
                    const auto offset=(address-timed_base)%12u;
                    if(offset==0u){if(item.tombstone)return 0u;const auto skill=p.owner.FindSkill(item.id);if(!skill)throw std::out_of_range("Combat timed skill record missing");return skill;}
                    if(offset==4u)return timed_context+((address-timed_base)/12u)*4u;
                }
                return p.owner.ReadSkillWord(address);
            }
            std::uint32_t SkillSystemInstance() override{return p.owner.SkillSystemAddress();}
            void ProcessSkillChain(std::uint32_t system,std::uint32_t skill,std::uint32_t source,
                                   std::uint32_t context,std::uint32_t target) override {
                if(system!=p.owner.SkillSystemAddress())throw std::invalid_argument("foreign Combat SkillSystem batch");
                p.owner.ProcessSkillRecord(skill,source,Context(context),target);
            }
            std::uint32_t InvokeVirtual(std::uint32_t receiver,std::uint32_t slot,
                                        std::span<const std::uint32_t> args) override {
                Check();const auto ref=p.ResolveActorAddress(receiver);
                if(!ref.id)throw std::invalid_argument("foreign Combat batch callback actor");
                if(slot==280u && args.size()==4u){SkillEventRuntime runtime(p);return ActorManagerSkillEvents::TriggerSkill(receiver,args[0],args[1],Context(args[2]),args[3],runtime);}
                if(slot==284u && args.size()==4u){ActorManagerSkillEvents::EmptyFourArgumentCallback(args[0],args[1],Context(args[2]),args[3]);return 0u;}
                if((slot==308u || slot==312u) && args.size()==3u){
                    PropertyRuntime runtime(p);const auto source=Context(args[0]);
                    return slot==308u?ActorManagerPropertyEvents::ForwardSlot96(receiver,source,args[1],args[2],runtime):
                        ActorManagerPropertyEvents::ForwardSlot100(receiver,source,args[1],args[2],runtime);
                }
                throw std::logic_error("Combat batch virtual callback is not bound");
            }
        } runtime(*this,collection,actor_address);
        ++dispatch_depth;
        struct Reset {unsigned& depth;~Reset(){--depth;}} reset{dispatch_depth};
        (void)ScriptSkillCollection::ProcessSkillsBatch(actor_address,trigger,target_address,runtime);
    }

    struct RemovalRuntime final : ICombatSkillRemovalEvents {
        Impl& p;std::uint32_t actor;
        RemovalRuntime(Impl& owner,std::uint32_t id):p(owner),actor(id){}
        void SkillRemoved(const CombatOwnedSkill& skill)override {
            const auto lease=std::find_if(p.skill_context_leases.begin(),p.skill_context_leases.end(),
                [&](const auto& entry){return entry.owner==actor && entry.skill==std::bit_cast<std::uint32_t>(skill.id) && entry.context==skill.context;});
            const std::array values{p.ActorAddress(actor)+716u,skill.tombstone?0xffffffffu:std::bit_cast<std::uint32_t>(skill.id)};
            try {(void)p.Dispatch("ae_remove_skill",values,1u);}
            catch(...) {if(lease!=p.skill_context_leases.end())p.skill_context_leases.erase(lease);throw;}
            if(lease!=p.skill_context_leases.end())p.skill_context_leases.erase(lease);
        }
    };

    void CleanupActorSkills(std::uint32_t actor) {
        if(!registry.Contains(actor))throw std::out_of_range("unknown Combat actor skill cleanup");
        RemovalRuntime removal(*this,actor);
        if(registry.Kind(actor)==CombatActorKind::player)registry.Player(actor).CleanupSkills(removal);
        else registry.Monster(actor).CleanupSkills(removal);
    }

    void CleanupConditional(std::uint32_t actor,std::uint32_t group,bool nested){
        if(closed || (dispatch_depth && !nested))throw std::logic_error("Combat conditional skill cleanup reentered");
        auto lease=registry.Retain(actor);
        auto& collection=registry.Kind(actor)==CombatActorKind::player?registry.Player(actor).Skills():registry.Monster(actor).Skills();
        bool rebuild=false;
        // The existing Monster rebuild owner requires full cleanup; it cannot
        // stand in for slot276 while live skills remain. Reject before edits.
        if(registry.Kind(actor)==CombatActorKind::monster){for(const auto& item:collection.Timed()){
            if(item.tombstone)continue;
            const auto record=owner.FindSkill(item.id);if(!record)throw std::out_of_range("Combat conditional skill record missing");
            if(owner.ReadSkillWord(record+60u)==group && owner.ReadSkillWord(record+8u)==1u)throw std::logic_error("Combat Monster conditional skill rebuild is not bound");
        }}
        for(std::size_t i=0;i<collection.Timed().size();++i){const auto item=collection.Timed().at(i);if(item.tombstone)continue;
            const auto record=owner.FindSkill(item.id);if(!record)throw std::out_of_range("Combat conditional skill record missing");
            if(owner.ReadSkillWord(record+60u)!=group)continue;
            if(!actor_effects)throw std::logic_error("Combat skill effect owner is not bound");
            collection.MarkTimedRemoved(i);actor_effects->MarkSkillChanged(actor);
            const std::array values{ActorAddress(actor)+716u,record};++dispatch_depth;
            try{(void)Dispatch("ae_remove_mutex_skill",values,1u);}catch(...){--dispatch_depth;throw;}--dispatch_depth;
            if(owner.ReadSkillWord(record+8u)==1u)rebuild=true;
        }
        if(rebuild)(void)registry.Player(actor).RebuildStats([&]{ProcessActorSkillBatch(actor,1u,actor,true);});
    }

    void ActorEvent(std::uint32_t slot,std::uint32_t actor,std::uint32_t skill,
                    std::uint32_t skill_id,std::uint32_t target) {
        if(snapshots.contains(actor&~(kAddressStride-1u))) {
            if(slot!=288u && slot!=292u)throw std::invalid_argument("snapshot actor skill hook slot");
            return;
        }
        const auto ref=ResolveActorAddress(actor);if(!ref.id)throw std::invalid_argument("Combat actor hook receiver");
        if(slot==288u){SkillEventRuntime runtime(*this);(void)ActorManagerSkillEvents::CallFunctionId(actor,skill,skill_id,target,runtime);return;}
        if(slot==292u){ActorManagerSkillEvents::EmptyThreeArgumentCallback(skill,skill_id,target);return;}
        throw std::invalid_argument("Combat actor skill hook slot");
    }
    void TargetEvent(std::uint32_t slot,std::uint32_t target,std::uint32_t actor,
                     std::uint32_t skill,std::uint32_t skill_id) {
        if(snapshots.contains(target&~(kAddressStride-1u))) {
            if(slot!=316u && slot!=320u)throw std::invalid_argument("snapshot target skill hook slot");
            return;
        }
        const auto ref=ResolveActorAddress(target);if(!ref.id)throw std::invalid_argument("Combat target hook receiver");
        PropertyRuntime runtime(*this);
        if(slot==316u){(void)ActorManagerPropertyEvents::ForwardSlot104(target,actor,skill,skill_id,runtime);return;}
        if(slot==320u){(void)ActorManagerPropertyEvents::ForwardSlot108(target,actor,skill,skill_id,runtime);return;}
        throw std::invalid_argument("Combat target skill hook slot");
    }
    struct SlotConsume final : ICombatSlotConsumeRuntime {
        Impl& p;
        explicit SlotConsume(Impl& owner):p(owner){}
        std::uint32_t Id(std::uint32_t address) {
            const auto actor=p.ResolveActorAddress(address);
            if(!actor.id || actor.offset)throw std::invalid_argument("foreign Combat loot actor");
            return actor.id;
        }
        bool Player(std::uint32_t actor) const {return p.registry.Kind(actor)==CombatActorKind::player;}
        std::uint32_t ReadWord(std::uint32_t address)override{
            const auto ref=p.ResolveActorAddress(address);
            if(ref.id && (ref.offset==708u || ref.offset==712u)){
                const auto slot=(ref.offset-708u)/4u;
                return Player(ref.id)?p.registry.Player(ref.id).TurnValue(slot).value_or(0u):p.registry.Monster(ref.id).TurnValue(slot);
            }
            return p.ReadWord(address);
        }
        void WriteWord(std::uint32_t address,std::uint32_t value)override{
            const auto ref=p.ResolveActorAddress(address);
            if(!ref.id)throw std::invalid_argument("foreign Combat loot image");
            if(ref.offset==708u || ref.offset==712u){
                const auto slot=(ref.offset-708u)/4u;
                if(Player(ref.id))p.registry.Player(ref.id).SetTurnValue(slot,value);
                else p.registry.Monster(ref.id).SetTurnValue(slot,value);
                return;
            }
            if(ref.offset<208u || ref.offset>216u || ref.offset%4u || value)
                throw std::invalid_argument("foreign Combat loot image write");
            const auto slot=(ref.offset-208u)/4u;
            if(Player(ref.id))p.registry.Player(ref.id).SetBasePropertyWord(51u+slot,0u);
            else p.registry.Monster(ref.id).ClearBaseLootSlot(slot);
        }
        std::uint32_t RandomNumber()override{return p.RandomNumber();}
        std::int32_t GetSlot(std::uint32_t actor,std::uint32_t slot)override{return p.CurrentStat(Id(actor),slot);}
        void SetSlot(std::uint32_t actor,std::uint32_t slot,std::int32_t value)override{
            if(slot>=3u || value)throw std::invalid_argument("invalid Combat loot clear");
            const auto id=Id(actor);
            if(Player(id))(void)p.registry.Player(id).SetCurrentStat(slot,0);
            else p.registry.Monster(id).ClearCurrentLootSlot(slot);
        }
        std::int32_t TransferSlots(std::uint32_t actor,std::int32_t item,std::int32_t count)override{
            if(!Player(Id(actor)))return 0;
            if(!p.transfer_item)throw std::logic_error("Combat stolen item inventory is not bound");
            const auto id=std::bit_cast<std::uint32_t>(item);
            const std::array payload{id,std::bit_cast<std::uint32_t>(count)};
            p.transfer_item(id,count);
            (void)p.Dispatch("add_property",payload,1u);
            return static_cast<std::int32_t>(p.Dispatch("add_picked_property",payload,1u));
        }
        std::int32_t TransferPositiveSlot(std::uint32_t actor,std::int32_t value)override{
            if(!Player(Id(actor)))return 0;
            if(!p.transfer_money)throw std::logic_error("Combat stolen money inventory is not bound");
            const std::array payload{std::bit_cast<std::uint32_t>(value)};
            p.transfer_money(value);
            (void)p.Dispatch("add_money",payload,1u);
            return static_cast<std::int32_t>(p.Dispatch("add_picked_money",payload,1u));
        }
        std::int32_t Fallback(std::uint32_t actor)override{
            if(!Player(Id(actor)))return 0;
            const std::array payload{actor>>24u};
            return static_cast<std::int32_t>(p.Dispatch("pick_up_fail",payload,1u));
        }
    };

    struct TargetEffect final:pal4::ICombatEffectHandleActionRuntime {
        Impl& p;std::uint32_t skill,target;bool snapshot;
        TargetEffect(Impl& owner,std::uint32_t s,std::uint32_t t,bool copy):p(owner),skill(s),target(t),snapshot(copy){}
        std::string Text(std::uint32_t field){const auto data=p.owner.ReadSkillWord(field+4u),size=p.owner.ReadSkillWord(field+8u);if(size>65536u || (size && !data))throw std::invalid_argument("invalid Combat9132 effect text");std::string out;out.reserve(size);for(std::uint32_t i=0;i<size;++i)out.push_back(static_cast<char>(p.owner.ReadSkillByte(data+i)));return out;}
        void BuildHandle(std::uint32_t a,pal4::CombatEffectHandle& out,std::uint32_t first,std::uint32_t second)override{
            if(a!=target || first!=skill+100u || second!=skill+116u)throw std::invalid_argument("Combat9132 effect operands");
            if(snapshot){out={0u,0u};return;}
            const auto actor=p.ResolveActorAddress(a);if(!actor.id || !p.actor_effects)throw std::logic_error("Combat9132 target effect service not bound");
            const auto resource=Text(first),hook=Text(second);const auto handle=p.actor_effects->CreateNamedForRegistered(actor.id,resource,hook);out={handle.id,handle.owner};
        }
        void ResetHandle(pal4::CombatEffectHandle& value)override{pal4::EffectSystemHandleWords h{value[0],value[1]};pal4::EffectHandle::ResetThunk(h);value={h.id,h.system};}
    };

    void InvokeCallback(std::uint32_t callback,std::uint32_t skill,std::uint32_t context,
                        std::uint32_t actor,std::uint32_t target) {
        (void)context;
        if(callback==0x7e1840u)return;
        if(snapshots.contains(target&~(kAddressStride-1u))) {
            if(callback==0x581250u){TargetEffect runtime(*this,skill,target,true);pal4::CombatEffectHandleAction::Process(skill,target,runtime);return;}
            if(callback==0x5800b0u || callback==0x580390u || callback==0x580510u ||
               callback==0x580530u || callback==0x580550u) {
                Scalar runtime(*this);
                if(CombatActionEffects::TryScalarCallback(callback,skill,target,runtime))return;
                if(callback==0x580550u){
                    class Indexed final : public ICombatIndexedEffectsRuntime {
                        Impl& p;public:explicit Indexed(Impl& p):p(p){}
                        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
                        std::int64_t FloatToInt(float v)override{return TruncateSkillFloat(v);}
                        std::uint32_t LookupEvent(std::int32_t)override{throw std::logic_error("snapshot indexed property event is outside M01 skill");}
                        std::int32_t DispatchEvent(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("snapshot indexed property event is outside M01 skill");}
                    } indexed(*this);
                    (void)CombatActionEffects::DispatchIndexed(skill,target,indexed);return;
                }
            }
            throw std::logic_error("Combat skill snapshot callback is outside the M01 chain");
        }
        const auto actor_ref=ResolveActorAddress(actor),target_ref=ResolveActorAddress(target);
        if(!actor_ref.id || !target_ref.id)throw std::invalid_argument("Combat skill callback actor identity");
        if(callback==0x57fea0u){EventOutcome runtime(*this);(void)CombatEventOutcome::Process(skill,0u,0u,target,runtime);return;}
        if(callback==0x581250u){TargetEffect runtime(*this,skill,target,false);pal4::CombatEffectHandleAction::Process(skill,target,runtime);return;}
        if(callback==0x5801f0u || callback==0x5802d0u){
            SlotConsume runtime(*this);
            if(callback==0x5801f0u)(void)CombatActionEffects::ConsumeSlotsZeroOne(skill,actor,target,runtime);
            else (void)CombatActionEffects::ConsumeSlotTwo(skill,actor,target,runtime);
            return;
        }
        if(callback==0x5806d0u || callback==0x5808e0u){if(!skill_damage)throw std::logic_error("Combat Skill damage provider is not bound");skill_damage(callback,skill,actor_ref.id,target_ref.id);return;}
        if(callback==0x57fd80u){Outcome runtime(*this);(void)CombatProbabilityOutcome::Process(skill,0u,actor,target,runtime);return;}
        if(callback==0x57fdf0u){Outcome runtime(*this);(void)CombatProbabilityOutcomeExtended::Process(skill,0u,target,actor,runtime);return;}
        if(callback==0x581430u){Comparison runtime(*this);CombatFloatComparisonEvent::Process(skill,actor,target,runtime);return;}
        if(callback==0x580a70u){TargetEventRuntime runtime(*this);(void)CombatTargetEventHandler::Process(skill,target,runtime);return;}
        Scalar scalar(*this);
        if(CombatActionEffects::TryScalarCallback(callback,skill,target,scalar))return;
        throw std::logic_error("Combat Skill callback is not bound: "+std::to_string(callback));
    }
};

CombatSkillExecution::CombatSkillExecution(CombatSkillSystemOwner& owner,
    CombatActorRegistry& registry,NativeScriptEventRouter& events,RandomNumberGenerator& random)
    :impl_(std::make_unique<Impl>(owner,registry,events,random)) {
    impl_->owner_execution=this;
    owner.BindExecution(*this);
    impl_->execution_bound=true;
    try {
        for(const auto& [actor,property]:impl_->properties) {
            (void)property;owner.RegisterExecutionToken(*this,impl_->ActorAddress(actor));
        }
    } catch(...) {
        for(const auto& [actor,property]:impl_->properties) {
            (void)property;
            try {owner.UnregisterExecutionToken(*this,impl_->ActorAddress(actor));} catch(const std::logic_error&) {}
        }
        owner.UnbindExecution(*this);impl_->execution_bound=false;throw;
    }
}
CombatSkillExecution::~CombatSkillExecution()=default;
void CombatSkillExecution::BindSkillDamage(DamageCallback callback){auto& p=*impl_;if(p.closed || p.dispatch_depth || p.skill_damage || !callback)throw std::invalid_argument("Combat Skill damage binding");p.skill_damage=std::move(callback);}
void CombatSkillExecution::UnbindSkillDamage(){auto& p=*impl_;if(p.dispatch_depth || !p.skill_damage)throw std::logic_error("Combat Skill damage unbind state");p.skill_damage={};}
void CombatSkillExecution::BindLootInventory(LootItemTransfer item,LootMoneyTransfer money) {
    auto& p=*impl_;
    if(p.closed || p.dispatch_depth || p.transfer_item || p.transfer_money || !item || !money)
        throw std::invalid_argument("Combat Skill loot inventory binding");
    p.transfer_item=std::move(item);
    p.transfer_money=std::move(money);
}
void CombatSkillExecution::NotifyInventoryChange(std::uint32_t id,std::int32_t delta){const std::array payload{id,std::bit_cast<std::uint32_t>(delta)};(void)impl_->Dispatch("add_property",payload,1u);}
void CombatSkillExecution::UnbindLootInventory() {
    auto& p=*impl_;
    if(p.dispatch_depth || !p.transfer_item || !p.transfer_money)
        throw std::logic_error("Combat Skill loot inventory unbind state");
    p.transfer_item={};
    p.transfer_money={};
}
void CombatSkillExecution::RegisterActor(std::uint32_t actor) {
    auto& p=*impl_;if(p.closed || p.dispatch_depth)throw std::logic_error("Combat Skill actor registration during dispatch or after close");
    if(p.properties.contains(actor))throw std::logic_error("Combat Skill actor already registered");
    auto property=std::make_unique<CombatPropertyChainOwner>(p.registry,actor);
    p.properties.emplace(actor,std::move(property));
    try {p.owner.RegisterExecutionToken(*this,p.ActorAddress(actor));}
    catch(...) {p.properties.erase(actor);throw;}
}
void CombatSkillExecution::RetireActor(std::uint32_t actor) {
    auto& p=*impl_;if(p.closed || p.dispatch_depth)throw std::logic_error("Combat Skill actor retirement during dispatch or after close");
    (void)p.Property(actor);
    if(std::any_of(p.skill_context_leases.begin(),p.skill_context_leases.end(),[actor](const auto& lease){
        return lease.context==actor && lease.owner!=actor;
    }))throw std::logic_error("Combat Skill actor is retained by another actor's skill");
    for(const auto& [other,property]:p.properties){
        (void)property;if(other==actor)continue;
        const auto& collection=p.registry.Kind(other)==CombatActorKind::player?
            p.registry.Player(other).Skills():p.registry.Monster(other).Skills();
        const auto refers=[actor](const CombatOwnedSkill& skill){return skill.context==actor;};
        if(std::any_of(collection.Timed().begin(),collection.Timed().end(),refers) ||
           std::any_of(collection.Permanent().begin(),collection.Permanent().end(),refers))
            throw std::logic_error("Combat Skill actor is referenced by another actor's skill");
    }
    ++p.dispatch_depth;struct Reset{unsigned& depth;~Reset(){--depth;}} reset{p.dispatch_depth};
    p.CleanupActorSkills(actor);
    if(std::any_of(p.skill_context_leases.begin(),p.skill_context_leases.end(),[actor](const auto& lease){return lease.owner==actor || lease.context==actor;}))
        throw std::logic_error("Combat Skill actor retains an unmatched context");
    p.owner.UnregisterExecutionToken(*this,p.ActorAddress(actor));p.properties.erase(actor);
}
void CombatSkillExecution::ProcessSkill(std::int32_t skill_id,
    std::uint32_t context,std::uint32_t actor,std::uint32_t target) {
    auto& p=*impl_;
    if(p.closed)throw std::logic_error("Combat Skill execution is closed");
    const auto c=p.ActorAddress(context),a=p.ActorAddress(actor),t=p.ActorAddress(target);
    if(p.dispatch_depth)throw std::logic_error("Combat Skill top-level execution reentered");
    ++p.dispatch_depth;
    struct Reset{unsigned& depth;~Reset(){--depth;}} reset{p.dispatch_depth};
    p.owner.ProcessSkillById(skill_id,c,a,t);
}
void CombatSkillExecution::TriggerSkillForTarget(std::uint32_t actor,std::uint32_t skill_id,std::uint32_t target){
    auto& p=*impl_;if(p.closed || p.dispatch_depth)throw std::logic_error("Combat skill trigger reentered or closed");
    auto actor_lease=p.registry.Retain(actor),target_lease=p.registry.Retain(target);
    p.TriggerSkillForTarget(p.ActorAddress(actor),skill_id,p.ActorAddress(target));
}
void CombatSkillExecution::ProcessActorSkillBatch(std::uint32_t actor,std::uint32_t trigger,std::uint32_t target) {
    impl_->ProcessActorSkillBatch(actor,trigger,target);
}
std::int32_t CombatSkillExecution::RebuildPlayerStats(std::uint32_t actor) {
    auto& p=*impl_;
    if(p.closed || p.dispatch_depth)throw std::logic_error("Combat Player rebuild during skill dispatch");
    auto lease=p.registry.Retain(actor);
    return p.registry.Player(actor).RebuildStats([&]{ProcessActorSkillBatch(actor,1u,actor);});
}
std::uint32_t CombatSkillExecution::NotifyImmunityNormal(std::uint32_t actor) {
    auto& p=*impl_;if(p.closed)throw std::logic_error("Combat Skill execution is closed");
    auto lease=p.registry.Retain(actor);
    Impl::PropertyDispatch dispatch(p);
    return ActorManagerPropertyEvents::ImmunityNormal(p.ActorAddress(actor),dispatch);
}
void CombatSkillExecution::CleanupActorSkills(std::uint32_t actor) {
    auto& p=*impl_;
    if(p.closed || p.dispatch_depth)throw std::logic_error("Combat Skill cleanup during dispatch");
    ++p.dispatch_depth;
    struct Reset{unsigned& depth;~Reset(){--depth;}} reset{p.dispatch_depth};
    p.CleanupActorSkills(actor);
}
void CombatSkillExecution::BindOutcomeTargets(CombatStageEntry& stage){auto& p=*impl_;if(p.closed || p.dispatch_depth || p.outcome_targets)throw std::logic_error("Combat9100 target roster already bound or busy");p.outcome_targets=&stage;}
void CombatSkillExecution::UnbindOutcomeTargets(CombatStageEntry& stage){auto& p=*impl_;if(p.dispatch_depth || p.outcome_targets!=&stage)throw std::logic_error("Combat9100 target roster mismatch or busy");p.outcome_targets=nullptr;}
void CombatSkillExecution::BindActorEffects(CombatActorEffectOwner& effects) {
    auto& p=*impl_;if(p.closed || p.dispatch_depth || p.actor_effects || !effects.Uses(p.registry))throw std::logic_error("Combat skill effect owner mismatch, already bound or active");
    p.actor_effects=&effects;
}
void CombatSkillExecution::UnbindActorEffects(CombatActorEffectOwner& effects) {
    auto& p=*impl_;if(p.closed || p.dispatch_depth || p.actor_effects!=&effects)throw std::logic_error("Combat skill effect owner mismatch or active");
    p.actor_effects=nullptr;
}
bool CombatSkillExecution::UsesActorEffects(const CombatActorEffectOwner& effects) const noexcept {
    return !impl_->closed && impl_->actor_effects==&effects;
}
void CombatSkillExecution::CleanupConditionalSkills(std::uint32_t actor,std::uint32_t group) {
    impl_->CleanupConditional(actor,group,false);
}
void CombatSkillExecution::ApplyDeathEvent(std::uint32_t actor) {
    auto& p=*impl_;
    if(p.closed || p.dispatch_depth)throw std::logic_error("Combat death event during skill dispatch");
    auto lease=p.registry.Retain(actor);
    ++p.dispatch_depth;
    struct Reset{unsigned& depth;~Reset(){--depth;}} reset{p.dispatch_depth};
    Impl::EventRuntime event(p);
    (void)CombatEventProperty::SetIntProperty(p.owner.PropertyEvent(43u),p.ActorAddress(actor),
                                             std::bit_cast<std::uint32_t>(3.f),event);
}
std::uint32_t CombatSkillExecution::DeathEventDescriptor() const {
    if(impl_->closed)throw std::logic_error("Combat Skill execution is closed");
    return impl_->owner.PropertyEvent(43u);
}
std::uint32_t CombatSkillExecution::SkillSystemAddress() const {
    if(impl_->closed)throw std::logic_error("Combat Skill execution is closed");
    return impl_->owner.SkillSystemAddress();
}
bool CombatSkillExecution::Uses(const CombatActorRegistry& registry,const CombatSkillSystemOwner& owner)const noexcept{
    return !impl_->closed && &impl_->registry==&registry && &impl_->owner==&owner;
}
std::uint32_t CombatSkillExecution::FacetState(std::uint32_t actor) const {
    const auto& p=*impl_;
    if(p.closed)throw std::logic_error("Combat Skill execution is closed");
    return p.registry.Kind(actor)==CombatActorKind::player
        ? p.registry.Player(actor).FacetState() : p.registry.Monster(actor).FacetState();
}
std::vector<std::int32_t> CombatSkillExecution::StatusIconIds(std::uint32_t actor,bool permanent) const {
    const auto& p=*impl_;if(p.closed)throw std::logic_error("Combat Skill execution is closed");
    const auto& collection=p.registry.Kind(actor)==CombatActorKind::player
        ? p.registry.Player(actor).Skills() : p.registry.Monster(actor).Skills();
    const auto& entries=permanent?collection.Permanent():collection.Timed();
    std::vector<std::int32_t> result;result.reserve(entries.size());
    for(const auto& entry:entries){
        if(entry.tombstone){result.push_back(-1);continue;}
        const auto skill=p.owner.FindSkill(entry.id);if(!skill)throw std::out_of_range("Combat status skill record missing");
        result.push_back(std::bit_cast<std::int32_t>(p.owner.ReadSkillWord(skill+64u)));
    }
    return result;
}
std::uint32_t CombatSkillExecution::RandomDraws() const noexcept{return impl_->random_draws;}
CombatPropertyChainOwner& CombatSkillExecution::Property(std::uint32_t actor) {
    if(impl_->closed)throw std::logic_error("Combat Skill execution is closed");
    return impl_->Property(actor);
}
std::vector<std::uint32_t> CombatSkillExecution::ReadEventPayload(std::uint32_t token) const {
    const auto it=impl_->payloads.find(token);
    if(it==impl_->payloads.end())throw std::invalid_argument("Combat Skill event payload is not live");
    return {it->second.words.begin(),it->second.words.begin()+it->second.count};
}
std::uint32_t CombatSkillExecution::EventPayloadActor(std::uint32_t token) const {
    const auto it=impl_->payloads.find(token);
    if(it==impl_->payloads.end() || !it->second.count)throw std::invalid_argument("Combat Skill actor event payload is not live");
    const auto ref=impl_->ResolveActorAddress(it->second.words[0]);
    if(!ref.id || ref.offset!=716u)throw std::invalid_argument("Combat Skill event does not contain an actor facet");
    return ref.id;
}
void CombatSkillExecution::ActorEvent(std::uint32_t slot,std::uint32_t actor,
    std::uint32_t skill,std::uint32_t skill_id,std::uint32_t target) {
    impl_->ActorEvent(slot,actor,skill,skill_id,target);
}
void CombatSkillExecution::TargetEvent(std::uint32_t slot,std::uint32_t target,
    std::uint32_t actor,std::uint32_t skill,std::uint32_t skill_id) {
    impl_->TargetEvent(slot,target,actor,skill,skill_id);
}
void CombatSkillExecution::InvokeCallback(std::uint32_t callback,std::uint32_t skill,
    std::uint32_t context,std::uint32_t actor,std::uint32_t target) {
    impl_->InvokeCallback(callback,skill,context,actor,target);
}

} // namespace pal4::portable
