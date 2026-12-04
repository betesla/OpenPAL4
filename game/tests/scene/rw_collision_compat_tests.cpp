#include "core/scene/rw_collision_compat.h"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable::rw_collision;
template<class T> void Read(std::istream& in,T& value){if(!in.read(reinterpret_cast<char*>(&value),sizeof(value)))throw std::runtime_error("truncated collision fixture");}
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){try{
    Tree simple;simple.minimum={-1,-1,-1};simple.maximum={1,1,1};simple.entry_count=2;
    ValidateTree(simple);
    {LineIterator it(simple,{-2,0,0},{2,0,0});const auto range=it.NextEntries();Check(range && range->start==0 && range->count==2 && !it.NextEntries(),"single leaf");}
    {LineIterator it(simple,{-2,2,0},{2,2,0});Check(!it.NextEntries(),"bounds rejection");}
    if(argc==1)return 0;if(argc!=4)return 2;
    std::ifstream tree_file(argv[1],std::ios::binary),queries(argv[2],std::ios::binary),expected(argv[3],std::ios::binary);Check(bool(tree_file)&&bool(queries)&&bool(expected),"fixture open");
    Tree tree;for(auto& value:tree.minimum)Read(tree_file,value);for(auto& value:tree.maximum)Read(tree_file,value);Read(tree_file,tree.entry_count);std::uint16_t splits{};Read(tree_file,splits);std::uint32_t mapped{};Read(tree_file,mapped);tree.splits.resize(splits);
    for(auto& split:tree.splits)for(auto* sector:{&split.left,&split.right}){Read(tree_file,sector->type);Read(tree_file,sector->contents);Read(tree_file,sector->index);Read(tree_file,sector->value);}
    if(mapped){tree.entry_map.resize(tree.entry_count);for(auto& value:tree.entry_map)Read(tree_file,value);}Check(tree_file.peek()==std::char_traits<char>::eof(),"tree trailing bytes");ValidateTree(tree);
    std::uint32_t count{},expected_count{};Read(queries,count);Read(expected,expected_count);Check(count==expected_count,"query count mismatch");std::uint32_t mismatches=0;
    for(unsigned q=0;q<count;++q){Vector3 start{},end{};for(auto& value:start)Read(queries,value);for(auto& value:end)Read(queries,value);
        for(unsigned mode=0;mode<5;++mode){std::uint32_t size{};Read(expected,size);std::vector<EntryRange> golden(size);for(auto& range:golden){Read(expected,range.start);Read(expected,range.count);}
            const float clip=float(q%5)*.25f;const Vector3 padding=q%4==0?Vector3{.125f,.5f,1.f}:Vector3{};
            LineIterator it(tree,start,end,mode<3?std::optional<Vector3>{padding}:std::nullopt);if(mode==2)it.SetFarClip(clip);std::vector<EntryRange> actual;
            while(const auto next=it.NextEntries()){actual.push_back(*next);if((mode==1 || mode==4) && actual.size()==1)it.SetFarClip(clip);}
            bool equal=golden.size()==actual.size();if(equal)for(std::size_t i=0;i<golden.size();++i)if(golden[i].start!=actual[i].start || golden[i].count!=actual[i].count){equal=false;break;}
            if(!equal){if(mismatches<15)std::cerr<<"query="<<q<<" mode="<<mode<<" expected="<<golden.size()<<" actual="<<actual.size()<<'\n';++mismatches;}
        }}
    Check(queries.peek()==std::char_traits<char>::eof() && expected.peek()==std::char_traits<char>::eof(),"fixture trailing bytes");std::cout<<"queries="<<count<<" modes=5 mismatches="<<mismatches<<'\n';return mismatches?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
