#include "core/inventory/inventory_save.h"

#include "core/inventory/branch_inventory.h"
#include "core/resources/database_rules.h"
#include "core/resources/binary_xml_config.h"
#include "core/base/collection_slot_group_codec.h"
#include "core/session/game_data_equipment_attribute_codec.h"
#include "core/session/game_data_race_stats.h"
#include "core/inventory/inventory_archive.h"
#include "core/inventory/inventory_condition_record.h"
#include "core/inventory/inventory_item_archive.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kObject=0x10000u,kStream=1u,kBlockBase=0x10000000u;
constexpr std::array<std::string_view,13> kTextFields{
    "EA_NAME","EA_DESCRIPTION","EA_LING_INFO","EA_EF1","EA_MODEL",
    "EA_TEXTURE","EA_EF2","EA_LING_NAME","EA_LHAND","EA_RHAND",
    "EA_EF3","",""};
constexpr std::array<std::string_view,8> kSerializedWordFields{
    "ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT",
    "ePT_ZIYING_LV_LMT","EA_PRICE","EA_LING_CAPACITY","EA_SKILL_ID",
    "EA_FORGE_POTENTIAL"};
constexpr std::array<std::string_view,8> kCoreFields{
    "CA_MAX_HP","CA_ADDITIONAL_RAGE","CA_MAX_MP","CA_PHYSICAL",
    "CA_TOUGHNESS","CA_SPEED","CA_LUCKY","CA_WILL"};
constexpr std::array<std::string_view,4> kRateFields{
    "CA_ADDITIONAL_CRITICAL","CA_FEND_OFF","CA_ADDITIONAL_HITTING","CA_PAY_FOR_SPARE"};
constexpr std::array<std::string_view,6> kChannels{
    "PHYSICAL","WATER","FIRE","THUNDER","AIR","EARTH"};
constexpr std::array<std::string_view,5> kElements{
    "EFE_WATER","EFE_FIRE","EFE_THUNDER","EFE_AIR","EFE_EARTH"};

void Require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
std::uint32_t Word(std::int32_t value){return std::bit_cast<std::uint32_t>(value);}
std::uint32_t StatWord(const PlayerStats& stats,std::size_t index){
    if(index==0)return 7u;
    if(index<=8)return stats.core[index-1];
    if(index<=12)return std::bit_cast<std::uint32_t>(stats.rates[index-9]);
    if(index<=18)return stats.attack[index-13];
    if(index<=24)return std::bit_cast<std::uint32_t>(stats.react[index-19]);
    if(index<=30)return std::bit_cast<std::uint32_t>(stats.extract[index-25]);
    if(index<=35)return stats.elements[index-31];
    throw std::out_of_range("equipment statistic word");
}
PlayerStats StatsFromWords(const std::array<std::uint32_t,36>& words){
    PlayerStats stats;std::copy_n(words.begin()+1,8,stats.core.begin());
    for(std::size_t i=0;i<4;++i)stats.rates[i]=std::bit_cast<float>(words[9+i]);
    for(std::size_t i=0;i<6;++i){stats.attack[i]=words[13+i];stats.react[i]=std::bit_cast<float>(words[19+i]);stats.extract[i]=std::bit_cast<float>(words[25+i]);}
    std::copy_n(words.begin()+31,5,stats.elements.begin());return stats;
}
const RoleField& Field(const EquipmentInventorySaveEntry& entry,std::string_view name){
    const auto found=std::find_if(entry.fields.begin(),entry.fields.end(),[&](const auto& f){return f.name==name;});
    if(found==entry.fields.end())throw std::runtime_error("equipment save schema lacks field");return *found;
}
std::uint32_t Number(const EquipmentInventorySaveEntry& entry,std::string_view name){
    const auto& field=Field(entry,name);if(field.type!=1u || !std::holds_alternative<std::uint32_t>(field.value))throw std::runtime_error("equipment save integer field type");return std::get<std::uint32_t>(field.value);
}
void SetValue(EquipmentInventorySaveEntry& entry,std::string_view name,RoleValue value,std::uint32_t type){
    auto found=std::find_if(entry.fields.begin(),entry.fields.end(),[&](const auto& f){return f.name==name;});
    if(found==entry.fields.end() || found->type!=type)throw std::runtime_error("equipment save field cannot accept original value");
    found->value=std::move(value);
}
class Memory final {
public:
    std::uint32_t Allocate(std::uint32_t bytes){
        if(!bytes) return 0;
        if(bytes>0xffff0000u-3u)throw std::bad_alloc();
        const auto aligned=(bytes+3u)&~3u;
        if(next_>0xffff0000u-aligned)throw std::bad_alloc();
        const auto address=next_;next_+=aligned+16u;blocks_.emplace(address,std::vector<std::byte>(aligned));return address;
    }
    void Free(std::uint32_t address){if(address)if(blocks_.erase(address)!=1)throw std::logic_error("save virtual free mismatch");}
    void Read(std::uint32_t address,std::span<std::byte> out)const{
        auto [buffer,offset]=Resolve(address,out.size());std::copy_n(buffer.begin()+static_cast<std::ptrdiff_t>(offset),out.size(),out.begin());
    }
    void Write(std::uint32_t address,std::span<const std::byte> bytes){
        auto [buffer,offset]=Resolve(address,bytes.size());std::copy(bytes.begin(),bytes.end(),buffer.begin()+static_cast<std::ptrdiff_t>(offset));
    }
    std::uint32_t ReadWord(std::uint32_t address)const{std::uint32_t value{};Read(address,std::as_writable_bytes(std::span(&value,1u)));return value;}
    void WriteWord(std::uint32_t address,std::uint32_t value){Write(address,std::as_bytes(std::span(&value,1u)));}
    void ResetRoot(){std::fill(root_.begin(),root_.end(),std::byte{});}
private:
    using Buffer=std::vector<std::byte>;
    std::pair<const Buffer&,std::size_t> Resolve(std::uint32_t address,std::size_t bytes)const{
        if(address>=kObject && std::uint64_t(address)+bytes<=std::uint64_t(kObject)+root_.size())return {root_,address-kObject};
        auto found=blocks_.upper_bound(address);if(found==blocks_.begin())throw std::out_of_range("save virtual read address");--found;
        const auto offset=static_cast<std::size_t>(address-found->first);if(offset+bytes>found->second.size())throw std::out_of_range("save virtual read bounds");return {found->second,offset};
    }
    std::pair<Buffer&,std::size_t> Resolve(std::uint32_t address,std::size_t bytes){
        if(address>=kObject && std::uint64_t(address)+bytes<=std::uint64_t(kObject)+root_.size())return {root_,address-kObject};
        auto found=blocks_.upper_bound(address);if(found==blocks_.begin())throw std::out_of_range("save virtual write address");--found;
        const auto offset=static_cast<std::size_t>(address-found->first);if(offset+bytes>found->second.size())throw std::out_of_range("save virtual write bounds");return {found->second,offset};
    }
    Buffer root_=Buffer(0x138u);
    std::map<std::uint32_t,Buffer> blocks_;
    std::uint32_t next_=kBlockBase;
};

class Runtime;
class SlotStreamAdapter final : public IInventorySlotStreamRuntime {
public:
    explicit SlotStreamAdapter(Runtime& owner):owner_(owner){}
    std::uint32_t ReadWord(std::uint32_t address)override;
    void WriteWord(std::uint32_t address,std::uint32_t value)override;
    std::uint32_t AllocateMemory(std::uint32_t bytes)override;
    void FreeMemory(std::uint32_t address)override;
    void WriteStreamWord(std::uint32_t stream,std::uint32_t value)override;
    std::uint32_t ReadStreamWord(std::uint32_t stream)override;
private:Runtime& owner_;
};
class GroupRuntimeAdapter final : public ICollectionSlotGroupCodecRuntime {
public:
    explicit GroupRuntimeAdapter(Runtime& owner):owner_(owner){}
    std::uint32_t ReadWord(std::uint32_t address)override;
    void WriteWord(std::uint32_t address,std::uint32_t value)override;
    void ReleaseForWrite(std::uint32_t object,std::uint32_t stream)override;
    void WriteSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* flag)override;
    void ReleaseSerializationFlag(std::uint32_t slot)override;
    IInventoryConditionStreamRuntime& RecordRuntime()override;
    void WriteStreamWord(std::uint32_t stream,std::uint32_t value)override;
    void WriteStreamSpan(std::uint32_t stream,std::uint32_t address,std::uint32_t bytes)override;
    std::uint32_t CreateEmptyTemporaryTree()override;
    void DestroyTemporaryTree(std::uint32_t tree)override;
    void ReleaseForRead(std::uint32_t object,std::uint32_t stream)override;
    bool ReadSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* expected)override;
    void MarkSerializationError(std::uint32_t slot)override;
    void DestroyRecord(std::uint32_t record)override;
    void ConstructRecord(std::uint32_t record)override;
    void AppendRecord(std::uint32_t slot,std::uint32_t record)override;
    std::uint32_t ReadStreamWord(std::uint32_t stream)override;
    void ReadStreamSpan(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes)override;
    std::uint32_t AllocateMemory(std::uint32_t bytes)override;
    void FreeMemory(std::uint32_t address)override;
private:Runtime& owner_;
};

class Runtime final : public IInventoryArchiveRuntime,
                      public IInventoryItemArchiveRuntime,
                      public IInventoryConditionStreamRuntime,
                      public IGameDataEquipmentAttributeCodecRuntime {
public:
    Runtime(NativeGameSaveArchiveBuffer& output,const InventorySaveState& items,
            const EquipmentInventorySaveState& equipment,const EquipmentInventory& stock)
        :output_(&output),stock_(stock),array_runtime_(*this),group_runtime_(*this){temporary_=memory_.Allocate(12u);Initialize(items,equipment);}
    Runtime(NativeGameSaveArchiveReader& input,const Inventory& inventory,const EquipmentInventory& stock)
        :input_(&input),inventory_(&inventory),stock_(stock),array_runtime_(*this),group_runtime_(*this){memory_.ResetRoot();temporary_=memory_.Allocate(12u);}

    std::uint32_t ReadWord(std::uint32_t address)override{return memory_.ReadWord(address);}
    void WriteWord(std::uint32_t address,std::uint32_t value)override{memory_.WriteWord(address,value);}
    std::uint32_t AllocateMemory(std::uint32_t bytes)override{return memory_.Allocate(bytes);}
    void FreeMemory(std::uint32_t address)override{memory_.Free(address);}
    std::uint32_t ResetBase(std::uint32_t object)override{CheckObject(object);memory_.WriteWord(object+4u,1u);return 0;}
    void ResetSlots(std::uint32_t slots)override;
    void ResetArray(std::uint32_t array)override;
    std::uint32_t CreateFlag(const char* initial_text)override{if(flag_open_)throw std::logic_error("nested inventory flag");flag_open_=true;flag_text_=initial_text?initial_text:"";return 1u;}
    void ReleaseFlag(std::uint32_t flag)override{Require(flag==1u && flag_open_,"inventory flag release");flag_open_=false;}
    void WriteFlag(std::uint32_t stream,std::uint32_t flag)override;
    bool ReadFlag(std::uint32_t stream,std::uint32_t flag,const char* expected)override;
    void MarkFlagError(std::uint32_t)override{throw std::runtime_error("inventory serialization marker mismatch");}
    std::uint32_t CreateDocument(const char* type)override;
    void DestroyDocument(std::uint32_t document)override;
    std::uint32_t FindAttribute(std::uint32_t document,const char* name)override;
    void SetAttributeFromField(std::uint32_t attribute,std::uint32_t field)override;
    void AddAttributeFromField(std::uint32_t document,const char* name,std::uint32_t field)override;
    std::uint32_t ReadAttributeInt(std::uint32_t attribute)override;
    void WriteDocument(std::uint32_t document,std::uint32_t stream)override;
    bool ReadDocument(std::uint32_t document,std::uint32_t stream)override;
    IInventorySlotStreamRuntime& ArrayRuntime()override;
    void SerializeSlots(std::uint32_t slots,std::uint32_t stream)override;
    std::uint8_t SerializeBase(std::uint32_t object,std::uint32_t stream)override;
    void DeserializeSlots(std::uint32_t slots,std::uint32_t stream)override;
    std::uint8_t DeserializeBase(std::uint32_t object,std::uint32_t stream)override;

    std::uint32_t WriteStreamWord(std::uint32_t stream,std::uint32_t value)override;
    std::uint32_t ReadStreamWord(std::uint32_t stream)override;
    void WriteStreamWords(std::uint32_t stream,std::uint32_t begin,std::uint32_t count)override;
    void ReadStreamWords(std::uint32_t stream,std::uint32_t begin,std::uint32_t count)override;
    std::uint32_t TemporaryRecordAddress()override{return temporary_;}
    std::uint32_t FindGameData(std::uint32_t id)override;
    void BeforeSerialize(std::uint32_t object,std::uint32_t stream)override;
    void BeforeDeserialize(std::uint32_t object,std::uint32_t stream)override;
    void WriteSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* flag);
    void ReleaseForWrite(std::uint32_t object,std::uint32_t stream);
    void WriteStreamSpan(std::uint32_t stream,std::uint32_t address,std::uint32_t bytes);
    void ReadStreamSpan(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes);
    void ReleaseForRead(std::uint32_t object,std::uint32_t stream);
    bool ReadSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* expected);
    void MarkSerializationError(std::uint32_t slot);
    void DestroyRecord(std::uint32_t record);
    void ConstructRecord(std::uint32_t record);
    void AppendRecord(std::uint32_t slot,std::uint32_t record);
    std::int32_t SerializeRecord(std::uint32_t record,std::uint32_t stream)override;
    std::int32_t DeserializeRecord(std::uint32_t record,std::uint32_t stream)override;
    std::uint32_t ReadRaw(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes)override;
    std::uint32_t WriteRaw(std::uint32_t stream,std::uint32_t source,std::uint32_t bytes)override;
    void ReadText(std::uint32_t stream,std::uint32_t destination)override;
    void WriteText(std::uint32_t stream,std::uint32_t source)override;
    void ReadStreamWord(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes)override;
    void WriteStreamWord(std::uint32_t stream,std::uint32_t source,std::uint32_t bytes)override;

    std::pair<InventorySaveState,EquipmentInventorySaveState> DecodedState();
private:
    void Initialize(const InventorySaveState&,const EquipmentInventorySaveState&);
    void CheckStream(std::uint32_t stream)const{Require(stream==kStream,"inventory archive stream handle");}
    void CheckObject(std::uint32_t object)const{Require(object==kObject,"inventory owner handle");}
    void SetArray(std::uint32_t array,std::span<const std::uint32_t> values);
    std::vector<std::uint32_t> GetArray(std::uint32_t array)const;
    std::uint32_t MakeEquipmentRecord(const EquipmentInventorySaveEntry& entry);
    EquipmentInventorySaveEntry ReadEquipmentRecord(std::uint32_t record);
    std::vector<std::byte> Bytes(std::uint32_t address,std::uint32_t count)const;
    void WriteBytes(std::uint32_t address,std::span<const std::byte> bytes){memory_.Write(address,bytes);}
    std::uint32_t NewText(std::string_view value);
    void SetDescriptor(std::uint32_t descriptor,std::string_view value);
    std::string ReadDescriptor(std::uint32_t descriptor)const;

    Memory memory_;NativeGameSaveArchiveBuffer* output_{};NativeGameSaveArchiveReader* input_{};const Inventory* inventory_{};
    const EquipmentInventory& stock_;
    SlotStreamAdapter array_runtime_;GroupRuntimeAdapter group_runtime_;
    std::string flag_text_;bool flag_open_{},document_open_{};BinaryXmlNode document_;
    std::uint32_t temporary_{};std::map<std::uint32_t,std::uint32_t> property_ids_;
    std::uint32_t category_index_{},category_remaining_{};bool category_phase_{};
    std::uint32_t group_slot_flags_{},group_remaining_{},group_recent_count_{};
    bool group_phase_{},group_expect_count_{},group_recent_count_read_{},group_recent_read_{};
    std::uint32_t item_slot_{},item_words_remaining_{},item_recent_count_{};
    bool item_phase_{},item_expect_next_{},item_expect_slot_count_{},item_expect_featured_{},item_recent_count_read_{},item_recent_read_{};
};

std::uint32_t SlotStreamAdapter::ReadWord(std::uint32_t address){return owner_.ReadWord(address);}
void SlotStreamAdapter::WriteWord(std::uint32_t address,std::uint32_t value){owner_.WriteWord(address,value);}
std::uint32_t SlotStreamAdapter::AllocateMemory(std::uint32_t bytes){return owner_.AllocateMemory(bytes);}
void SlotStreamAdapter::FreeMemory(std::uint32_t address){owner_.FreeMemory(address);}
void SlotStreamAdapter::WriteStreamWord(std::uint32_t stream,std::uint32_t value){(void)owner_.WriteStreamWord(stream,value);}
std::uint32_t SlotStreamAdapter::ReadStreamWord(std::uint32_t stream){return owner_.ReadStreamWord(stream);}

std::uint32_t GroupRuntimeAdapter::ReadWord(std::uint32_t address){return owner_.ReadWord(address);}
void GroupRuntimeAdapter::WriteWord(std::uint32_t address,std::uint32_t value){owner_.WriteWord(address,value);}
void GroupRuntimeAdapter::ReleaseForWrite(std::uint32_t object,std::uint32_t stream){owner_.ReleaseForWrite(object,stream);}
void GroupRuntimeAdapter::WriteSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* flag){owner_.WriteSerializationFlag(slot,stream,flag);}
void GroupRuntimeAdapter::ReleaseSerializationFlag(std::uint32_t){}
IInventoryConditionStreamRuntime& GroupRuntimeAdapter::RecordRuntime(){return owner_;}
void GroupRuntimeAdapter::WriteStreamWord(std::uint32_t stream,std::uint32_t value){(void)owner_.WriteStreamWord(stream,value);}
void GroupRuntimeAdapter::WriteStreamSpan(std::uint32_t stream,std::uint32_t address,std::uint32_t bytes){owner_.WriteStreamSpan(stream,address,bytes);}
std::uint32_t GroupRuntimeAdapter::CreateEmptyTemporaryTree(){return 1u;}
void GroupRuntimeAdapter::DestroyTemporaryTree(std::uint32_t tree){Require(tree==1u,"inventory temporary tree");}
void GroupRuntimeAdapter::ReleaseForRead(std::uint32_t object,std::uint32_t stream){owner_.ReleaseForRead(object,stream);}
bool GroupRuntimeAdapter::ReadSerializationFlag(std::uint32_t slot,std::uint32_t stream,const char* expected){return owner_.ReadSerializationFlag(slot,stream,expected);}
void GroupRuntimeAdapter::MarkSerializationError(std::uint32_t slot){owner_.MarkSerializationError(slot);}
void GroupRuntimeAdapter::DestroyRecord(std::uint32_t record){owner_.DestroyRecord(record);}
void GroupRuntimeAdapter::ConstructRecord(std::uint32_t record){owner_.ConstructRecord(record);}
void GroupRuntimeAdapter::AppendRecord(std::uint32_t slot,std::uint32_t record){owner_.AppendRecord(slot,record);}
std::uint32_t GroupRuntimeAdapter::ReadStreamWord(std::uint32_t stream){return owner_.ReadStreamWord(stream);}
void GroupRuntimeAdapter::ReadStreamSpan(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes){owner_.ReadStreamSpan(stream,destination,bytes);}
std::uint32_t GroupRuntimeAdapter::AllocateMemory(std::uint32_t bytes){return owner_.AllocateMemory(bytes);}
void GroupRuntimeAdapter::FreeMemory(std::uint32_t address){owner_.FreeMemory(address);}

void Runtime::SetArray(std::uint32_t array,std::span<const std::uint32_t> values){
    const auto bytes=static_cast<std::uint32_t>(values.size()*sizeof(std::uint32_t));
    const auto begin=memory_.Allocate(bytes);
    for(std::size_t i=0;i<values.size();++i)memory_.WriteWord(begin+static_cast<std::uint32_t>(i*4u),values[i]);
    memory_.WriteWord(array+4u,begin);memory_.WriteWord(array+8u,begin+bytes);memory_.WriteWord(array+12u,begin+bytes);
}
std::vector<std::uint32_t> Runtime::GetArray(std::uint32_t array)const{
    const auto begin=memory_.ReadWord(array+4u),end=memory_.ReadWord(array+8u);
    if(end<begin || (end-begin)%4u || (end-begin)/4u>1000000u)throw std::runtime_error("invalid original inventory vector range");
    std::vector<std::uint32_t> result;result.reserve((end-begin)/4u);
    for(auto cursor=begin;cursor<end;cursor+=4u)result.push_back(memory_.ReadWord(cursor));return result;
}
std::uint32_t Runtime::NewText(std::string_view value){
    const auto bytes=static_cast<std::uint32_t>(value.size());const auto address=memory_.Allocate(bytes);
    if(bytes)memory_.Write(address,std::as_bytes(std::span(value.data(),value.size())));return address;
}
void Runtime::SetDescriptor(std::uint32_t descriptor,std::string_view value){
    const auto data=NewText(value);memory_.WriteWord(descriptor+4u,data);
    memory_.WriteWord(descriptor+8u,static_cast<std::uint32_t>(value.size()));
    memory_.WriteWord(descriptor+12u,static_cast<std::uint32_t>(value.size()));
}
std::string Runtime::ReadDescriptor(std::uint32_t descriptor)const{
    const auto data=memory_.ReadWord(descriptor+4u),length=memory_.ReadWord(descriptor+8u),capacity=memory_.ReadWord(descriptor+12u);
    if(length>capacity || length>65536u || (length && !data))throw std::runtime_error("invalid equipment text descriptor");
    std::string value(length,'\0');if(length)memory_.Read(data,std::as_writable_bytes(std::span(value.data(),value.size())));
    if(value.find('\0')!=value.npos)throw std::runtime_error("equipment text contains NUL");return value;
}
std::vector<std::byte> Runtime::Bytes(std::uint32_t address,std::uint32_t count)const{
    std::vector<std::byte> result(count);if(count)memory_.Read(address,result);return result;
}

std::uint32_t Runtime::MakeEquipmentRecord(const EquipmentInventorySaveEntry& entry){
    const auto record=memory_.Allocate(0x194u);
    for(std::size_t i=0;i<GameDataRaceStats::kWordCount;++i)memory_.WriteWord(record+static_cast<std::uint32_t>(i*4u),StatWord(entry.stats,i));
    memory_.WriteWord(record+0x90u,entry.definition);memory_.WriteWord(record+0x94u,entry.type);
    for(std::size_t i=0;i<kTextFields.size();++i)SetDescriptor(record+0x98u+static_cast<std::uint32_t>(i*16u),entry.archive_texts[i]);
    for(std::size_t i=0;i<kSerializedWordFields.size();++i)memory_.WriteWord(record+0x168u+static_cast<std::uint32_t>(i*4u),Number(entry,kSerializedWordFields[i]));
    memory_.WriteWord(record+0x188u,entry.archive_reserved_words[0]);memory_.WriteWord(record+0x18cu,entry.archive_reserved_words[1]);
    memory_.WriteWord(record+0x190u,entry.sequence);return record;
}

void Runtime::Initialize(const InventorySaveState& items,const EquipmentInventorySaveState& equipment){
    if(!items.game_data_categories_initialized)throw std::logic_error("Inventory GameDB categories are not captured");
    const auto object=kObject;memory_.WriteWord(object+4u,items.next_sequence);memory_.WriteWord(object+0x134u,Word(items.money));
    for(std::uint32_t slot=0;slot<5u;++slot){
        std::vector<InventoryRecord> records;for(const auto& record:items.records)if(record.category==slot)records.push_back(record);
        std::sort(records.begin(),records.end(),[](const auto& a,const auto& b){return std::bit_cast<std::int32_t>(a.sequence)<std::bit_cast<std::int32_t>(b.sequence);});
        const auto bytes=static_cast<std::uint32_t>(records.size()*12u);const auto begin=memory_.Allocate(bytes);
        for(std::size_t i=0;i<records.size();++i){
            const auto definition=memory_.Allocate(4u);memory_.WriteWord(definition,records[i].id);property_ids_[records[i].id]=definition;
            const auto target=begin+static_cast<std::uint32_t>(i*12u);memory_.WriteWord(target,definition);
            memory_.WriteWord(target+4u,records[i].sequence);memory_.WriteWord(target+8u,records[i].count);
        }
        const auto header=object+8u+slot*16u;memory_.WriteWord(header+4u,begin);memory_.WriteWord(header+8u,begin+bytes);memory_.WriteWord(header+12u,begin+bytes);
        memory_.WriteWord(object+88u+slot*4u,items.featured[slot]);
    }
    SetArray(object+108u,items.recent);
    for(std::uint32_t category=0;category<3u;++category)SetArray(object+0x104u+category*16u,items.game_data_categories[category]);

    const auto group=object+0x7cu;memory_.WriteWord(group+4u,equipment.next_sequence);
    std::array<std::vector<std::uint32_t>,7> slots;
    for(const auto& instance:equipment.instances){
        if(instance.type>=slots.size())throw std::runtime_error("equipment type exceeds original slots");
        slots[instance.type].push_back(MakeEquipmentRecord(instance));
    }
    for(std::uint32_t slot=0;slot<slots.size();++slot)SetArray(group+8u+slot*16u,slots[slot]);
    SetArray(group+0x78u,equipment.recent);
}

void Runtime::ResetSlots(std::uint32_t slots){
    CheckObject(slots-0x7cu);const auto group=slots;
    memory_.WriteWord(group+4u,1u);
    for(std::uint32_t i=0;i<7u;++i){const auto slot=group+8u+i*16u;memory_.WriteWord(slot+4u,0u);memory_.WriteWord(slot+8u,0u);memory_.WriteWord(slot+12u,0u);}
    memory_.WriteWord(group+0x7cu,0u);memory_.WriteWord(group+0x80u,0u);memory_.WriteWord(group+0x84u,0u);
}
void Runtime::ResetArray(std::uint32_t array){
    CheckObject(array-0x104u);for(std::uint32_t i=0;i<3u;++i){const auto slot=array+i*16u;memory_.WriteWord(slot+4u,0u);memory_.WriteWord(slot+8u,0u);memory_.WriteWord(slot+12u,0u);}
}

void Runtime::WriteFlag(std::uint32_t stream,std::uint32_t flag){
    CheckStream(stream);Require(flag==1u && flag_open_ && output_,"inventory save flag binding");
    if(!output_->WriteMarker(flag_text_))throw std::runtime_error("inventory save marker write failed");
}
bool Runtime::ReadFlag(std::uint32_t stream,std::uint32_t flag,const char* expected){
    CheckStream(stream);Require(flag==1u && flag_open_ && input_,"inventory load flag binding");
    const auto marker=input_->ReadMarker();return marker && *marker==expected;
}
std::uint32_t Runtime::CreateDocument(const char* type){
    if(document_open_)throw std::logic_error("nested inventory XML document");document_={};document_.name=type?type:"";document_open_=true;return 1u;
}
void Runtime::DestroyDocument(std::uint32_t document){Require(document==1u && document_open_,"inventory XML document release");document_open_=false;document_={};}
std::uint32_t Runtime::FindAttribute(std::uint32_t document,const char* name){
    Require(document==1u && document_open_,"inventory XML document binding");
    for(std::size_t i=0;i<document_.attributes.size();++i)if(document_.attributes[i].name==name)return static_cast<std::uint32_t>(i+1u);return 0u;
}
void Runtime::SetAttributeFromField(std::uint32_t attribute,std::uint32_t field){
    Require(document_open_ && attribute && attribute<=document_.attributes.size(),"inventory XML money attribute");
    document_.attributes[attribute-1u].type=1u;document_.attributes[attribute-1u].value=std::bit_cast<std::int32_t>(memory_.ReadWord(field));
}
void Runtime::AddAttributeFromField(std::uint32_t document,const char* name,std::uint32_t field){
    Require(document==1u && document_open_,"inventory XML document binding");
    document_.attributes.push_back({name?name:"",1u,std::bit_cast<std::int32_t>(memory_.ReadWord(field))});
}
std::uint32_t Runtime::ReadAttributeInt(std::uint32_t attribute){
    Require(document_open_ && attribute && attribute<=document_.attributes.size(),"inventory XML money attribute");
    const auto& value=document_.attributes[attribute-1u];if(value.type!=1u || !std::holds_alternative<std::int32_t>(value.value))throw std::runtime_error("inventory money XML is not an integer");
    return std::bit_cast<std::uint32_t>(std::get<std::int32_t>(value.value));
}
void Runtime::WriteDocument(std::uint32_t document,std::uint32_t stream){
    Require(document==1u && document_open_ && stream==kStream && output_,"inventory XML write binding");
    if(!output_->WriteConfig(document_))throw std::runtime_error("inventory XML write failed");
}
bool Runtime::ReadDocument(std::uint32_t document,std::uint32_t stream){
    Require(document==1u && document_open_ && stream==kStream && input_,"inventory XML read binding");
    BinaryXmlConfig parsed;if(!input_->ReadConfig(parsed) || parsed.MajorVersion()!=1u || parsed.MinorVersion()!=1u || parsed.Root().name!=document_.name)return false;
    document_=parsed.Root();return true;
}
void Runtime::SerializeSlots(std::uint32_t slots,std::uint32_t stream){
    CheckStream(stream);CheckObject(slots-0x7cu);(void)CollectionSlotGroupCodec::Serialize(slots,stream,group_runtime_);
}
std::uint8_t Runtime::SerializeBase(std::uint32_t object,std::uint32_t stream){
    CheckStream(stream);CheckObject(object);return InventoryItemArchive::Serialize(object,stream,*this);
}
void Runtime::DeserializeSlots(std::uint32_t slots,std::uint32_t stream){
    CheckStream(stream);CheckObject(slots-0x7cu);group_phase_=true;group_slot_flags_=group_remaining_=group_recent_count_=0;group_expect_count_=group_recent_count_read_=group_recent_read_=false;
    (void)CollectionSlotGroupCodec::Deserialize(slots,stream,group_runtime_);
    if(group_slot_flags_!=7u || !group_recent_read_)throw std::runtime_error("incomplete equipment section");group_phase_=false;
}
std::uint8_t Runtime::DeserializeBase(std::uint32_t object,std::uint32_t stream){
    CheckStream(stream);CheckObject(object);item_phase_=true;item_expect_next_=true;item_expect_slot_count_=false;
    item_slot_=item_words_remaining_=item_recent_count_=0;item_expect_featured_=false;item_recent_count_read_=item_recent_read_=false;
    const auto result=InventoryItemArchive::Deserialize(object,stream,*this);
    if(item_slot_!=5u || !item_recent_read_)throw std::runtime_error("incomplete ordinary inventory section");item_phase_=false;return result;
}

IInventorySlotStreamRuntime& Runtime::ArrayRuntime(){category_phase_=true;category_index_=category_remaining_=0;return array_runtime_;}
std::uint32_t Runtime::WriteStreamWord(std::uint32_t stream,std::uint32_t value){
    CheckStream(stream);Require(output_!=nullptr,"inventory output is not bound");
    const std::array bytes{static_cast<std::byte>(value&0xffu),static_cast<std::byte>((value>>8)&0xffu),static_cast<std::byte>((value>>16)&0xffu),static_cast<std::byte>((value>>24)&0xffu)};
    if(!output_->WriteBytes(bytes))throw std::runtime_error("inventory archive word write failed");return 1u;
}
std::uint32_t Runtime::ReadStreamWord(std::uint32_t stream){
    CheckStream(stream);Require(input_!=nullptr,"inventory input is not bound");
    std::array<std::byte,4> bytes{};if(!input_->ReadBytes(bytes))throw std::runtime_error("truncated inventory archive word");
    const auto value=std::to_integer<std::uint32_t>(bytes[0]) |
        (std::to_integer<std::uint32_t>(bytes[1])<<8) |
        (std::to_integer<std::uint32_t>(bytes[2])<<16) |
        (std::to_integer<std::uint32_t>(bytes[3])<<24);
    if(category_phase_){
        if(category_index_>=3u)throw std::runtime_error("inventory category decoder overflow");
        if(category_remaining_==0u){
            if(std::bit_cast<std::int32_t>(value)<0 || value>1000000u)throw std::runtime_error("invalid inventory GameDB category count");
            category_remaining_=value;if(!category_remaining_ && ++category_index_==3u)category_phase_=false;
        }else if(--category_remaining_==0u && ++category_index_==3u)category_phase_=false;
        return value;
    }
    if(group_phase_){
        if(group_expect_count_){
            if(std::bit_cast<std::int32_t>(value)<0 || value>100000u)throw std::runtime_error("invalid equipment slot count");
            group_remaining_=value;group_expect_count_=false;return value;
        }
        if(group_slot_flags_<7u){throw std::runtime_error("equipment record count did not match payload");}
        if(!group_recent_count_read_){
            if(value>6u)throw std::runtime_error("equipment recent count exceeds original bound");
            group_recent_count_=value;group_recent_count_read_=true;return value;
        }
        if(!group_recent_read_)throw std::runtime_error("equipment recent payload missing");
        if(value!=0u)throw std::runtime_error("unbound equipment tree data in save");group_phase_=false;return value;
    }
    if(item_phase_){
        if(item_expect_next_){item_expect_next_=false;item_expect_slot_count_=true;return value;}
        if(item_expect_slot_count_){
            if(item_slot_>=5u || std::bit_cast<std::int32_t>(value)<0 || value>1000000u)throw std::runtime_error("invalid item slot count");
            item_words_remaining_=value*3u;item_expect_slot_count_=false;
            if(!item_words_remaining_)item_expect_featured_=true;
            return value;
        }
        if(item_words_remaining_){
            if(--item_words_remaining_==0u)item_expect_featured_=true;
            return value;
        }
        if(item_expect_featured_){
            item_expect_featured_=false;
            if(++item_slot_<5u)item_expect_slot_count_=true;
            return value;
        }
        if(!item_recent_count_read_){
            if(std::bit_cast<std::int32_t>(value)<0 || value>1000000u)throw std::runtime_error("invalid item recent count");
            item_recent_count_=value;item_recent_count_read_=true;return value;
        }
        if(!item_recent_read_)throw std::runtime_error("item recent payload missing");
        if(value!=0u)throw std::runtime_error("unbound item tree data in save");item_phase_=false;return value;
    }
    return value;
}
void Runtime::WriteStreamWords(std::uint32_t stream,std::uint32_t begin,std::uint32_t count){
    if(count>std::numeric_limits<std::uint32_t>::max()/4u)throw std::length_error("inventory word span overflow");
    WriteStreamSpan(stream,begin,count*4u);
}
void Runtime::ReadStreamWords(std::uint32_t stream,std::uint32_t begin,std::uint32_t count){
    if(count>std::numeric_limits<std::uint32_t>::max()/4u)throw std::length_error("inventory word span overflow");
    ReadStreamSpan(stream,begin,count*4u);
    if(item_phase_ && item_recent_count_read_ && !item_recent_read_)item_recent_read_=true;
}
void Runtime::BeforeSerialize(std::uint32_t object,std::uint32_t stream){CheckObject(object);WriteStreamWord(stream,memory_.ReadWord(object+4u));}
void Runtime::BeforeDeserialize(std::uint32_t object,std::uint32_t stream){CheckObject(object);memory_.WriteWord(object+4u,ReadStreamWord(stream));}
void Runtime::WriteSerializationFlag(std::uint32_t,std::uint32_t stream,const char* flag){
    CheckStream(stream);Require(output_!=nullptr,"inventory output is not bound");if(!output_->WriteMarker(flag?flag:""))throw std::runtime_error("equipment slot flag write failed");
}
void Runtime::ReleaseForRead(std::uint32_t object,std::uint32_t stream){
    Require(object==kObject+0x7cu,"equipment group owner");ReadStreamWord(stream,object+4u,4u);
}
void Runtime::ReleaseForWrite(std::uint32_t object,std::uint32_t stream){
    Require(object==kObject+0x7cu,"equipment group owner");WriteStreamWord(stream,memory_.ReadWord(object+4u));
}
bool Runtime::ReadSerializationFlag(std::uint32_t,std::uint32_t stream,const char* expected){
    CheckStream(stream);Require(group_phase_ && input_,"equipment section flag scope");
    const auto marker=input_->ReadMarker();const bool matched=marker && expected && *marker==expected;
    if(matched){++group_slot_flags_;group_expect_count_=true;}return matched;
}
void Runtime::MarkSerializationError(std::uint32_t){throw std::runtime_error("equipment slot serialization marker mismatch");}
void Runtime::DestroyRecord(std::uint32_t record){
    for(std::uint32_t index=0;index<13u;++index){const auto data=memory_.ReadWord(record+0x9cu+index*16u);if(data)memory_.Free(data);}
}
void Runtime::ConstructRecord(std::uint32_t record){const std::vector<std::byte> zero(0x194u);memory_.Write(record,zero);}
void Runtime::AppendRecord(std::uint32_t slot,std::uint32_t record){
    if(slot<kObject+0x84u || (slot-(kObject+0x84u))%16u)throw std::runtime_error("equipment slot address");
    const auto index=(slot-(kObject+0x84u))/16u;if(index>=7u || memory_.ReadWord(record+0x94u)!=index)throw std::runtime_error("equipment slot type mismatch");
    auto begin=memory_.ReadWord(slot+4u),end=memory_.ReadWord(slot+8u),capacity=memory_.ReadWord(slot+12u);
    if(!begin || capacity-end<4u){
        const auto used=begin?(end-begin)/4u:0u;const auto next_capacity=used?used*2u:1u;
        const auto replacement=memory_.Allocate(next_capacity*4u);
        for(std::uint32_t i=0;i<used;++i)memory_.WriteWord(replacement+i*4u,memory_.ReadWord(begin+i*4u));
        memory_.Free(begin);begin=replacement;end=replacement+used*4u;capacity=replacement+next_capacity*4u;
        memory_.WriteWord(slot+4u,begin);memory_.WriteWord(slot+12u,capacity);
    }
    memory_.WriteWord(end,record);memory_.WriteWord(slot+8u,end+4u);
}
std::int32_t Runtime::SerializeRecord(std::uint32_t record,std::uint32_t stream){
    CheckStream(stream);return static_cast<std::int32_t>(GameDataEquipmentAttributeCodec::Serialize(record,stream,*this));
}
std::int32_t Runtime::DeserializeRecord(std::uint32_t record,std::uint32_t stream){
    CheckStream(stream);const auto result=static_cast<std::int32_t>(GameDataEquipmentAttributeCodec::Deserialize(record,stream,*this));
    if(group_remaining_==0u)throw std::runtime_error("equipment record count underflow");--group_remaining_;return result;
}
std::uint32_t Runtime::ReadRaw(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes){ReadStreamSpan(stream,destination,bytes);return 1u;}
std::uint32_t Runtime::WriteRaw(std::uint32_t stream,std::uint32_t source,std::uint32_t bytes){WriteStreamSpan(stream,source,bytes);return 1u;}
void Runtime::ReadText(std::uint32_t stream,std::uint32_t destination){
    CheckStream(stream);if(!input_)throw std::logic_error("inventory input is not bound");
    const auto value=input_->ReadMarker();if(!value)throw std::runtime_error("truncated equipment text");SetDescriptor(destination,*value);
}
void Runtime::WriteText(std::uint32_t stream,std::uint32_t source){
    CheckStream(stream);Require(output_!=nullptr,"inventory output is not bound");
    const auto value=ReadDescriptor(source);if(!output_->WriteMarker(value))throw std::runtime_error("equipment text write failed");
}
void Runtime::ReadStreamWord(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes){ReadStreamSpan(stream,destination,bytes);}
void Runtime::WriteStreamWord(std::uint32_t stream,std::uint32_t source,std::uint32_t bytes){WriteStreamSpan(stream,source,bytes);}
void Runtime::WriteStreamSpan(std::uint32_t stream,std::uint32_t address,std::uint32_t bytes){
    CheckStream(stream);Require(output_!=nullptr,"inventory output is not bound");if(!bytes)return;
    const auto source=Bytes(address,bytes);if(!output_->WriteBytes(source))throw std::runtime_error("inventory byte span write failed");
}
void Runtime::ReadStreamSpan(std::uint32_t stream,std::uint32_t destination,std::uint32_t bytes){
    CheckStream(stream);Require(input_!=nullptr,"inventory input is not bound");
    if(!bytes){if(group_phase_ && group_recent_count_read_ && !group_recent_read_)group_recent_read_=true;return;}
    std::vector<std::byte> target(bytes);if(!input_->ReadBytes(target))throw std::runtime_error("truncated inventory byte span");memory_.Write(destination,target);
    if(group_phase_ && group_recent_count_read_ && !group_recent_read_)group_recent_read_=true;
}
std::uint32_t Runtime::FindGameData(std::uint32_t id){
    if(!inventory_ || !inventory_->HasDefinition(id))throw std::runtime_error("save references an unbound Property definition");
    const auto found=property_ids_.find(id);if(found!=property_ids_.end())return found->second;
    const auto token=memory_.Allocate(4u);memory_.WriteWord(token,id);property_ids_.emplace(id,token);return token;
}

EquipmentInventorySaveEntry Runtime::ReadEquipmentRecord(std::uint32_t record){
    const auto id=memory_.ReadWord(record+0x90u),sequence=memory_.ReadWord(record+0x190u);
    auto entry=stock_.SaveDefinition(id);entry.sequence=sequence;entry.type=memory_.ReadWord(record+0x94u);
    std::array<std::uint32_t,36> words{};for(std::size_t i=0;i<words.size();++i)words[i]=memory_.ReadWord(record+static_cast<std::uint32_t>(i*4u));
    entry.stats=StatsFromWords(words);
    for(std::size_t i=0;i<kTextFields.size();++i){
        entry.archive_texts[i]=ReadDescriptor(record+0x98u+static_cast<std::uint32_t>(i*16u));
        if(!kTextFields[i].empty())SetValue(entry,kTextFields[i],entry.archive_texts[i],2u);
    }
    for(std::size_t i=0;i<kSerializedWordFields.size();++i)
        SetValue(entry,kSerializedWordFields[i],memory_.ReadWord(record+0x168u+static_cast<std::uint32_t>(i*4u)),1u);
    entry.archive_reserved_words={memory_.ReadWord(record+0x188u),memory_.ReadWord(record+0x18cu)};
    for(std::size_t i=0;i<kCoreFields.size();++i)SetValue(entry,kCoreFields[i],entry.stats.core[i],1u);
    for(std::size_t i=0;i<kRateFields.size();++i)SetValue(entry,kRateFields[i],entry.stats.rates[i],3u);
    for(std::size_t i=0;i<kChannels.size();++i){
        SetValue(entry,std::string("CA_ATTACK_")+std::string(kChannels[i])+"_ADDITIONAL",entry.stats.attack[i],1u);
        SetValue(entry,std::string("CA_ATTACK_")+std::string(kChannels[i])+"_REACT",entry.stats.react[i],3u);
        SetValue(entry,std::string("CA_ATTACK_")+std::string(kChannels[i])+"_EXTRACT",entry.stats.extract[i],3u);
    }
    for(std::size_t i=0;i<kElements.size();++i)SetValue(entry,kElements[i],entry.stats.elements[i],1u);
    entry.skill=Number(entry,"EA_SKILL_ID");
    return entry;
}

std::pair<InventorySaveState,EquipmentInventorySaveState> Runtime::DecodedState(){
    InventorySaveState items;items.next_sequence=memory_.ReadWord(kObject+4u);
    items.money=std::bit_cast<std::int32_t>(memory_.ReadWord(kObject+0x134u));
    for(std::uint32_t slot=0;slot<5u;++slot){
        items.featured[slot]=memory_.ReadWord(kObject+88u+slot*4u);
        const auto begin=memory_.ReadWord(kObject+8u+slot*16u+4u),end=memory_.ReadWord(kObject+8u+slot*16u+8u);
        if(end<begin || (end-begin)%12u || (end-begin)/12u>1000000u)throw std::runtime_error("invalid decoded ordinary item slot");
        for(auto cursor=begin;cursor<end;cursor+=12u){
            const auto definition=memory_.ReadWord(cursor);if(!definition)throw std::runtime_error("ordinary item has no Property definition");
            const auto id=memory_.ReadWord(definition);items.records.push_back({id,slot,memory_.ReadWord(cursor+4u),memory_.ReadWord(cursor+8u)});
            items.seen.push_back(id);
        }
    }
    ProjectInventoryCategories(items,databaseProjection.categories);
    std::sort(items.records.begin(),items.records.end(),[](const auto& a,const auto& b){
        if(a.category!=b.category)return a.category<b.category;
        return std::bit_cast<std::int32_t>(a.sequence)<std::bit_cast<std::int32_t>(b.sequence);});
    std::sort(items.seen.begin(),items.seen.end());items.seen.erase(std::unique(items.seen.begin(),items.seen.end()),items.seen.end());
    items.recent=GetArray(kObject+108u);
    for(std::uint32_t i=0;i<3u;++i)items.game_data_categories[i]=GetArray(kObject+0x104u+i*16u);
    items.game_data_categories_initialized=true;

    EquipmentInventorySaveState equipment;const auto group=kObject+0x7cu;
    equipment.next_sequence=memory_.ReadWord(group+4u);equipment.recent=GetArray(group+0x78u);
    std::set<std::uint32_t> equipment_sequences;
    for(std::uint32_t slot=0;slot<7u;++slot){
        const auto begin=memory_.ReadWord(group+8u+slot*16u+4u),end=memory_.ReadWord(group+8u+slot*16u+8u);
        if(end<begin || (end-begin)%4u || (end-begin)/4u>100000u)throw std::runtime_error("invalid decoded equipment slot");
        for(auto cursor=begin;cursor<end;cursor+=4u){
            auto entry=ReadEquipmentRecord(memory_.ReadWord(cursor));
            if(entry.type!=slot)throw std::runtime_error("equipment type differs from original slot");
            const auto definition=stock_.SaveDefinition(entry.definition);
            if(definition.type!=entry.type)throw std::runtime_error("decoded equipment definition/type mismatch: id="+std::to_string(entry.definition)+" sequence="+std::to_string(entry.sequence)+" wire_type="+std::to_string(entry.type)+" catalog_type="+std::to_string(definition.type));
            if(!equipment_sequences.insert(entry.sequence).second)throw std::runtime_error("duplicate decoded equipment sequence="+std::to_string(entry.sequence));
            equipment.seen.push_back(entry.definition);equipment.instances.push_back(std::move(entry));
        }
    }
    std::sort(equipment.seen.begin(),equipment.seen.end());equipment.seen.erase(std::unique(equipment.seen.begin(),equipment.seen.end()),equipment.seen.end());
    return {std::move(items),std::move(equipment)};
}

} // namespace

void WriteInventorySaveSection(NativeGameSaveArchiveBuffer& output,const Inventory& inventory,const EquipmentInventory& equipment){
    const auto item_state=inventory.CaptureSaveState();const auto equipment_state=equipment.CaptureSaveState();
    if(!item_state.game_data_categories_initialized)throw std::logic_error("cannot save before the three original GameDB inventories are bound");
    Runtime runtime(output,item_state,equipment_state,equipment);
    if(!InventoryArchive::Serialize(kObject,kStream,runtime))throw std::runtime_error("original InventoryArchive rejected serialization");
}
void ReadInventorySaveSection(NativeGameSaveArchiveReader& input,Inventory& inventory,EquipmentInventory& equipment){
    if(!input.IsOpen())throw std::invalid_argument("inventory restore requires an open archive");
    Runtime runtime(input,inventory,equipment);
    if(!InventoryArchive::Deserialize(kObject,kStream,runtime))throw std::runtime_error("original InventoryArchive rejected section");
    auto [items,stock]=runtime.DecodedState();
    auto previous_equipment=equipment.CaptureSaveState();
    equipment.RestoreSaveState(stock);
    try{inventory.RestoreSaveState(items);}catch(...){equipment.RestoreSaveState(previous_equipment);throw;}
}

} // namespace pal4::portable
