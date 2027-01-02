#include "../../render/vulkan/bsp_sector_visibility.h"
#include "../../render/vulkan/bsp_backdrop_bounds.h"
#include <limits>
#include <array>
#include <stdexcept>
#include <iostream>
using namespace pal4::vulkan;
namespace {
void CheckSkyDepth(){
 BspBackdropBounds bounds;
 std::array<float,16> vp{};vp[10]=1;vp[15]=1;
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("empty sky bounds");
 bounds.Include({-4,0,.5f});bounds.Include({1,0,.6f});
 if(!bounds.InFrontOfSky(vp))throw std::runtime_error("safe BSP before sky");
 vp[2]=-.1f;
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("sky failed negative support corner");
 vp[2]=0;vp[14]=.39998f;
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("sky depth guard band");
 vp[14]=-.5f;vp[11]=1;vp[15]=0;
 if(!bounds.InFrontOfSky(vp))throw std::runtime_error("perspective sky depth");
 vp[14]=0;
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("sky remains behind far plane");
 vp[14]=std::numeric_limits<float>::quiet_NaN();
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("sky with nonfinite projection");
 vp[14]=-.5f;bounds.Include({0,std::numeric_limits<float>::infinity(),0});
 if(bounds.InFrontOfSky(vp))throw std::runtime_error("sky with nonfinite world");
}
}
int main(){
 CheckSkyDepth();
 pal4::portable::BspWorldSource source;source.sectors.resize(3);
 source.sectors[0].firstDraw=0;source.sectors[0].drawCount=2;
 source.sectors[1].firstDraw=2;source.sectors[1].drawCount=1;
 source.sectors[2].firstDraw=3;source.sectors[2].drawCount=2;
 std::vector<std::uint8_t> claimed;
 if(!ClaimBspDraws(source,6,claimed))throw std::runtime_error("valid sector ranges rejected");
 const std::array<std::uint32_t,2> visible{2,0};
 const auto selected=SelectBspDraws(source,claimed,visible);
 if(selected!=std::vector<std::uint8_t>({1,1,0,1,1,1}))throw std::runtime_error("visible sector mask or unmapped draw changed");
 BspVisibilityCache cache;BspVisibilityKey key{};unsigned calls=0;
 auto query=[&]{++calls;return std::vector<std::uint32_t>{2,0};};
 if(cache.Resolve(key,source,claimed,query)!=selected || cache.VisibleCount()!=2 || calls!=1)
  throw std::runtime_error("initial visibility cache result differs");
 if(cache.Resolve(key,source,claimed,query)!=selected || calls!=1)
  throw std::runtime_error("unchanged camera did not reuse visibility");
 // Every input component matters, including eye ordering, AABB and planes.
 for(std::size_t i=0;i<key.size();++i){++key[i];(void)cache.Resolve(key,source,claimed,query);}
 if(calls!=1+key.size())throw std::runtime_error("changed camera reused stale visibility");
 ++key[0];
 const auto changed=cache.Resolve(key,source,claimed,[&]{++calls;return std::vector<std::uint32_t>{1};});
 if(changed!=std::vector<std::uint8_t>({0,0,1,0,0,1}) || cache.VisibleCount()!=1)
  throw std::runtime_error("changed visibility or unmapped draw was lost");
 source.sectors[1].firstDraw=1;
 if(ClaimBspDraws(source,6,claimed))throw std::runtime_error("overlap accepted");
 source.sectors[1].firstDraw=6;source.sectors[1].drawCount=1;
 if(ClaimBspDraws(source,6,claimed))throw std::runtime_error("out-of-range sector accepted");
 std::cout<<"BSP sector draw selection passed\n";
}
