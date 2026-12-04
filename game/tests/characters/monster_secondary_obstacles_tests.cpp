#include "core/characters/monster_secondary_obstacles.h"
#include <bit>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("secondary obstacle contract");}
template<class F>void Reject(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Check(rejected);}
struct Runtime:IGridManagerMembersRuntime {
    std::map<std::uint32_t,std::uint32_t> words;
    unsigned reads{};
    std::uint32_t ReadWord(std::uint32_t a)override{++reads;return words.at(a);}
    std::uint32_t Allocate(std::uint32_t)override{throw std::logic_error("read-only source");}
    std::uint32_t Free(std::uint32_t)override{throw std::logic_error("read-only source");}
    SpatialGridState& GridAt(std::uint32_t)override{throw std::logic_error("no sphere query");}
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("read-only source");}
    void DestroyGridWrapper(std::uint32_t)override{throw std::logic_error("read-only source");}
    void WriteGridWrapper(std::uint32_t,std::uint32_t)override{throw std::logic_error("read-only source");}
    void ReleaseElement(std::uint32_t)override{throw std::logic_error("read-only source");}
    void UpdateElement(std::uint32_t,GridManagerMembersState&,std::uint32_t)override{throw std::logic_error("read-only source");}
};
}
int main(){try{
    Runtime source;GridManagerMembersState state;
    Check(ReadMonsterSecondaryObstacles(state,source).empty() && source.reads==0);
    state.secondary_begin=0x1000;state.secondary_end=0x100c;state.secondary_capacity=0x1010;
    source.words={{0x1000,0x2000},{0x1004,0x3000},{0x1008,0x2000}};
    const std::array<std::uint32_t,5> first{0xff012345,std::bit_cast<std::uint32_t>(2.f),std::bit_cast<std::uint32_t>(-1.f),0x80000000,0x3f800001};
    const std::array<std::uint32_t,5> second{0x2000,std::bit_cast<std::uint32_t>(3.f),0,0,std::bit_cast<std::uint32_t>(7.f)};
    for(unsigned i=0;i<5;++i){source.words[0x2000+i*4]=first[i];source.words[0x3000+i*4]=second[i];}
    const auto records=ReadMonsterSecondaryObstacles(state,source);
    Check(records.size()==3 && records[0].word0==first[0] && records[1].word0==second[0] && records[2].word0==first[0]);
    Check(std::bit_cast<std::uint32_t>(records[0].center[1])==0x80000000 && std::bit_cast<std::uint32_t>(records[2].center[2])==0x3f800001);
    const auto before=source.words;(void)GridManagerMembers::PreviousElement(state);
    Check(ReadMonsterSecondaryObstacles(state,source).empty() && source.words==before && records.size()==3);
    state.secondary_end=0x100c;
    source.words.erase(0x3008);Reject([&]{(void)ReadMonsterSecondaryObstacles(state,source);});
    source.words[0x3008]=0;source.words[0x1004]=0;Reject([&]{(void)ReadMonsterSecondaryObstacles(state,source);});
    source.words[0x1004]=0xfffffffcu;Reject([&]{(void)ReadMonsterSecondaryObstacles(state,source);});
    state.secondary_end=0x0ffc;Reject([&]{(void)ReadMonsterSecondaryObstacles(state,source);});
    std::cout<<"L01 actual range, order, duplicates, opaque word/float bits, clear and failed resolution passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
