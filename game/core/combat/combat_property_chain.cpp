#include "core/combat/combat_property_chain.h"

#include "core/characters/actor_damage_accessors.h"
#include "core/characters/actor_manager_player_combat_actor.h"
#include "core/characters/actor_property_count_callbacks.h"
#include "core/characters/native_player_field_schema.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/objects/object_memory.h"
#include "core/scripting/script_object_factory.h"
#include "core/scripting/script_property_chain.h"

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kMonsterBaseVtable = 0x845e70u;
constexpr std::uint32_t kPlayerBaseVtable = 0x846130u;
constexpr std::uint32_t kMonsterImageBytes = 0x490u;
constexpr std::uint32_t kPropertyOwnerOffset = 796u;
constexpr std::uint32_t kPropertyRootOffset = 800u;

std::uint32_t SchemaToken(std::uint32_t token, std::uint32_t first,
                          std::size_t count, const char* description) {
    if (token < first || static_cast<std::size_t>(token - first) >= count)
        throw std::invalid_argument(std::string("invalid Combat ") + description + " token");
    return token - first;
}
}

struct CombatPropertyChainOwner::Impl final : IScriptObjectFactoryRuntime,
    IScriptPropertyChainRuntime, IScriptPropertyForwardRuntime,
    IActorDamageConstructionRuntime, IActorPropertyCountCallbackRuntime {
    CombatActorRegistry& registry;
    const std::uint32_t actor_id;
    CombatActorRegistry::Lease lease;
    ObjectMemory memory;
    std::uint32_t actor_image{};
    std::uint32_t actor_image_bytes{};
    std::uint32_t actor_vtable{};
    std::uint32_t base_node{};
    std::uint32_t base_vtable{};
    std::unordered_map<std::uint32_t, std::uint32_t> nodes;
    std::unordered_set<std::uint32_t> destroying;
    std::vector<NativePlayerBasicField> basic_fields{NativePlayerBasicFieldSchema::Build()};
    std::vector<NativePlayerBasicField> binding_fields{NativePlayerFieldSchema::Build()};
    std::vector<ScriptBindingSpec> bindings{NativePlayerFieldSchema::ScriptBindings()};

    Impl(CombatActorRegistry& actors, std::uint32_t identity)
        : registry(actors), actor_id(identity), lease(actors.Retain(identity)) {
        if (registry.Kind(actor_id) == CombatActorKind::monster) {
            (void)registry.Monster(actor_id).ActorState();
            base_vtable = kMonsterBaseVtable;
            actor_vtable = 0x844d08u;
            actor_image_bytes = kMonsterImageBytes;
        } else {
            (void)registry.Player(actor_id).ActorState();
            base_vtable = kPlayerBaseVtable;
            actor_vtable = ActorManagerPlayerCombatActor::kVtable;
            actor_image_bytes = ActorManagerPlayerCombatActor::kObjectSize;
        }

        actor_image = memory.Allocate(actor_image_bytes);
        base_node = memory.Allocate(12u);
        if (!actor_image || !base_node)
            throw std::bad_alloc();
        nodes.emplace(base_node, base_vtable);
        if (registry.Kind(actor_id) == CombatActorKind::monster)
            (void)ActorDamageAccessors::Construct(base_node, *this);
        else
            (void)ActorDamageAccessors::ConstructCountCallback(base_node, *this);
        memory.WriteDword(actor_image, actor_vtable);
        memory.WriteDword(actor_image + kPropertyOwnerOffset, 1u);
        memory.WriteDword(actor_image + kPropertyRootOffset, base_node);
    }

    ~Impl() {
        const auto root = memory.ReadDword(actor_image + kPropertyRootOffset);
        if (root) DestroyNode(root);
        nodes.clear();
        if (actor_image) (void)memory.Free(actor_image);
    }

    void CheckActor(std::uint32_t identity) const {
        if (identity != actor_id || !registry.Contains(identity))
            throw std::out_of_range("Combat property actor identity is stale or foreign");
        if (registry.Kind(identity) == CombatActorKind::monster)
            (void)registry.Monster(identity).ActorState();
        else
            (void)registry.Player(identity).ActorState();
    }

    std::uint32_t Allocate(std::uint32_t bytes) override {
        const auto node = memory.Allocate(bytes);
        if (node) nodes.emplace(node, 0u);
        return node;
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        memory.WriteDword(address, value);
        if (const auto it = nodes.find(address); it != nodes.end())
            it->second = value;
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        return memory.ReadDword(address);
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        return memory.ReadByte(address);
    }
    void WriteByte(std::uint32_t address, std::uint8_t value) override {
        memory.WriteByte(address, value);
    }

    void RequireRoot(std::uint32_t root) {
        std::unordered_set<std::uint32_t> visited;
        for (auto node = root; node; node = memory.ReadDword(node + 8u)) {
            const auto found = nodes.find(node);
            if (found == nodes.end())
                throw std::invalid_argument("foreign Combat property node");
            const auto table = memory.ReadDword(node);
            if (table != base_vtable && table != 0x847730u && table != 0x8475d0u &&
                table != 0x847470u && table != 0x847310u)
                throw std::logic_error("Combat property node vtable is not bound");
            if (!visited.insert(node).second)
                throw std::logic_error("cyclic Combat property chain");
            const auto next = memory.ReadDword(node + 8u);
            if (table == base_vtable) {
                if (next || node != base_node)
                    throw std::logic_error("Combat base property terminal is malformed");
                return;
            }
            if (!next || memory.ReadByte(node + 4u) == 0u)
                throw std::logic_error("Combat status property lost its owned terminal: node=" +
                    std::to_string(node) + " table=" + std::to_string(table) +
                    " active=" + std::to_string(memory.ReadByte(node + 4u)) +
                    " link=" + std::to_string(next));
        }
        throw std::logic_error("Combat property chain has no constructor-created base terminal");
    }

    bool IsBlocking(std::uint32_t node) {
        const auto table = memory.ReadDword(node);
        return table == 0x847730u || table == 0x847310u;
    }

    std::uint32_t CreateStatus(std::uint32_t group, std::uint32_t variant) {
        if (group > 8u || (variant != 0u &&
            !(group == 1u && variant <= 4u))) {
            throw std::logic_error("Combat status property variant is not bound: group=" +
                std::to_string(group) + " variant=" + std::to_string(variant));
        }
        const auto output = memory.Allocate(8u);
        try {
            (void)ScriptObjectFactory::Create(output, static_cast<std::int32_t>(group),
                                              static_cast<std::int32_t>(variant), *this);
        } catch (...) {
            (void)memory.Free(output);
            throw;
        }
        const auto status = memory.ReadDword(output + 4u);
        (void)memory.Free(output);
        if (!status) return 0u;
        const auto previous = memory.ReadDword(actor_image + kPropertyRootOffset);
        RequireRoot(previous);
        std::array<std::uint32_t, 2u> source_words{
            memory.ReadDword(actor_image + kPropertyOwnerOffset), previous};
        const auto source = memory.MapBorrowed(source_words);
        bool linked = false;
        bool committed = false;
        try {
            (void)ScriptPropertyChain::AssignLinkFromSlot(status, source, *this);
            linked = true;
            RequireRoot(status);
            memory.WriteDword(actor_image + kPropertyOwnerOffset, 1u);
            memory.WriteDword(actor_image + kPropertyRootOffset, status);
            memory.UnmapBorrowed(source);
            committed = true;
            if (group == 1u)
                ScriptPropertyChain::UpdateFromCurrent(status, 0, *this);
            RequireRoot(memory.ReadDword(actor_image + kPropertyRootOffset));
        } catch (const std::exception& error) {
            if (!committed) {
                memory.UnmapBorrowed(source);
            }
            if (linked && !committed) {
                memory.WriteByte(status + 4u, 0u);
                memory.WriteDword(status + 8u, 0u);
                memory.WriteDword(actor_image + kPropertyRootOffset, previous);
                DestroyNode(status);
            }
            throw std::logic_error("Combat status group=" + std::to_string(group) +
                " variant=" + std::to_string(variant) + ": " + error.what());
        }
        return status;
    }

    void DestroyNode(std::uint32_t node) {
        if (!nodes.contains(node) || !destroying.insert(node).second)
            throw std::logic_error("foreign or recursive Combat property destruction");
        try {
            (void)ScriptPropertyChain::DestroyBase12(node, *this);
            nodes.erase(node);
            (void)memory.Free(node);
            destroying.erase(node);
        } catch (...) {
            destroying.erase(node);
            throw;
        }
    }

    std::uint32_t CallLink(std::uint32_t node, std::uint32_t slot,
                           std::int32_t first, std::int32_t second) override {
        if (!nodes.contains(node))
            throw std::invalid_argument("foreign Combat property virtual target");
        if (slot == 0u) {
            if (first != 1 || second != 0)
                throw std::invalid_argument("Combat property delete arguments");
            DestroyNode(node);
            return 0u;
        }
        if (slot == 20u || slot == 24u || slot == 344u) return 0u;
        RequireRoot(node);
        if (slot == 4u) {
            if (IsBlocking(node)) return ScriptPropertyChain::ReturnZero();
            return ScriptPropertyChain::AllowsAtFour(node, first, *this);
        }
        if (slot == 8u) {
            const auto table = memory.ReadDword(node);
            if (table == 0x8475d0u || table == 0x847470u)
                return table == 0x8475d0u
                    ? ActorPropertyCountCallbacks::AllowsExceptThreeFour(
                          node, first, second, *this)
                    : ActorPropertyCountCallbacks::AllowsExceptTwoFour(
                          node, first, second, *this);
            return ScriptPropertyChain::AllowsAtEight(node, first, second, *this);
        }
        if (slot == 12u)
            return ScriptPropertyChain::AllowsAtTwelve(node, first, second, *this);
        if (slot == 16u)
            return static_cast<std::uint32_t>(CallValue(node, slot, first));
        if (slot == 148u) {
            const auto table=memory.ReadDword(node);
            if(table==base_vtable){
                const auto index=std::bit_cast<std::uint32_t>(second);
                return index>7u?index:ReadModeledPropertyWord(1u+index);
            }
            if(table==0x847730u || table==0x8475d0u || table==0x847470u || table==0x847310u)
                return CallLink(memory.ReadDword(node+8u),slot,first,second);
            throw std::logic_error("Combat status indexed property virtual is not bound");
        }
        if (slot == 152u) {
            const auto table=memory.ReadDword(node);
            if(table==base_vtable){
                const auto index=std::bit_cast<std::uint32_t>(second);
                const auto value=registry.Kind(actor_id)==CombatActorKind::player
                    ? registry.Player(actor_id).CurrentStat(index)
                    : registry.Monster(actor_id).CurrentStat(index);
                return std::bit_cast<std::uint32_t>(value);
            }
            if(table==0x847730u || table==0x8475d0u || table==0x847470u || table==0x847310u)
                return CallLink(memory.ReadDword(node+8u),slot,first,second);
            throw std::logic_error("Combat status current stat property virtual is not bound");
        }
        if (slot >= 236u && slot <= 300u && (slot-236u)%8u==0u) {
            if (memory.ReadDword(node) == base_vtable)
                return ReadModeledPropertyWord(73u+(slot-236u)/8u);
            return CallLink(memory.ReadDword(node + 8u), slot, 0, 0);
        }
        if (slot == 272u) {
            if (memory.ReadDword(node) != base_vtable)
                return CallLink(memory.ReadDword(node + 8u), slot, first, 0);
            const auto value=std::bit_cast<std::uint32_t>(first);
            return static_cast<std::uint32_t>(registry.Kind(actor_id)==CombatActorKind::player
                ? registry.Player(actor_id).SetHealthState(value)
                : registry.Monster(actor_id).SetHealthState(value));
        }
        throw std::invalid_argument("unsupported Combat property virtual slot");
    }

    std::int32_t CallValue(std::uint32_t node, std::uint32_t slot,
                           std::int32_t value) override {
        if (!nodes.contains(node))
            throw std::invalid_argument("foreign Combat property value target");
        if (slot == 16u)
            return memory.ReadDword(node) == base_vtable
                ? static_cast<std::int32_t>(ActorDamageAccessors::GetPropertyCount())
                : 1;
        return static_cast<std::int32_t>(CallLink(node, slot, value, 0));
    }

    ScriptForwardResult PreservedRegisters() override { return {}; }
    ScriptForwardResult CallVirtual(std::uint32_t node, std::uint32_t slot,
                                   std::span<const std::uint32_t> arguments) override {
        if (!nodes.contains(node))
            throw std::invalid_argument("foreign Combat property notification target");
        const auto table = memory.ReadDword(node);
        if (table == base_vtable) {
            if (slot != 28u && slot != 32u && slot != 36u && slot != 40u && slot != 44u && slot != 48u && slot != 52u && slot != 56u && slot != 60u && slot != 64u && slot != 68u && slot != 72u && slot != 76u && slot != 80u && slot != 84u && slot != 88u && slot != 96u && slot != 100u && slot != 104u && slot != 108u)
                throw std::invalid_argument("unsupported Combat base property notification");
            return PreservedRegisters();
        }
        if (slot == 28u)
            return ScriptPropertyForwarders::Forward28(node, arguments, *this);
        if (slot == 32u)
            return ScriptPropertyForwarders::Forward32(node, arguments, *this);
        if (slot == 36u) return ScriptPropertyForwarders::Forward36(node, arguments, *this);
        if (slot == 40u) return ScriptPropertyForwarders::Forward40(node, arguments, *this);
        if (slot == 44u) return ScriptPropertyForwarders::Forward44(node, arguments, *this);
        if (slot == 48u) return ScriptPropertyForwarders::Forward48(node, arguments, *this);
        if (slot == 76u) return ScriptPropertyForwarders::Forward76(node, arguments, *this);
        if (slot == 72u) return ScriptPropertyForwarders::Forward72(node, arguments, *this);
        if (slot == 80u) return ScriptPropertyForwarders::Forward80(node, arguments, *this);
        if (slot == 84u) return ScriptPropertyForwarders::Forward84(node, arguments, *this);
        if (slot == 52u) return ScriptPropertyForwarders::Forward52(node, arguments, *this);
        if (slot == 56u) return ScriptPropertyForwarders::Forward56(node, arguments, *this);
        if (slot == 64u) return ScriptPropertyForwarders::Forward64(node, arguments, *this);
        if (slot == 68u) return ScriptPropertyForwarders::Forward68(node, arguments, *this);
        if (slot == 88u) return ScriptPropertyForwarders::Forward88(node, arguments, *this);
        if (slot == 60u)
            return ScriptPropertyForwarders::Forward60(node, arguments, *this);
        if (slot == 96u)
            return ScriptPropertyForwarders::Forward96(node, arguments, *this);
        if (slot == 100u)
            return ScriptPropertyForwarders::Forward100(node, arguments, *this);
        if (slot == 104u)
            return ScriptPropertyForwarders::Forward104(node, arguments, *this);
        if (slot == 108u)
            return ScriptPropertyForwarders::Forward108(node, arguments, *this);
        throw std::invalid_argument("unsupported Combat status property notification");
    }

    std::uint32_t OwnerAllows(std::uint32_t owner, std::uint32_t slot,
                              std::int32_t first, std::int32_t mode) override {
        if (slot != 8u) throw std::invalid_argument("Combat status predicate slot");
        return CallLink(owner, slot, first, mode);
    }
    std::int32_t OwnerValue(std::uint32_t, std::uint32_t,
                            std::int32_t, std::int32_t) override {
        throw std::logic_error("Combat status value callback is outside the bound M01 path");
    }

    std::int32_t ReadCurrentStat(std::uint32_t index) const {
        if (registry.Kind(actor_id) == CombatActorKind::monster)
            return registry.Monster(actor_id).CurrentStat(index);
        return registry.Player(actor_id).CurrentStat(index);
    }
    std::int32_t SetCurrentStat(std::uint32_t index, std::int32_t value) {
        if (registry.Kind(actor_id) == CombatActorKind::monster)
            return registry.Monster(actor_id).SetCurrentStat(index, value);
        return registry.Player(actor_id).SetCurrentStat(index, value);
    }
    PlayerActorState ActorState() const {
        return registry.Kind(actor_id) == CombatActorKind::monster
            ? registry.Monster(actor_id).ActorState()
            : registry.Player(actor_id).ActorState();
    }

    std::uint32_t ReadModeledPropertyWord(std::uint32_t index) const {
        const auto state = ActorState();
        if (index >= state.current.size())
            throw std::out_of_range("Combat actor-state word is outside the model image");
        return state.current[index];
    }

    std::uint32_t ReadActorStateWord(std::uint32_t scalar_index) const {
        if (scalar_index > 4u)
            throw std::out_of_range("unsupported M01 actor scalar index");
        return ReadModeledPropertyWord(61u+scalar_index);
    }

    void WriteActorStateWord(std::uint32_t scalar_index, std::uint32_t value_bits) {
        if (ReadActorStateWord(scalar_index) != value_bits)
            throw std::logic_error("Combat actor-state word mutation is not bound");
    }

    std::uint32_t FindBasicToken(std::uint32_t token) const {
        return SchemaToken(token, 1000u, basic_fields.size(), "game property");
    }
    std::uint32_t FindBindingToken(std::uint32_t token) const {
        return SchemaToken(token, 2000u, bindings.size(), "script binding");
    }
};

CombatPropertyChainOwner::CombatPropertyChainOwner(CombatActorRegistry& registry,
                                                   std::uint32_t actor_id)
    : impl_(std::make_unique<Impl>(registry, actor_id)) {}
CombatPropertyChainOwner::~CombatPropertyChainOwner() = default;
std::uint32_t CombatPropertyChainOwner::ActorId() const noexcept { return impl_->actor_id; }
std::uint32_t CombatPropertyChainOwner::ActorImage() const noexcept { return impl_->actor_image; }
std::uint32_t CombatPropertyChainOwner::PropertyRoot() const {
    impl_->CheckActor(impl_->actor_id);
    const auto root = impl_->memory.ReadDword(impl_->actor_image + kPropertyRootOffset);
    impl_->RequireRoot(root);
    return root;
}
std::uint32_t CombatPropertyChainOwner::CreateStatus(std::uint32_t group,
                                                     std::uint32_t variant) {
    impl_->CheckActor(impl_->actor_id);
    return impl_->CreateStatus(group, variant);
}
void CombatPropertyChainOwner::ClearPrimaryStatuses() {
    impl_->CheckActor(impl_->actor_id);
    impl_->RequireRoot(impl_->memory.ReadDword(impl_->actor_image+kPropertyRootOffset));
    // The actor's owned-property pair has the same layout as a chain link.
    ScriptPropertyChain::PropagateByValue(impl_->actor_image+792u,
        std::bit_cast<std::int32_t>(impl_->actor_image),1,*impl_);
    impl_->RequireRoot(impl_->memory.ReadDword(impl_->actor_image+kPropertyRootOffset));
}
bool CombatPropertyChainOwner::HasOnlyBase() const {
    impl_->CheckActor(impl_->actor_id);
    const auto root=impl_->memory.ReadDword(impl_->actor_image+kPropertyRootOffset);
    impl_->RequireRoot(root);
    return root==impl_->base_node;
}
void CombatPropertyChainOwner::DispatchBaseResetEvent(std::uint32_t group) {
    if (!HasOnlyBase()) throw std::logic_error("Combat reset requires base property chain");
    ScriptPropertyChain::PropagateByValue(PropertyRoot(),std::bit_cast<std::int32_t>(impl_->actor_image),
                                          std::bit_cast<std::int32_t>(group),*impl_);
}
void CombatPropertyChainOwner::ResetStatusGroup(std::uint32_t group) {
    auto& p=*impl_;p.CheckActor(p.actor_id);
    if(group>8u)throw std::out_of_range("Combat reset status group");
    const auto remove=[&](auto&& self)->void {
        const auto current=p.memory.ReadDword(p.actor_image+kPropertyRootOffset);
        p.RequireRoot(current);
        if(static_cast<std::uint32_t>(p.CallValue(current,16u,0))!=group) {
            ScriptPropertyChain::PropagateByValue(current,std::bit_cast<std::int32_t>(p.actor_image),
                                                   std::bit_cast<std::int32_t>(group),p);
            return;
        }
        const auto owned=p.memory.ReadByte(p.actor_image+kPropertyOwnerOffset);
        p.memory.WriteByte(p.actor_image+kPropertyOwnerOffset,0u);
        const auto next_owned=p.memory.ReadByte(current+4u);
        const auto next=p.memory.ReadDword(current+8u);
        p.memory.WriteByte(current+4u,0u);
        p.memory.WriteByte(p.actor_image+kPropertyOwnerOffset,next_owned);
        p.memory.WriteDword(p.actor_image+kPropertyRootOffset,next);
        (void)p.CallLink(current,24u,std::bit_cast<std::int32_t>(p.actor_image),0);
        self(self);
        if(owned)(void)p.CallLink(current,0u,1,0);
    };
    remove(remove);
}
std::uint32_t CombatPropertyChainOwner::QueryStatus(std::uint32_t index) const {
    if(index>8u)throw std::out_of_range("Combat status index");
    return impl_->CallLink(PropertyRoot(),236u+8u*index,0,0);
}
bool CombatPropertyChainOwner::AllowsAction(std::int32_t action) const {
    const auto root = PropertyRoot();
    return impl_->CallLink(root, 4u, action, 0) != 0u;
}
bool CombatPropertyChainOwner::AllowsCommand(std::int32_t command,
                                            std::int32_t mode) const {
    const auto root = PropertyRoot();
    return impl_->CallLink(root, 8u, command, mode) != 0u;
}
bool CombatPropertyChainOwner::AllowsNormalAttack() const {
    const auto root = PropertyRoot();
    return impl_->CallLink(root, 8u, std::bit_cast<std::int32_t>(impl_->actor_image), 0) != 0u;
}
std::uint8_t CombatPropertyChainOwner::CommandAvailability(std::uint32_t command) const {
    if(command>=6u)throw std::out_of_range("Combat command availability index");
    return static_cast<std::uint8_t>(impl_->CallLink(PropertyRoot(),8u,
        std::bit_cast<std::int32_t>(impl_->actor_image),std::bit_cast<std::int32_t>(command)));
}
void CombatPropertyChainOwner::BroadcastTurn(){
    if(!HasOnlyBase())throw std::logic_error("Combat turn property broadcast requires the base chain");
    (void)ScriptPropertyChain::BroadcastValue(PropertyRoot(),std::bit_cast<std::int32_t>(impl_->actor_image),*impl_);
}
bool CombatPropertyChainOwner::AllowsDamage(std::int32_t action) const {
    const auto root = PropertyRoot();
    return ScriptPropertyChain::AllowsAtTwelve(root,
        std::bit_cast<std::int32_t>(impl_->actor_image), action, *impl_) != 0u;
}
std::int32_t CombatPropertyChainOwner::PropertyCount() const {
    const auto root = PropertyRoot();
    return impl_->CallValue(root, 16u, 0);
}
std::uint32_t CombatPropertyChainOwner::Query236() const {
    return impl_->CallLink(PropertyRoot(), 236u, 0, 0);
}
std::uint32_t CombatPropertyChainOwner::Query244() const {
    return impl_->CallLink(PropertyRoot(), 244u, 0, 0);
}
std::uint32_t CombatPropertyChainOwner::Query252() const {
    return impl_->CallLink(PropertyRoot(), 252u, 0, 0);
}
std::uint32_t CombatPropertyChainOwner::Query268() const {
    return impl_->CallLink(PropertyRoot(), 268u, 0, 0);
}
std::uint32_t CombatPropertyChainOwner::QueryStat(std::uint32_t index) const {
    return impl_->CallLink(PropertyRoot(),148u,std::bit_cast<std::int32_t>(impl_->actor_image),std::bit_cast<std::int32_t>(index));
}
std::uint32_t CombatPropertyChainOwner::QueryCurrentStat(std::uint32_t index) const {
    return impl_->CallLink(PropertyRoot(),152u,std::bit_cast<std::int32_t>(impl_->actor_image),std::bit_cast<std::int32_t>(index));
}
std::uint32_t CombatPropertyChainOwner::QueryActionState() const {
    return impl_->CallLink(PropertyRoot(),292u,0,0);
}
double CombatPropertyChainOwner::QueryAttackFactor(std::uint32_t index) const {
    if(index>4u)throw std::out_of_range("Combat attack factor index");
    auto node=PropertyRoot();
    impl_->RequireRoot(node);
    while(node!=impl_->base_node){
        const auto table=impl_->memory.ReadDword(node);
        if(table!=0x847730u && table!=0x8475d0u && table!=0x847470u && table!=0x847310u)
            throw std::logic_error("Combat attack factor property is not bound");
        node=impl_->memory.ReadDword(node+8u);
    }
    class Runtime final : public IActorDamageAccessorRuntime {
        Impl& model;
    public:
        explicit Runtime(Impl& value):model(value){}
        std::uint32_t ReadWord(std::uint32_t address) override {
            if(address<0x1000u+584u || address>0x1000u+600u || (address-0x1000u-584u)%4u)
                throw std::out_of_range("Combat attack factor address");
            return model.ReadModeledPropertyWord((address-0x1000u-340u)/4u);
        }
        void WriteWord(std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected attack factor write");}
        void WriteByte(std::uint32_t,std::uint8_t) override{throw std::logic_error("unexpected attack factor write");}
        std::int32_t CallIntGet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected attack factor call");}
        std::int32_t CallIntSet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::int32_t) override{throw std::logic_error("unexpected attack factor call");}
        double CallFloatGet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected attack factor call");}
        std::int32_t CallFloatSet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected attack factor call");}
    } runtime(*impl_);
    return ActorDamageAccessors::GetFloat584(0x1000u,static_cast<std::int32_t>(index),runtime);
}
std::uint32_t CombatPropertyChainOwner::QueryAiType() const {
    auto node=PropertyRoot();impl_->RequireRoot(node);
    while(node!=impl_->base_node){
        const auto table=impl_->memory.ReadDword(node);
        if(table!=0x847730u && table!=0x8475d0u && table!=0x847470u && table!=0x847310u)
            throw std::logic_error("Combat AI type property is not bound");
        node=impl_->memory.ReadDword(node+8u);
    }
    class Runtime final : public IActorDamageAccessorRuntime {
        Impl& model;
    public:
        explicit Runtime(Impl& value):model(value){}
        std::uint32_t ReadWord(std::uint32_t address) override{
            if(address!=0x1000u+672u)throw std::out_of_range("Combat AI type address");
            return model.ReadModeledPropertyWord(83u);
        }
        void WriteWord(std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected AI type write");}
        void WriteByte(std::uint32_t,std::uint8_t) override{throw std::logic_error("unexpected AI type write");}
        std::int32_t CallIntGet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected AI type call");}
        std::int32_t CallIntSet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::int32_t) override{throw std::logic_error("unexpected AI type call");}
        double CallFloatGet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected AI type call");}
        std::int32_t CallFloatSet(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected AI type call");}
    } runtime(*impl_);
    return ActorDamageAccessors::GetActorCount672(0x1000u,runtime);
}
ScriptForwardResult CombatPropertyChainOwner::Forward28(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward28(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward32(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward32(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward36(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward36(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward48(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward48(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward76(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward76(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward44(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward44(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward40(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward40(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward68(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward68(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward72(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward72(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward80(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward80(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward84(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward84(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward52(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward52(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward56(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward56(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward64(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward64(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward88(std::uint32_t actor_id,std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);return ScriptPropertyForwarders::Forward88(PropertyRoot(),arguments,*impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward104(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward104(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward108(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward108(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward96(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward96(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward100(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward100(PropertyRoot(), arguments, *impl_);
}
ScriptForwardResult CombatPropertyChainOwner::Forward60(
    std::uint32_t actor_id, std::span<const std::uint32_t> arguments) {
    impl_->CheckActor(actor_id);
    return ScriptPropertyForwarders::Forward60(PropertyRoot(), arguments, *impl_);
}

float CombatPropertyChainOwner::ReadEventAttribute(
    std::uint32_t actor_id, std::uint32_t game_token) const {
    impl_->CheckActor(actor_id);
    const auto index = impl_->FindBasicToken(game_token);
    const auto& field = impl_->basic_fields[index];
    if (field.name == "CA_HP") return static_cast<float>(impl_->ReadCurrentStat(7u));
    if (field.name == "CA_MP") return static_cast<float>(impl_->ReadCurrentStat(9u));
    const auto offset = field.slot_offset - 0x658u;
    if (offset % 4u || offset / 4u >= impl_->ActorState().current.size())
        throw std::logic_error("Combat game property is outside the live model state: " + field.name);
    const auto bits = impl_->ReadModeledPropertyWord(offset / 4u);
    return field.type == 2u ? std::bit_cast<float>(bits)
                            : static_cast<float>(std::bit_cast<std::int32_t>(bits));
}

std::int32_t CombatPropertyChainOwner::WriteEventAttribute(
    std::uint32_t actor_id, std::uint32_t binding_token,
    std::uint32_t value_bits,const std::function<void(std::uint32_t)>& conditional_cleanup) {
    impl_->CheckActor(actor_id);
    const auto index = impl_->FindBindingToken(binding_token);
    const auto& binding = impl_->bindings[index];
    if (binding.name == "EAST_E") {
        const auto value=static_cast<double>(std::bit_cast<float>(value_bits));
        std::uint32_t integer_bits{};
        constexpr double kInt64Limit=9223372036854775808.0;
        if(std::isfinite(value) && value>=-kInt64Limit && value<kInt64Limit)
            integer_bits=static_cast<std::uint32_t>(static_cast<std::int64_t>(value));
        if(integer_bits==3u && impl_->ReadModeledPropertyWord(78u)==1u)
            throw std::logic_error("Combat death event revive-status branch is not bound");
        if(integer_bits==0u && !conditional_cleanup)
            throw std::logic_error("Combat health-state zero requires skill cleanup");
        const auto root=PropertyRoot();
        const auto result=impl_->CallLink(root,272u,std::bit_cast<std::int32_t>(integer_bits),0);
        if(result==0u){if(!conditional_cleanup)throw std::logic_error("Combat health-state zero requires skill cleanup");conditional_cleanup(43u);}
        // Factory group 4 yields an empty handle; supported chain nodes have
        // IDs 1 and 9, so HandleEvent(4) propagates through their real links.
        ScriptPropertyChain::PropagateByValue(PropertyRoot(),std::bit_cast<std::int32_t>(impl_->actor_image),4,*impl_);
        return std::bit_cast<std::int32_t>(result);
    }
    if (binding.name == "CA_HP" || binding.name == "CA_MP") {
        const auto value = static_cast<double>(std::bit_cast<float>(value_bits));
        std::uint32_t integer_bits{};
        constexpr double kInt64Limit = 9223372036854775808.0;
        if (std::isfinite(value) && value >= -kInt64Limit && value < kInt64Limit)
            integer_bits = static_cast<std::uint32_t>(static_cast<std::int64_t>(value));
        const auto stat = binding.name == "CA_HP" ? 7u : 9u;
        return impl_->SetCurrentStat(stat, std::bit_cast<std::int32_t>(integer_bits));
    }
    const auto field = std::find_if(impl_->binding_fields.begin(),
        impl_->binding_fields.end(), [&](const auto& candidate) {
            return candidate.name == binding.name;
        });
    if (field == impl_->binding_fields.end())
        throw std::logic_error("Combat script binding has no live model field: " + binding.name);
    const auto offset = field->slot_offset - 0x654u;
    if (offset % 4u || offset / 4u >= impl_->ActorState().current.size())
        throw std::logic_error("Combat script binding is outside the live model state: " + binding.name);
    if (impl_->ReadModeledPropertyWord(offset / 4u) != value_bits)
        throw std::logic_error("Combat script binding mutation is not bound: " + binding.name);
    return std::bit_cast<std::int32_t>(value_bits);
}

std::uint32_t CombatPropertyChainOwner::ReadActorStateWord(
    std::uint32_t actor_id, std::uint32_t index) const {
    impl_->CheckActor(actor_id);
    return impl_->ReadActorStateWord(index);
}

void CombatPropertyChainOwner::WriteActorStateWord(
    std::uint32_t actor_id, std::uint32_t index, std::uint32_t value_bits) {
    impl_->CheckActor(actor_id);
    impl_->WriteActorStateWord(index, value_bits);
}
}
