#include "core/objects/object_memory.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <vector>
#include <utility>
namespace pal4::portable {
struct ObjectMemory::Impl {
    ObjectMemoryLimits limits;std::uint32_t next;std::size_t bytes{};
    struct Block {std::vector<std::uint8_t> owned;std::span<std::uint32_t> borrowed;std::size_t size{};std::uint64_t owner{};std::span<std::byte> borrowed_bytes{};};
    std::map<std::uint32_t,Block> blocks;
    std::uint64_t next_owner=1;
    explicit Impl(ObjectMemoryLimits value):limits(value),next(value.first){
        if(!limits.first || limits.first%4 || limits.limit%4 || limits.first>=limits.limit || !limits.bytes || !limits.allocations)
            throw std::invalid_argument("invalid object memory limits");
    }
    auto Find(std::uint32_t a,std::size_t n) const {
        auto i=blocks.upper_bound(a);
        if(i==blocks.begin())throw std::invalid_argument("unknown object memory address");
        --i;const auto offset=std::size_t(a-i->first);
        if(n>i->second.size || offset>i->second.size-n)throw std::invalid_argument("object memory access crosses allocation");
        return i;
    }
};
struct ObjectMemory::PathRuntime final:ID3dFacePathRuntime {
    ObjectMemory& memory;explicit PathRuntime(ObjectMemory& m):memory(m){}
    std::uint32_t Allocate(std::uint32_t n) override{return memory.Allocate(n);}
    void Free(std::uint32_t a) override{(void)memory.Free(a);}
    std::uint32_t ReadWord(std::uint32_t a) override{return memory.ReadDword(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v) override{memory.WriteDword(a,v);}
};
ObjectMemory::ObjectMemory(ObjectMemoryLimits limits):impl_(std::make_shared<Impl>(limits)),path_(std::make_unique<PathRuntime>(*this)){}
ObjectMemory::ObjectMemory(ObjectMemory& shared,SharedObjectMemoryTag):impl_(shared.impl_),owner_(impl_->next_owner++),path_(std::make_unique<PathRuntime>(*this)){
    if(!owner_)throw std::overflow_error("object memory owner identity exhausted");
}
ObjectMemory::~ObjectMemory()=default;
const void* ObjectMemory::AddressSpaceIdentity()const noexcept{return impl_.get();}
std::uint32_t ObjectMemory::Allocate(std::uint32_t requested){
    auto& s=*impl_;const auto size=std::max(requested,1u);
    const auto end=(std::uint64_t(s.next)+size+3u)&~std::uint64_t(3u);
    if(s.blocks.size()>=s.limits.allocations || size>s.limits.bytes-s.bytes || end>s.limits.limit)
        throw std::length_error("object memory allocation limit");
    const auto address=s.next;s.blocks.emplace(address,Impl::Block{std::vector<std::uint8_t>(size),{},size,owner_});
    s.next=static_cast<std::uint32_t>(end);s.bytes+=size;return address;
}
std::uint32_t ObjectMemory::Free(std::uint32_t a){
    if(!a)return 0;
    auto& s=*impl_;const auto i=s.blocks.find(a);
    if(i==s.blocks.end())throw std::invalid_argument("foreign or released object allocation");
    if(!i->second.borrowed.empty()||!i->second.borrowed_bytes.empty())throw std::invalid_argument("borrowed object image requires unmap");
    if(i->second.owner!=owner_)throw std::invalid_argument("object allocation belongs to another owner");
    s.bytes-=i->second.size;s.blocks.erase(i);return 1;
}
std::uint32_t ObjectMemory::MapBorrowed(std::span<std::uint32_t> words){
    auto& s=*impl_;if(words.empty() || words.size()>UINT32_MAX/4)throw std::invalid_argument("invalid borrowed object image");
    const auto size=words.size()*4;const auto end=std::uint64_t(s.next)+size;
    if(s.blocks.size()>=s.limits.allocations || size>s.limits.bytes-s.bytes || end>s.limits.limit)
        throw std::length_error("object memory allocation limit");
    const auto address=s.next;s.blocks.emplace(address,Impl::Block{{},words,size,owner_});s.next=static_cast<std::uint32_t>(end);s.bytes+=size;return address;
}
std::uint32_t ObjectMemory::MapBorrowedBytes(std::span<std::byte> image){
    auto& s=*impl_;if(image.empty()||image.size()%4||image.size()>UINT32_MAX)throw std::invalid_argument("invalid borrowed typed object image");
    const auto size=image.size();const auto end=std::uint64_t(s.next)+size;
    if(s.blocks.size()>=s.limits.allocations||size>s.limits.bytes-s.bytes||end>s.limits.limit)throw std::length_error("object memory allocation limit");
    Impl::Block block{};block.size=size;block.owner=owner_;block.borrowed_bytes=image;
    const auto address=s.next;s.blocks.emplace(address,std::move(block));s.next=static_cast<std::uint32_t>(end);s.bytes+=size;return address;
}
bool ObjectMemory::IsBorrowedRepresentation(std::uint32_t address,std::span<const std::byte> image)const{
    if(image.empty())return false;
    const auto& blocks=impl_->blocks;auto i=blocks.upper_bound(address);if(i==blocks.begin())return false;--i;
    const auto offset=std::size_t(address-i->first);const auto bytes=i->second.borrowed_bytes;
    return offset<=bytes.size()&&image.size()<=bytes.size()-offset&&bytes.data()+offset==image.data();
}
void ObjectMemory::UnmapBorrowed(std::uint32_t address){
    auto& s=*impl_;const auto i=s.blocks.find(address);
    if(i==s.blocks.end() || (i->second.borrowed.empty()&&i->second.borrowed_bytes.empty()) || i->second.owner!=owner_)throw std::invalid_argument("foreign borrowed object image");
    s.bytes-=i->second.size;s.blocks.erase(i);
}
std::uint32_t ObjectMemory::ReadDword(std::uint32_t a){
    if(a%4)throw std::invalid_argument("unaligned object word read");
    const auto i=impl_->Find(a,4);const auto offset=a-i->first;if(!i->second.borrowed.empty())return i->second.borrowed[offset/4];
    if(!i->second.borrowed_bytes.empty()){std::uint32_t v{};for(unsigned n=0;n<4;++n)v|=std::to_integer<std::uint32_t>(i->second.borrowed_bytes[offset+n])<<(n*8);return v;}
    std::uint32_t v{};for(unsigned n=0;n<4;++n)v|=std::uint32_t(i->second.owned[offset+n])<<(n*8);return v;
}
void ObjectMemory::WriteDword(std::uint32_t a,std::uint32_t v){
    if(a%4)throw std::invalid_argument("unaligned object word write");
    (void)impl_->Find(a,4);auto i=impl_->blocks.upper_bound(a);--i;
    const auto offset=a-i->first;if(!i->second.borrowed.empty()){i->second.borrowed[offset/4]=v;return;}
    if(!i->second.borrowed_bytes.empty()){for(unsigned n=0;n<4;++n)i->second.borrowed_bytes[offset+n]=std::byte(v>>(n*8));return;}
    for(unsigned n=0;n<4;++n)i->second.owned[offset+n]=std::uint8_t(v>>(n*8));
}
std::uint8_t ObjectMemory::ReadByte(std::uint32_t a) const {const auto i=impl_->Find(a,1);const auto offset=a-i->first;if(!i->second.borrowed.empty())return std::uint8_t(i->second.borrowed[offset/4]>>((offset%4)*8));if(!i->second.borrowed_bytes.empty())return std::to_integer<std::uint8_t>(i->second.borrowed_bytes[offset]);return i->second.owned[offset];}
void ObjectMemory::WriteByte(std::uint32_t a,std::uint8_t v){(void)impl_->Find(a,1);auto i=impl_->blocks.upper_bound(a);--i;const auto offset=a-i->first;if(!i->second.borrowed.empty()){auto& word=i->second.borrowed[offset/4];const auto shift=(offset%4)*8;word=(word&~(0xffu<<shift))|(std::uint32_t(v)<<shift);return;}if(!i->second.borrowed_bytes.empty()){i->second.borrowed_bytes[offset]=std::byte(v);return;}i->second.owned[offset]=v;}
std::size_t ObjectMemory::AllocationCount() const{return impl_->blocks.size();}
std::size_t ObjectMemory::OwnedAllocationCount() const{return std::count_if(impl_->blocks.begin(),impl_->blocks.end(),[this](const auto& pair){return pair.second.owner==owner_;});}
std::size_t ObjectMemory::AllocatedBytes() const{return impl_->bytes;}
ID3dFacePathRuntime& ObjectMemory::Path(){return *path_;}
}
