#include "core/session/shadow_frame.h"
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
void Check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
template<class F>void Reject(F&& run){bool failed=false;try{run();}catch(const std::exception&){failed=true;}Check(failed,"unsafe shadow phase accepted");}
}
int main()try{
    using namespace pal4::portable;using pal4::FogConfigState;
    std::vector<unsigned> order;
    ChapterShadowCollections collections{[&](auto camera){Check(camera==77,"player camera changed");order.push_back(1);},[&](auto camera){Check(camera==77,"NPC camera changed");order.push_back(2);}};
    unsigned cases{};
    for(const bool present:{false,true})for(const unsigned enabled:{0u,1u,2u})for(const unsigned mode:{0u,1u,2u,3u,4u}){
        std::optional<FogConfigState> fog;if(present){fog.emplace();fog->enabled=static_cast<std::uint8_t>(enabled);fog->word8=mode;}
        order.clear();RenderChapterShadows(ChapterShadowStage::before_world,77,fog,collections);
        Check(order==(present&&enabled&&mode==3?std::vector<unsigned>{1,2}:std::vector<unsigned>{}),"original optional/flag/mode prepass gate changed");
        order.clear();RenderChapterShadows(ChapterShadowStage::after_scene,77,fog,collections);Check(order==std::vector<unsigned>{1,2},"original unconditional player/NPC postpass changed");++cases;
    }
    order.clear();Reject([&]{RenderChapterShadows(ChapterShadowStage::after_scene,0,{},collections);});
    auto missing=collections;missing.npcs={};Reject([&]{RenderChapterShadows(ChapterShadowStage::before_world,77,{},missing);});
    Check(order.empty(),"invalid inputs submitted a partial collection phase");
    auto failure=collections;failure.players=[&](auto){order.push_back(1);throw std::runtime_error("player sentinel");};
    Reject([&]{RenderChapterShadows(ChapterShadowStage::after_scene,77,{},failure);});Check(order==std::vector<unsigned>{1},"failed player pass continued to NPCs");
    Reject([&]{RenderChapterShadows(static_cast<ChapterShadowStage>(99),77,{},collections);});
    std::cout<<cases<<" original shadow phase gates, collection order, camera and failure contracts passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
