#include "../../render/vulkan/scene_lod.h"
#include <limits>
#include <stdexcept>

namespace {
using namespace pal4::vulkan;
void Check(bool ok){if(!ok)throw std::runtime_error("invalid scene LOD transition");}
}
int main(){
    std::array<float,16> m{1,0,0,0, 0,1,0,0, 0,0,1,1, 0,0,-1,0};
    auto project=[&](double z){return ProjectSceneLod({0,0,z},{1,.5,1},m,1280,720);};
    const auto p=project(11);
    Check(p.valid && p.pixels==128.);
    Check(!project(1.5).valid && !project(-5).valid && !ProjectSceneLod({0,0,5},{-1,1,1},m,1280,720).valid);
    SceneLodChoice choice;
    choice.Select(p);Check(choice.singleCoverage);
    choice.Select(project(9));Check(choice.singleCoverage);
    choice.Select(project(8));Check(!choice.singleCoverage);
    choice.Select(project(9));Check(!choice.singleCoverage);
    choice.Select(p);Check(choice.singleCoverage);
    choice.Select(project(.5));Check(!choice.singleCoverage);
    // A non-uniform object transform and a shifted perspective projection
    // cannot produce a footprint smaller than a pair of projected corners.
    m[0]=1.2f;m[4]=.4f;m[12]=2;
    const auto shifted=project(15);
    const double span=640*((2.+1.2+.2)/14.-(2.-1.2-.2)/16.);
    Check(shifted.valid && shifted.pixels>=span);
    m[1]=std::numeric_limits<float>::quiet_NaN();
    Check(!project(11).valid);
}
