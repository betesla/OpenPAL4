#include "core/scene/rw_box_compat.h"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
using namespace pal4::portable;
using namespace rw_collision;
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void Reject(F&& call){bool rejected=false;try{call();}catch(const std::invalid_argument&){rejected=true;}Check(rejected,"malformed BOX input accepted");}
}
int main()try{
    BspWorldSource world;world.root={true,0};world.sectors.resize(1);
    auto& sector=world.sectors[0];sector.vertices={{{0,0,0}},{{1,0,0}},{{0,1,0}}};
    sector.triangles={{{0,1,2},0},{{0,2,1},0}};
    Tree tree;tree.minimum={0,0,0};tree.maximum={1,1,0};tree.entry_count=2;tree.entry_map={1,0};ValidateTree(tree);
    const Vector3 lo{-2,-2,-2},hi{2,2,2};unsigned count{};
    // No collision tree means no callbacks even though geometry is present.
    Check(ForAllWorldBoxIntersections(world,lo,hi,[&](const auto&){++count;return true;})&&count==0,"missing-tree scan fallback");
    sector.collision=tree;const auto* original=sector.vertices.data();const auto values=sector.vertices;
    Check(!ForAllWorldBoxIntersections(world,lo,hi,[&](const WorldBoxHit& hit){
        ++count;Check(hit.triangle==1,"entry map/cancellation order");
        for(unsigned i=0;i<3;++i)Check(hit.vertices[i]==&sector.vertices[sector.triangles[1].vertices[i]],"vertex identity lost");
        return false;
    })&&count==1,"visitor cancellation ignored");
    bool forwarded=false;
    try{ForAllWorldBoxIntersections(world,lo,hi,[](const auto&)->bool{throw std::runtime_error("sentinel");});}
    catch(const std::runtime_error& e){forwarded=std::string_view(e.what())=="sentinel";}
    Check(forwarded,"visitor exception swallowed");count=0;
    Check(ForAllWorldBoxIntersections(world,lo,hi,[&](const auto&){++count;return true;})&&count==2,"exception corrupted query source");
    Check(original==sector.vertices.data()&&sector.vertices==values,"immutable source modified");
    Reject([&]{ForAllWorldBoxIntersections(world,lo,hi,{});});
    Reject([&]{WorldBoxIterator iterator(world,hi,lo);});
    auto nan=lo;nan[0]=std::numeric_limits<float>::quiet_NaN();Reject([&]{WorldBoxIterator iterator(world,nan,hi);});
    auto invalid=tree;invalid.entry_map={0};Reject([&]{ValidateTree(invalid);});
    invalid=tree;invalid.splits={{{0,255,0,0},{0,1,1,0}}};Reject([&]{ValidateTree(invalid);});
    invalid=tree;invalid.splits.clear();
    for(unsigned i=0;i<33;++i)invalid.splits.push_back({{0,static_cast<std::uint8_t>(i<32?255:1),static_cast<std::uint16_t>(i<32?i+1:0),0},{0,1,1,0}});
    Reject([&]{ValidateTree(invalid);});
    world.root={false,0};world.planes={BspSourcePlane{0,0,0,0,{{{false,0},{true,0}}}}};
    Reject([&]{WorldBoxIterator iterator(world,lo,hi);(void)iterator.NextSector();});
    std::cout<<"BOX cancellation, immutable vertex identity, exceptions, absent trees and invalid topology passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
