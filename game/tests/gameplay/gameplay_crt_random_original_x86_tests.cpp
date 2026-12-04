#include "core/session/gameplay_crt_random.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>
using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T>T Read(const std::vector<unsigned char>& data,std::size_t offset){
    Check(offset<=data.size() && sizeof(T)<=data.size()-offset,"original EXE range");T value;std::memcpy(&value,data.data()+offset,sizeof(T));return value;
}
std::size_t Offset(const std::vector<unsigned char>& exe,std::uint32_t va){
    const auto pe=Read<std::uint32_t>(exe,0x3c);Check(Read<std::uint32_t>(exe,pe)==0x4550,"PE signature");
    Check(Read<std::uint16_t>(exe,pe+24)==0x10b,"original PE32");
    const auto base=Read<std::uint32_t>(exe,pe+24+28);Check(va>=base,"original VA");const auto rva=va-base;
    const auto sections=Read<std::uint16_t>(exe,pe+6),optional=Read<std::uint16_t>(exe,pe+20);
    for(unsigned i=0;i<sections;++i){
        const auto section=pe+24+optional+i*40;const auto begin=Read<std::uint32_t>(exe,section+12),size=Read<std::uint32_t>(exe,section+16);
        if(rva>=begin && rva-begin<size)return Read<std::uint32_t>(exe,section+20)+(rva-begin);
    }
    throw std::runtime_error("original VA has no raw section");
}
struct Pages {
    unsigned char* code=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    ~Pages(){if(code)VirtualFree(code,0,MEM_RELEASE);}
};
}
int main(int argc,char** argv){try{
    static_assert(sizeof(void*)==4,"Run the original x86 oracle in a Win32 process");
    Check(argc==2,"provide original PAL4.exe");std::ifstream input(argv[1],std::ios::binary);Check(bool(input),"open original EXE");
    const std::vector<unsigned char> exe{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    constexpr std::array<unsigned char,30> rand_bytes{0xa1,0xd0,0x12,0x8d,0,0x69,0xc0,0xfd,0x43,3,0,5,0xc3,0x9e,0x26,0,0xa3,0xd0,0x12,0x8d,0,0xc1,0xf8,0x10,0x25,0xff,0x7f,0,0,0xc3};
    constexpr std::array<unsigned char,10> seed_bytes{0x8b,0x44,0x24,4,0xa3,0xd0,0x12,0x8d,0,0xc3};
    const auto rand_offset=Offset(exe,0x73bb68),seed_offset=Offset(exe,0x73bb5e);
    for(unsigned i=0;i<rand_bytes.size();++i)Check(Read<unsigned char>(exe,rand_offset+i)==rand_bytes[i],"original rand body differs");
    for(unsigned i=0;i<seed_bytes.size();++i)Check(Read<unsigned char>(exe,seed_offset+i)==seed_bytes[i],"original srand body differs");
    Check(Read<std::uint32_t>(exe,Offset(exe,0x8d12d0))==1,"original process default seed");
    Pages memory;Check(memory.code!=nullptr,"allocate original oracle");
    std::memcpy(memory.code,exe.data()+rand_offset,30);std::memcpy(memory.code+32,exe.data()+seed_offset,10);
    auto* state=reinterpret_cast<std::uint32_t*>(memory.code+4096);*state=1;
    const auto state_address=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(state));
    for(const unsigned offset:{1u,17u,37u})std::memcpy(memory.code+offset,&state_address,4);
    DWORD previous{};Check(VirtualProtect(memory.code,4096,PAGE_EXECUTE_READ,&previous)!=0,"protect original code");
    Check(FlushInstructionCache(GetCurrentProcess(),memory.code,4096)!=0,"flush original code");
    const auto original_rand=reinterpret_cast<int(__cdecl*)()>(memory.code);
    const auto original_seed=reinterpret_cast<void(__cdecl*)(unsigned)>(memory.code+32);
    GameplayCrtRandom portable;Check(original_rand()==portable.Next15(),"original default sequence");
    constexpr std::array<std::uint32_t,7> seeds{0,1,1234,0x1105,32767,0x80000000u,0xffffffffu};
    for(const auto seed:seeds){
        original_seed(seed);portable.Seed(seed,CrtRandomSite::game);
        for(unsigned draw=0;draw<10000;++draw){
            Check(original_rand()==portable.Next15(CrtRandomSite::monster),"original machine-code sample differs");
            Check(*state==portable.Snapshot().state,"original machine-code full32 state differs");
        }
    }
    std::cout<<"original EXE rand/srand executed: 7 seeds x10000 draws and full32 state identical; default1 identical\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
