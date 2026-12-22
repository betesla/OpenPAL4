#include "../../render/vulkan/dff_cull_batch.h"
#include <random>
#include <stdexcept>
using namespace pal4::vulkan;
int main(){
    if (!DffCullWorkerEnabled(nullptr, true) || DffCullWorkerEnabled(nullptr, false) ||
        DffCullWorkerEnabled("0", true) || !DffCullWorkerEnabled("1", false) ||
        DffCullWorkerEnabled("invalid", true))
        throw std::runtime_error("worker switch default or override");
    const std::array<DffFrustumPlane,6> planes{{{{1,0,0},1},{{-1,0,0},1},{{0,1,0},1},{{0,-1,0},1},{{0,0,1},1},{{0,0,-1},1}}};
    const DffValidatedFrustum frustum(planes);
    std::mt19937 rng(7301);std::uniform_real_distribution<double> dist(-100,100);
    std::vector<DffCullBatchItem> items;
    for(unsigned i=0;i<4000;++i){
        DffBounds b{{-1,-1,-1},{1,1,1},true};
        DffMatrix m{{{1,0,0},{0,1,0},{0,0,1},{dist(rng),dist(rng),dist(rng)}}};
        items.push_back({PrepareDffWorldBox(b,m),m,static_cast<std::uint8_t>(i%8),i%7!=0});
    }
    items.push_back({{}, {}, 6, true});
    const auto result=ComputeDffCullBatch(items,frustum);
    if(result.size()!=items.size())throw std::runtime_error("batch result count");
    for(std::size_t i=0;i<items.size();++i){auto hint=items[i].hint;const bool expected=items[i].eligible && DffOutsideFrustum(items[i].box,items[i].matrix,frustum,&hint);if(result[i].culled!=expected || result[i].hint!=hint)throw std::runtime_error("batch changed culling result or hint");}
}
