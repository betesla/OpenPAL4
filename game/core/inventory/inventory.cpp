#include "core/inventory/inventory.h"
#include "core/inventory/inventory_subsystem.h"
#include "core/base/gbk.h"
#include "core/inventory/inventory_item_changes.h"
#include <algorithm>
#include <array>
#include <bit>
#include <istream>
#include <ostream>
#include <set>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
void Require(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
std::uint32_t Word(std::istream& in){unsigned char b[4]{};Require(bool(in.read(reinterpret_cast<char*>(b),4)),"truncated property catalog");return b[0]|(std::uint32_t(b[1])<<8)|(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);}
}
PropertyCatalog ReadPropertyCatalog(std::istream& in){
    Require(Word(in)==0x49503450 && Word(in)==1,"unsupported property catalog");
    const auto size=Word(in);Require(size>0 && size<=4096,"invalid property count");PropertyCatalog result;
    for(std::uint32_t i=0;i<size;++i){PropertyDefinition p;p.id=Word(in);p.category=Word(in);const auto n=Word(in);
        Require(p.id && p.category<=4 && n>0 && n<=1024,"invalid property definition");
        std::string raw(n,'\0');Require(bool(in.read(raw.data(),n)) && raw.find('\0')==raw.npos,"invalid property name");p.name=DecodeGbk(raw);
        Require(result.emplace(p.id,p).second,"duplicate property ID");
    }
    Require(in.peek()==std::char_traits<char>::eof(),"trailing property catalog bytes");return result;
}
struct Inventory::Impl final:pal4::IInventoryItemChangesRuntime {
    const PropertyCatalog& catalog;std::vector<InventoryRecord> records;std::vector<std::uint32_t> recent;std::set<std::uint32_t> seen;std::uint32_t sequence{1};
    std::array<std::uint32_t,5> featured{};
    std::function<void(std::uint32_t)> discovery_observer;
    std::array<std::vector<std::uint32_t>,3> game_data_categories;
    bool game_data_categories_initialized{};
    explicit Impl(const PropertyCatalog& c):catalog(c){for(const auto& [id,p]:c)Require(id && p.id==id && p.category<=4,"invalid inventory definition");}
    auto FindRecord(std::uint32_t id){return std::find_if(records.begin(),records.end(),[&](const auto& r){return r.id==id;});}
    InventoryRecord& Record(std::uint32_t id){const auto it=FindRecord(id);Require(it!=records.end(),"inventory record is missing");return *it;}
    std::uint32_t Definition(std::uint32_t id) override{return catalog.contains(id)?id:0;}
    std::uint32_t Slot(std::uint32_t id) override{return catalog.at(id).category+1;}
    void Observe(std::uint32_t id) override{if(discovery_observer)discovery_observer(id);seen.insert(id);}
    std::uint32_t Find(std::uint32_t slot,std::uint32_t id) override{const auto it=FindRecord(id);return it!=records.end() && it->category+1==slot?id:0;}
    std::uint32_t NextSequence() override{return sequence;}
    void NextSequence(std::uint32_t value) override{sequence=value;}
    std::uint32_t Append(std::uint32_t slot,std::uint32_t id,std::uint32_t key,std::uint32_t count) override{Require(catalog.at(id).category+1==slot && FindRecord(id)==records.end(),"inventory append mismatch");records.push_back({id,slot-1,key,count});return id;}
    std::uint32_t Count(std::uint32_t id) override{return Record(id).count;}
    void Count(std::uint32_t id,std::uint32_t value) override{Record(id).count=value;}
    std::uint32_t Sequence(std::uint32_t id) override{return Record(id).sequence;}
    void RemoveRecent(std::uint32_t key,bool trim) override{const auto index=pal4::InventoryRecentEraseIndex(recent.size(),[&](auto i){return recent[i];},key,trim);if(index)recent.erase(recent.begin()+static_cast<std::ptrdiff_t>(*index));}
    void AppendRecent(std::uint32_t key) override{recent.push_back(key);}
    void Erase(std::uint32_t slot,std::uint32_t key) override{const auto it=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.category+1==slot && r.sequence==key;});Require(it!=records.end(),"inventory erase mismatch");records.erase(it);}
};
Inventory::Inventory(const PropertyCatalog& c):impl_(std::make_unique<Impl>(c)){}
Inventory::~Inventory()=default;
std::int32_t Inventory::Money()const{return money_;}
std::int32_t Inventory::AdjustMoney(std::int32_t delta){return money_=pal4::InventorySubsystem::UpdatedCounter(static_cast<std::uint32_t>(money_),delta);}
void Inventory::Add(std::uint32_t id,std::int32_t count){(void)pal4::InventoryItemChanges::Add(id,count,*impl_);}
void Inventory::BindDiscoveryObserver(std::function<void(std::uint32_t)> observer){
    if(observer && impl_->discovery_observer)throw std::logic_error("inventory discovery observer already bound");
    impl_->discovery_observer=std::move(observer);
}
void Inventory::Remove(std::uint32_t id,std::int32_t count){(void)pal4::InventoryItemChanges::Remove(id,count,*impl_);}
std::uint32_t Inventory::Count(std::uint32_t id) const{const auto it=impl_->FindRecord(id);return it==impl_->records.end()?0:it->count;}
bool Inventory::Seen(std::uint32_t id) const{return impl_->seen.contains(id);}
bool Inventory::HasDefinition(std::uint32_t id)const{return impl_->catalog.contains(id);}
std::span<const InventoryRecord> Inventory::Records() const{return impl_->records;}
std::span<const std::uint32_t> Inventory::Recent() const{return impl_->recent;}
std::optional<InventoryRecord> Inventory::FindSequence(std::uint32_t sequence,std::uint32_t category)const{
    // Original FindBySequence treats every category >4 as an all-category scan.
    // Scan categories in original slot order, including zero-count records.
    for(unsigned slot=0;slot<5;++slot){
        if(category<=4 && category!=slot)continue;
        for(const auto& record:impl_->records)if(record.category==slot && record.sequence==sequence)return record;
    }
    return std::nullopt;
}
std::size_t Inventory::CategoryCount(std::uint32_t category)const{
    if(category>4)throw std::out_of_range("inventory UI category");
    return static_cast<std::size_t>(std::count_if(impl_->records.begin(),impl_->records.end(),[&](const auto& r){return r.category==category;}));
}
std::optional<InventoryRecord> Inventory::AtReverse(std::uint32_t category,std::size_t index)const{
    if(category>4)throw std::out_of_range("inventory UI category");
    for(auto i=impl_->records.rbegin();i!=impl_->records.rend();++i)if(i->category==category){if(index==0)return *i;--index;}
    return std::nullopt;
}
std::optional<InventoryRecord> Inventory::Featured(std::uint32_t category)const{
    return FindSequence(impl_->featured.at(category),category);
}
void Inventory::SetFeatured(std::uint32_t category,std::uint32_t sequence){impl_->featured.at(category)=sequence;}
InventorySaveState Inventory::CaptureSaveState()const{
    InventorySaveState state;state.money=money_;state.next_sequence=impl_->sequence;
    state.records=impl_->records;state.recent=impl_->recent;state.featured=impl_->featured;
    state.seen.assign(impl_->seen.begin(),impl_->seen.end());
    state.game_data_categories=impl_->game_data_categories;
    state.game_data_categories_initialized=impl_->game_data_categories_initialized;return state;
}
void Inventory::RestoreSaveState(const InventorySaveState& state){
    if(!state.game_data_categories_initialized)
        throw std::invalid_argument("inventory save lacks initialized GameDB categories");
    std::set<std::uint32_t> ids,sequences;
    for(const auto& record:state.records){
        const auto definition=impl_->catalog.find(record.id);
        if(definition==impl_->catalog.end() || definition->second.category!=record.category ||
           !ids.insert(record.id).second || !sequences.insert(record.sequence).second)
            throw std::invalid_argument("inventory save contains an unknown or duplicate item");
    }
    for(const auto& category:state.game_data_categories){
        std::set<std::uint32_t> unique;
        for(const auto id:category)if(!unique.insert(id).second)
            throw std::invalid_argument("inventory save contains duplicate GameDB IDs");
        if(!std::is_sorted(category.begin(),category.end(),[](auto left,auto right){
                return std::bit_cast<std::int32_t>(left)<std::bit_cast<std::int32_t>(right);}))
            throw std::invalid_argument("inventory GameDB IDs are not in original signed order");
    }
    std::set<std::uint32_t> recent;
    for(const auto sequence:state.recent)
        if(!recent.insert(sequence).second || !sequences.contains(sequence))
            throw std::invalid_argument("inventory save has an invalid recent item");
    std::set<std::uint32_t> seen;
    for(const auto id:state.seen){
        if(!impl_->catalog.contains(id) || !seen.insert(id).second)
            throw std::invalid_argument("inventory save has an unknown or duplicate seen item");
    }
    auto records=state.records;auto recent_state=state.recent;
    auto categories=state.game_data_categories;const auto featured=state.featured;
    impl_->records=std::move(records);impl_->recent=std::move(recent_state);impl_->featured=featured;
    impl_->seen=std::move(seen);impl_->sequence=state.next_sequence;money_=state.money;
    impl_->game_data_categories=std::move(categories);
    impl_->game_data_categories_initialized=true;
}
void Inventory::InitializeGameDataCategories(std::array<std::vector<std::uint32_t>,3> categories){
    for(auto& category:categories){
        std::sort(category.begin(),category.end(),[](auto left,auto right){
            return std::bit_cast<std::int32_t>(left)<std::bit_cast<std::int32_t>(right);});
        if(std::adjacent_find(category.begin(),category.end())!=category.end())
            throw std::invalid_argument("duplicate GameDB category ID");
    }
    impl_->game_data_categories=std::move(categories);impl_->game_data_categories_initialized=true;
}
bool Inventory::HasPrescription(std::uint32_t category,std::uint32_t id)const{
    if(category>=impl_->game_data_categories.size())throw std::out_of_range("prescription category");
    const auto& entries=impl_->game_data_categories[category];return std::find(entries.begin(),entries.end(),id)!=entries.end();
}
bool Inventory::LearnPrescription(std::uint32_t category,std::uint32_t id){
    if(category>=impl_->game_data_categories.size())throw std::out_of_range("prescription category");
    auto& entries=impl_->game_data_categories[category];const auto compare=[](auto a,auto b){return std::bit_cast<std::int32_t>(a)<std::bit_cast<std::int32_t>(b);};
    const auto it=std::lower_bound(entries.begin(),entries.end(),id,compare);if(it!=entries.end() && *it==id)return false;
    entries.insert(it,id);return true;
}
void Inventory::WriteReport(std::ostream& out) const{
    out<<"{\"money\":"<<money_<<",\"next_sequence\":"<<impl_->sequence<<",\"items\":[";bool first=true;
    for(const auto& r:impl_->records){if(!first)out<<',';first=false;out<<"{\"id\":"<<r.id<<",\"category\":"<<r.category<<",\"sequence\":"<<r.sequence<<",\"count\":"<<r.count<<'}';}
    out<<"],\"recent\":[";first=true;for(auto key:impl_->recent){if(!first)out<<',';first=false;out<<key;}out<<"],\"seen\":[";first=true;for(auto id:impl_->seen){if(!first)out<<',';first=false;out<<id;}out<<"]}";
}
}
