#include "core/effects/particle_buffer_heap.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool value){if(!value)throw std::runtime_error("particle buffer heap contract");}
template<class F> void Reject(F f){bool caught=false;try{f();}catch(const std::logic_error&){caught=true;}Check(caught);}
}
int main(){try{
    ParticleBufferHeap heap;
    Reject([&]{heap.Allocate(0);});Reject([&]{heap.Allocate(65537);});
    auto first=heap.Allocate(13);Check(first==ParticleBufferHeap::base && heap.Bytes()==13);
    auto retained=heap.Memory(first,13);for(auto b:retained)Check(b==std::byte{});
    Check(heap.Allocation(first).data()==retained.data() && heap.Allocation(first).size()==13);
    Reject([&]{heap.Allocation(first+1);});
    std::uint32_t word=0x12345678;std::memcpy(heap.Memory(first+1,4).data(),&word,4);
    // Moving the page index must not relocate existing allocation data.
    for(unsigned i=0;i<80;++i)heap.Allocate(1);
    std::uint32_t actual{};std::memcpy(&actual,retained.data()+1,4);Check(actual==word);
    Check(heap.Memory(first+13,0).empty());
    Reject([&]{heap.Memory(first+10,4);});Reject([&]{heap.Memory(first-1,1);});
    Reject([&]{heap.Memory(first+100,1);});Reject([&]{heap.Free(first+1);});
    heap.Free(first);Reject([&]{heap.Memory(first,1);});Reject([&]{heap.Allocation(first);});Reject([&]{heap.Free(first);});heap.Free(0);
    auto next=heap.Allocate(13);Check(next!=first && heap.Bytes()==93);
    Reject([&]{heap.Allocation(first);});
    auto record=heap.Allocate(92);Check(heap.Allocation(record).size()==92);
    Check(heap.Memory(record,92).size()==92);Reject([&]{heap.Memory(record,93);});
    heap.Free(record);Reject([&]{heap.Allocation(record);});Check(heap.Bytes()==93);
    ParticleBufferHeap full;for(unsigned i=0;i<64;++i)full.Allocate(65536);
    Check(full.Bytes()==4u*1024*1024);Reject([&]{full.Allocate(1);});
    full.Free(ParticleBufferHeap::base);Check(full.Bytes()==63u*65536);
    Check(full.Allocate(65536)==ParticleBufferHeap::base+64u*65536);
    std::cout<<"particle buffer heap contracts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
