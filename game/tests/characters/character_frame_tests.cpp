#include "core/characters/character_frame.h"
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
void Check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
template<class F>void Reject(F run){bool failed=false;try{run();}catch(const std::exception&){failed=true;}Check(failed,"invalid character phase accepted");}
}
int main()try{
    using namespace pal4::portable;
    std::vector<unsigned> order;
    const auto service=[&](unsigned index){return [&,index](std::uint32_t camera){Check(camera==0x1234,"camera identity changed");order.push_back(index);};};
    ChapterCharacterFrame frame{service(1),service(2),service(3)};
    RenderChapterCharacters(0x1234,frame);Check(order==std::vector<unsigned>{1,2,3},"original Player/NPC/Monster order changed");
    order.clear();Reject([&]{RenderChapterCharacters(0,frame);});Check(order.empty(),"invalid camera submitted partial phase");
    auto missing=frame;missing.monsters={};Reject([&]{RenderChapterCharacters(0x1234,missing);});Check(order.empty(),"missing service submitted partial phase");
    auto failed=frame;failed.npcs=[&](std::uint32_t){order.push_back(2);throw std::runtime_error("injected NPC failure");};
    Reject([&]{RenderChapterCharacters(0x1234,failed);});Check(order==std::vector<unsigned>{1,2},"callback failure continued to monsters");
    std::cout<<"Shared original character order, camera identity, complete services and exception short-circuit passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
