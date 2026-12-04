#include "core/scene/geometry_alpha.h"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
int main()try{
    const auto check=[](bool value){if(!value)throw std::runtime_error("original geometry alpha predicate mismatch");};
    const std::array<std::uint32_t,2> colors{0xffffffffu,0x00ffffffu};
    std::array<GeometryAlphaMaterial,2> materials{{{0xffffffffu,{}},{0xffffffffu,{}}}};
    check(!OriginalGeometryHasAlpha(0,colors,materials));
    check(OriginalGeometryHasAlpha(8,colors,materials));
    check(!OriginalGeometryHasAlpha(8,{},materials));
    materials[1].rgba=0x7fffffffu;check(OriginalGeometryHasAlpha(0,{},materials));
    materials[1].rgba=0xffffffffu;materials[1].texture_alpha=true;
    check(OriginalGeometryHasAlpha(0,{},materials));
    materials[1].texture_alpha=false;check(!OriginalGeometryHasAlpha(0,{},materials));
    materials[0].texture_alpha=true;check(OriginalGeometryHasAlpha(0,{},materials));
    check(!OriginalGeometryHasAlpha(0,{},{}));
    std::cout<<"shared8449 prelit flag, unused material, texture facts, empty slots and reset passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
