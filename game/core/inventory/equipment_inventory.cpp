#include "core/inventory/equipment_inventory.h"
#include "core/characters/player_equipment.h"
#include "core/base/collection_slot_group.h"
#include <algorithm>
#include <array>
#include <bit>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <variant>

namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
constexpr std::array<std::string_view,13> kTextFields{
    "EA_NAME","EA_DESCRIPTION","EA_LING_INFO","EA_EF1","EA_MODEL",
    "EA_TEXTURE","EA_EF2","EA_LING_NAME","EA_LHAND","EA_RHAND",
    "EA_EF3","",""};
std::string TextValue(const EquipmentDefinition& definition,std::string_view name){
    if(name.empty())return {};
    const auto found=std::find_if(definition.fields.begin(),definition.fields.end(),
        [&](const auto& field){return field.name==name;});
    if(found==definition.fields.end() || found->type!=2u ||
       !std::holds_alternative<std::string>(found->value))
        throw std::logic_error("equipment text field is not bound");
    return std::get<std::string>(found->value);
}
bool ValueMatches(std::uint32_t type,const RoleValue& value){
    return (type==1u && std::holds_alternative<std::uint32_t>(value)) ||
           (type==2u && std::holds_alternative<std::string>(value)) ||
           (type==3u && std::holds_alternative<float>(value));
}
}
struct EquipmentInventory::Impl final:pal4::ICollectionSlotGroupProcessRuntime {
    static constexpr std::uint32_t group=0x1000,records=0x100000,definitions=0x20000000,
        slot_data=0x30000000,blocks_begin=0x40000000,stride=0x1000;
    const EquipmentCatalog& catalog;
    std::array<std::uint32_t,34> image{};
    std::vector<EquipmentInstance> instances;
    std::vector<std::array<std::string,13>> archive_texts;
    std::vector<std::array<std::uint32_t,2>> archive_reserved_words;
    std::vector<const EquipmentDefinition*> sources;
    std::array<std::vector<std::uint32_t>,7> slots;
    std::set<std::uint32_t> acquired;
    std::function<void(std::uint32_t)> discovery_observer;
    std::map<std::uint32_t,std::vector<std::uint32_t>> blocks;
    std::uint32_t next_block=blocks_begin;
    explicit Impl(const EquipmentCatalog& c):catalog(c){(void)pal4::CollectionSlotGroup::Construct(group,0,0,*this);}
    const EquipmentInstance& Instance(std::uint32_t token)const{
        Require(token>=records && token<definitions && (token-records)%stride==0 && (token-records)/stride<instances.size(),"invalid equipment snapshot token");
        return instances[(token-records)/stride];
    }
    EquipmentInstance& MutableInstance(std::uint32_t token){return const_cast<EquipmentInstance&>(std::as_const(*this).Instance(token));}
    const EquipmentDefinition& Source(std::uint32_t token)const{
        Require(token>=definitions && token<slot_data && (token-definitions)%stride==0 && (token-definitions)/stride<sources.size(),"invalid equipment definition token");
        return *sources[(token-definitions)/stride];
    }
    std::uint32_t& BlockWord(std::uint32_t address){
        auto found=blocks.upper_bound(address);Require(found!=blocks.begin(),"unknown equipment collection buffer");--found;
        const auto offset=address-found->first;Require(offset%4==0 && offset/4<found->second.size(),"equipment collection buffer bounds");
        return found->second[offset/4];
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        Require(address%4==0,"unaligned equipment collection word");
        if(address>=group && address<group+sizeof(image))return image[(address-group)/4];
        if(address>=records && address<definitions){
            const auto offset=(address-records)%stride;const auto& item=Instance(address-offset);
            if(offset==400)return item.sequence;
            if(offset==148)return item.snapshot.type;
            throw std::logic_error("unbound equipment snapshot field");
        }
        if(address>=definitions && address<slot_data){
            const auto offset=(address-definitions)%stride;Require(offset==148,"unbound equipment definition field");return Source(address-offset).type;
        }
        if(address>=slot_data && address<blocks_begin){
            const auto slot=(address-slot_data)/0x100000,offset=(address-slot_data)%0x100000;
            Require(slot<slots.size() && offset/4<slots[slot].size(),"equipment slot buffer bounds");return slots[slot][offset/4];
        }
        return BlockWord(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{
        Require(address%4==0,"unaligned equipment collection write");
        if(address>=group && address<group+sizeof(image)){image[(address-group)/4]=value;return;}
        if(address>=records && address<definitions){const auto offset=(address-records)%stride;Require(offset==400,"unbound equipment snapshot write");MutableInstance(address-offset).sequence=value;return;}
        BlockWord(address)=value;
    }
    void WriteByte(std::uint32_t address,std::uint8_t value)override{
        Require(address>=group && address<group+sizeof(image),"unbound equipment collection byte");
        auto& word=image[(address-group)/4];const auto shift=(address%4)*8;word=(word&~(0xffu<<shift))|(std::uint32_t(value)<<shift);
    }
    void DestroyEntry(std::uint32_t)override{throw std::logic_error("equipment removal is not bound");}
    void FreeMemory(std::uint32_t address)override{if(address)Require(blocks.erase(address)==1,"unknown equipment buffer free");}
    void ReportInvalidSlot(std::int32_t,std::uint32_t line)override{Require(line==0xcd || line==0xd4,"unexpected equipment slot diagnostic");}
    std::uint32_t FindGameData(std::uint32_t id)override{
        const auto found=catalog.definitions.find(id);if(found==catalog.definitions.end())return 0;
        const auto existing=std::find(sources.begin(),sources.end(),&found->second);
        if(existing!=sources.end())return definitions+static_cast<std::uint32_t>(existing-sources.begin())*stride;
        Require(sources.size()<(slot_data-definitions)/stride,"equipment definition token limit");
        const auto token=definitions+static_cast<std::uint32_t>(sources.size())*stride;sources.push_back(&found->second);return token;
    }
    std::uint32_t AllocateMemory(std::uint32_t bytes)override{
        if(bytes==0x194){
            Require(instances.size()<(definitions-records)/stride,"equipment snapshot token limit");
            const auto token=records+static_cast<std::uint32_t>(instances.size())*stride;instances.emplace_back();
            archive_texts.emplace_back();archive_reserved_words.emplace_back();return token;
        }
        Require(bytes>0 && bytes<=0x1000 && bytes%4==0 && next_block<0xffffe000,"equipment recent buffer allocation bounds");
        const auto token=next_block;next_block+=0x1000;blocks.emplace(token,std::vector<std::uint32_t>(bytes/4));return token;
    }
    void CopyItemSnapshot(std::uint32_t destination,std::uint32_t source)override{
        auto& item=MutableInstance(destination);const auto& original=Source(source);
        item.definition=original.id;item.snapshot=original; // Deep copies every text and numeric field.
        std::array<std::string,13> texts{};
        for(std::size_t i=0;i<texts.size();++i)texts[i]=TextValue(original,kTextFields[i]);
        archive_texts.at((destination-records)/stride)=std::move(texts);
    }
    void AppendToSlot(std::uint32_t slot,std::uint32_t snapshot)override{
        constexpr auto first_slot=group+8;
        constexpr std::uint32_t slot_stride=16;
        Require(slot>=first_slot,"invalid equipment collection slot");
        const auto offset=slot-first_slot;
        const auto category=offset/slot_stride;
        Require(offset%slot_stride==0 && category<slots.size(),"invalid equipment collection slot");
        auto& values=slots.at(category);
        values.push_back(snapshot);
        const auto begin=slot_data+category*0x100000;
        WriteWord(slot+4,begin);WriteWord(slot+8,begin+static_cast<std::uint32_t>(values.size())*4);
        WriteWord(slot+12,begin+static_cast<std::uint32_t>(values.capacity())*4);
    }
    void InsertGlobalData(std::uint32_t id,std::uint32_t snapshot)override{Require(Instance(snapshot).definition==id,"equipment discovery owner mismatch");if(discovery_observer)discovery_observer(id);acquired.insert(id);}
};
EquipmentInventory::EquipmentInventory(const EquipmentCatalog& c):impl_(std::make_unique<Impl>(c)){}
EquipmentInventory::~EquipmentInventory()=default;
std::uint32_t EquipmentInventory::Acquire(std::uint32_t id){return pal4::CollectionSlotGroup::ProcessGameData(Impl::group,id,*impl_);}
bool EquipmentInventory::Remove(std::uint32_t sequence) {
    // Rebuild the compact token table after deleting an instance. The roster
    // stores sequence numbers, which survive the rebuild.
    auto state = CaptureSaveState();
    if (!std::erase_if(state.instances, [sequence](const auto& item) {
            return item.sequence == sequence;
        }))
        return false;
    std::erase(state.recent, sequence);
    RestoreSaveState(state);
    return true;
}
void EquipmentInventory::BindDiscoveryObserver(std::function<void(std::uint32_t)> observer){
    if(observer && impl_->discovery_observer)throw std::logic_error("equipment discovery observer already bound");
    impl_->discovery_observer=std::move(observer);
}
const std::vector<EquipmentInstance>& EquipmentInventory::Instances()const{return impl_->instances;}
bool EquipmentInventory::SetEnchantment(std::uint32_t sequence,const EquipmentEnchantment& enchantment){
    auto found=std::find_if(impl_->instances.begin(),impl_->instances.end(),[&](const auto& item){return item.sequence==sequence;});
    if(found==impl_->instances.end())return false;
    auto replacement=found->snapshot;
    auto texts=impl_->archive_texts.at(static_cast<std::size_t>(found-impl_->instances.begin()));
    const auto set=[&](std::string_view name,RoleValue value,std::uint32_t type){
        auto field=std::find_if(replacement.fields.begin(),replacement.fields.end(),[&](const auto& f){return f.name==name;});
        if(field==replacement.fields.end() || field->type!=type)throw std::logic_error("enchantment equipment schema mismatch");
        field->value=std::move(value);
    };
    set("EA_SKILL_ID",enchantment.skill,1);replacement.skill=enchantment.skill;
    set("EA_LING_INFO",enchantment.info,2);texts[2]=enchantment.info;
    set("EA_LING_NAME",enchantment.name,2);texts[7]=enchantment.name;
    if(enchantment.effect){set("EA_EF2",*enchantment.effect,2);texts[6]=*enchantment.effect;}
    using std::swap;swap(found->snapshot,replacement);
    swap(impl_->archive_texts.at(static_cast<std::size_t>(found-impl_->instances.begin())),texts);
    return true;
}
bool EquipmentInventory::SetStrengthenedStats(std::uint32_t sequence,const PlayerStats& stats,std::uint32_t potential){
    auto found=std::find_if(impl_->instances.begin(),impl_->instances.end(),[&](const auto& item){return item.sequence==sequence;});
    if(found==impl_->instances.end())return false;
    auto replacement=found->snapshot;
    const auto set=[&](std::string_view name,RoleValue value,std::uint32_t type){
        auto field=std::find_if(replacement.fields.begin(),replacement.fields.end(),[&](const auto& f){return f.name==name;});
        if(field==replacement.fields.end() || field->type!=type)throw std::logic_error("strengthening equipment schema mismatch");
        field->value=std::move(value);
    };
    constexpr std::array<std::string_view,8> core{"CA_MAX_HP","CA_ADDITIONAL_RAGE","CA_MAX_MP","CA_PHYSICAL","CA_TOUGHNESS","CA_SPEED","CA_LUCKY","CA_WILL"};
    constexpr std::array<std::string_view,4> rates{"CA_ADDITIONAL_CRITICAL","CA_FEND_OFF","CA_ADDITIONAL_HITTING","CA_PAY_FOR_SPARE"};
    constexpr std::array<std::string_view,6> channels{"PHYSICAL","WATER","FIRE","THUNDER","AIR","EARTH"};
    constexpr std::array<std::string_view,5> elements{"EFE_WATER","EFE_FIRE","EFE_THUNDER","EFE_AIR","EFE_EARTH"};
    for(std::size_t i=0;i<core.size();++i)set(core[i],stats.core[i],1);
    for(std::size_t i=0;i<rates.size();++i)set(rates[i],stats.rates[i],3);
    for(std::size_t i=0;i<channels.size();++i){const auto name=std::string("CA_ATTACK_")+std::string(channels[i]);set(name+"_ADDITIONAL",stats.attack[i],1);set(name+"_REACT",stats.react[i],3);set(name+"_EXTRACT",stats.extract[i],3);}
    for(std::size_t i=0;i<elements.size();++i)set(elements[i],stats.elements[i],1);
    set("EA_FORGE_POTENTIAL",potential,1);
    replacement.stats=stats;
    found->snapshot=std::move(replacement);
    return true;
}
const EquipmentInstance& EquipmentInventory::Instance(std::uint32_t token)const{return impl_->Instance(token);}
bool EquipmentInventory::Seen(std::uint32_t id)const{return impl_->acquired.contains(id);}
const EquipmentCatalog& EquipmentInventory::Catalog()const noexcept{return impl_->catalog;}
std::span<const std::uint32_t> EquipmentInventory::Recent()const{
    const auto begin=impl_->image[0x7c/4],end=impl_->image[0x80/4];
    if(!begin)return {};
    const auto& storage=impl_->blocks.at(begin);Require(end>=begin && (end-begin)/4<=storage.size(),"equipment recent range bounds");
    return std::span(storage).first((end-begin)/4);
}
EquipmentInventorySaveState EquipmentInventory::CaptureSaveState()const{
    EquipmentInventorySaveState state;state.next_sequence=impl_->image[1];
    state.recent.assign(Recent().begin(),Recent().end());
    state.seen.assign(impl_->acquired.begin(),impl_->acquired.end());
    state.instances.reserve(impl_->instances.size());
    for(std::size_t i=0;i<impl_->instances.size();++i){
        const auto& instance=impl_->instances[i];
        state.instances.push_back({instance.sequence,instance.definition,instance.snapshot.type,
            instance.snapshot.skill,instance.snapshot.stats,instance.snapshot.fields,
            impl_->archive_texts.at(i),impl_->archive_reserved_words.at(i)});
    }
    return state;
}
EquipmentInventorySaveEntry EquipmentInventory::SaveDefinition(std::uint32_t id)const{
    const auto found=impl_->catalog.definitions.find(id);
    if(found==impl_->catalog.definitions.end())throw std::invalid_argument("equipment GameDB definition is not bound");
    const auto& definition=found->second;EquipmentInventorySaveEntry entry;
    entry.definition=id;entry.type=definition.type;entry.skill=definition.skill;
    entry.stats=definition.stats;entry.fields=definition.fields;
    for(std::size_t i=0;i<entry.archive_texts.size();++i)entry.archive_texts[i]=TextValue(definition,kTextFields[i]);
    return entry;
}
void EquipmentInventory::RestoreSaveState(const EquipmentInventorySaveState& state){
    std::set<std::uint32_t> sequences,acquired;
    std::array<std::vector<std::uint32_t>,7> slots;
    std::vector<EquipmentInstance> instances;instances.reserve(state.instances.size());
    std::vector<const EquipmentDefinition*> sources;sources.reserve(state.instances.size());
    std::vector<std::array<std::string,13>> texts;texts.reserve(state.instances.size());
    std::vector<std::array<std::uint32_t,2>> reserved;reserved.reserve(state.instances.size());
    for(const auto& saved:state.instances){
        const auto definition=impl_->catalog.definitions.find(saved.definition);
        if(definition==impl_->catalog.definitions.end() || saved.type>=slots.size() ||
           definition->second.type!=saved.type ||
           !sequences.insert(saved.sequence).second)
            throw std::invalid_argument("equipment save references unknown or duplicate state");
        // EA_SKILL_ID is serialized per instance and can differ from the Equip table.
        if(saved.fields.size()!=definition->second.fields.size())
            throw std::invalid_argument("equipment save field schema is incomplete");
        for(std::size_t i=0;i<saved.fields.size();++i){
            const auto& field=saved.fields[i];const auto& schema=definition->second.fields[i];
            if(field.name!=schema.name || field.type!=schema.type || !ValueMatches(field.type,field.value))
                throw std::invalid_argument("equipment save field schema differs from GameDB");
        }
        for(std::size_t i=0;i<kTextFields.size();++i)if(!kTextFields[i].empty()){
            const auto found=std::find_if(saved.fields.begin(),saved.fields.end(),[&](const auto& field){return field.name==kTextFields[i];});
            if(found==saved.fields.end() || std::get<std::string>(found->value)!=saved.archive_texts[i])
                throw std::invalid_argument("equipment save text extension differs from fields");
        }
        const auto index=instances.size();
        EquipmentInstance instance;instance.sequence=saved.sequence;instance.definition=saved.definition;
        instance.snapshot=definition->second;instance.snapshot.type=saved.type;instance.snapshot.skill=saved.skill;
        instance.snapshot.stats=saved.stats;instance.snapshot.fields=saved.fields;
        instances.push_back(std::move(instance));sources.push_back(&definition->second);
        texts.push_back(saved.archive_texts);reserved.push_back(saved.archive_reserved_words);
        slots[saved.type].push_back(Impl::records+static_cast<std::uint32_t>(index)*Impl::stride);
    }
    for(const auto& slot:slots)for(std::size_t i=1;i<slot.size();++i){
        const auto previous=instances[(slot[i-1]-Impl::records)/Impl::stride].sequence;
        const auto current=instances[(slot[i]-Impl::records)/Impl::stride].sequence;
        if(std::bit_cast<std::int32_t>(previous)>=std::bit_cast<std::int32_t>(current))
            throw std::invalid_argument("equipment sequences are not in original slot order");
    }
    for(const auto id:state.seen)if(!impl_->catalog.definitions.contains(id) || !acquired.insert(id).second)
        throw std::invalid_argument("equipment save has unknown or duplicate discovered ID");
    for(const auto& instance:instances)if(!acquired.contains(instance.definition))
        throw std::invalid_argument("equipment instance is absent from discovered IDs");
    if(state.recent.size()>6u)throw std::invalid_argument("equipment recent list exceeds original capacity");
    std::set<std::uint32_t> recent;
    for(const auto sequence:state.recent)if(!sequences.contains(sequence) || !recent.insert(sequence).second)
        throw std::invalid_argument("equipment recent list references an unknown instance");
    std::map<std::uint32_t,std::vector<std::uint32_t>> blocks;
    std::uint32_t next_block=Impl::blocks_begin;
    if(!state.recent.empty()){blocks.emplace(next_block,state.recent);next_block+=Impl::stride;}
    std::array<std::uint32_t,34> image{};image[0]=pal4::CollectionSlotGroup::kBaseVtable;image[1]=state.next_sequence;
    for(std::size_t i=0;i<slots.size();++i){
        const auto begin=Impl::slot_data+static_cast<std::uint32_t>(i)*0x100000u;
        const auto end=begin+static_cast<std::uint32_t>(slots[i].size())*4u;
        image[3+i*4]=begin;image[4+i*4]=end;image[5+i*4]=end;
    }
    if(!state.recent.empty()){
        image[31]=next_block-Impl::stride;image[32]=image[31]+static_cast<std::uint32_t>(state.recent.size())*4u;image[33]=image[32];
    }
    impl_->instances=std::move(instances);impl_->sources=std::move(sources);impl_->archive_texts=std::move(texts);
    impl_->archive_reserved_words=std::move(reserved);impl_->slots=std::move(slots);impl_->acquired=std::move(acquired);
    impl_->blocks=std::move(blocks);impl_->next_block=next_block;impl_->image=image;
}
}
