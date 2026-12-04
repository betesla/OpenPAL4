#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace pal4::graphics {
// Keep the union published until every insertion succeeds, so retry removes
// both old ties and any ties inserted before an exception.
template<class Members, class Belongs, class Insert>
void ReplaceActorSectorMembership(Members& members,std::vector<std::uint32_t>& tracked,
    std::vector<std::uint32_t> next,Belongs belongs,Insert insert){
    std::sort(next.begin(),next.end());next.erase(std::unique(next.begin(),next.end()),next.end());
    auto possible=tracked;possible.insert(possible.end(),next.begin(),next.end());
    std::sort(possible.begin(),possible.end());possible.erase(std::unique(possible.begin(),possible.end()),possible.end());
    tracked.swap(possible);
    for(auto sector:tracked)std::erase_if(members.at(sector),belongs);
    insert();
    tracked.swap(next);
}
}
