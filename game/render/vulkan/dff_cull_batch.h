#pragma once
#include "native_dff_frustum.h"
#include <vector>
#include <string_view>

namespace pal4::vulkan {
// Completely detached from RenderWare: the caller freezes these values on
// the render thread and owns the returned hints until they can be applied.
// An unset switch defaults on for general platforms; an explicit zero disables it.
inline bool DffCullWorkerEnabled(const char* value, bool defaultEnabled) noexcept {
    return value ? std::string_view(value) == "1" : defaultEnabled;
}
struct DffCullBatchItem { DffWorldBox box; DffMatrix matrix; std::uint8_t hint{6}; bool eligible{}; };
struct DffCullBatchResult { std::uint8_t hint{6}; bool culled{}; };
inline std::vector<DffCullBatchResult> ComputeDffCullBatch(
    const std::vector<DffCullBatchItem>& items,const DffValidatedFrustum& frustum){
    std::vector<DffCullBatchResult> results;results.reserve(items.size());
    for(const auto& item:items){auto hint=item.hint;const bool culled=item.eligible && DffOutsideFrustum(item.box,item.matrix,frustum,&hint);results.push_back({hint,culled});}
    return results;
}
}
