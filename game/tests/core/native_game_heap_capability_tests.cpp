#include "core/session/native_game_allocator.h"
#include "core/session/native_game_heap_capabilities.h"
#include "diagnostics/comparison_game_heap_trace.h"
#include <windows.h>
#include <vector>
#include <cstring>
#include <sstream>
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main()try{
    Check(_putenv_s("PAL4_COMPARE_SCRIPTED_INPUT","1")==0,"enable scripted diagnostic environment");
    Check(_putenv_s("PAL4_COMPARE_GAME_HEAP_TRACE","1")==0,"enable read-only backend observation");
    Check(!pal4_game_morecore_can_trim(),"Win32 MORECORE must reject shrinking capability");
    const auto baseline=pal4_game_accounted_bytes();
    auto* mapped=pal4_game_malloc(1024u*1024u);
    Check(mapped&&(*reinterpret_cast<const unsigned*>(static_cast<char*>(mapped)-4)&2u),"large fixture uses a real independent mapping");
    MEMORY_BASIC_INFORMATION region{};
    Check(VirtualQuery(mapped,&region,sizeof(region))!=0,"query mapped allocation");
    const auto base=region.AllocationBase;
    pal4_game_free(mapped);
    Check(VirtualQuery(base,&region,sizeof(region))&&region.State==MEM_FREE,"free still releases independent mapped regions");
    struct Block{void* address;std::size_t size;unsigned char byte;};
    std::vector<Block> blocks;
    for(unsigned i=0;i<128u;++i){
        const auto size=100003u+(i%17u)*111u;
        auto* p=pal4_game_malloc(size);Check(p!=nullptr,"allocate source-image-sized heap blocks");
        const auto byte=static_cast<unsigned char>(i+1u);std::memset(p,byte,size);
        blocks.push_back({p,size,byte});
    }
    for(auto it=blocks.rbegin();it!=blocks.rend();++it){
        const auto* p=static_cast<const unsigned char*>(it->address);
        Check(p[0]==it->byte&&p[it->size/2]==it->byte&&p[it->size-1]==it->byte,"heap allocation payload stays intact");
        pal4_game_free(it->address);
    }
    Check(!pal4_game_trim(0),"explicit trim reports unsupported without changing the break");
    auto* image=pal4_game_malloc(256u*256u*4u);Check(image!=nullptr,"image allocation after large free sequence");
    std::memset(image,0x5a,256u*256u*4u);pal4_game_free(image);
    Check(pal4_game_accounted_bytes()==baseline,"allocation/free accounting remains balanced");
    std::ostringstream output;pal4::GetComparisonGameHeapTrace().Write(output);
    const auto trace=output.str();const std::string key="\"kind\":4,\"size_bits\":";
    std::size_t position=0;unsigned calls=0;
    while((position=trace.find(key,position))!=std::string::npos){
        position+=key.size();const auto size=std::stoul(trace.substr(position));
        Check((size&0x80000000u)==0,"ordinary allocation/free must never request negative MORECORE");++calls;
        const std::string properties_key="\"properties\":";
        const auto properties=trace.find(properties_key,position);
        Check(properties!=std::string::npos&&properties<trace.find('}',position),"observe MORECORE policy on each call");
        Check((std::stoul(trace.substr(properties+properties_key.size()))&1u)==0,
              "Win32 MORECORE must start noncontiguous");
    }
    Check(calls!=0,"observer captured actual MORECORE operations");
    std::cout<<"PASS: Win32 MORECORE capability, mapped release, payloads, accounting, "<<calls<<" observed nonnegative backend calls\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
