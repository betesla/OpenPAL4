#include "../../render/vulkan/atomic_clip_visibility.h"
#include <limits>
#include <cstdlib>
#define CHECK(x) do {if(!(x)) return EXIT_FAILURE;} while(false)
using namespace pal4::vulkan;
int main(){
 const std::array<float,16> m={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 std::array<AtomicVertex,2> v{}; v[0].position={2,0,.5f};v[1].position={3,0,.5f};
 CHECK(AtomicOutsideClip(v,m));
 // A CPU-skinned vertex crosses the side and then the near plane.
 v[1].position={.5f,0,.5f};CHECK(!AtomicOutsideClip(v,m));
 v[0].position={0,0,-1};v[1].position={0,0,-.5f};CHECK(AtomicOutsideClip(v,m));
 v[1].position[2]=0;CHECK(!AtomicOutsideClip(v,m));
 v[0].position[0]=std::numeric_limits<float>::quiet_NaN();CHECK(!AtomicOutsideClip(v,m));
}
