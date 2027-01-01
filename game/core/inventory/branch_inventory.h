#pragma once
#include "core/inventory/inventory.h"
#include <array>
#include <cstdint>
#include <map>
#include <utility>

namespace pal4::portable {
// Reclassify only stock records whose keyed definition changed in a private
// branch. Never rewrite a serialized main save or turn a corrupt slot into a
// valid record. RestoreSaveState still validates every ID, slot and sequence.
inline void ProjectInventoryCategories(InventorySaveState& staged,
    const std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>>& moves) {
    if(moves.empty())return;
    std::array<std::uint32_t,5> pending{};
    for(auto& item:staged.records){
        const auto move=moves.find(item.id);
        if(move==moves.end() || item.category!=move->second.first)continue;
        const auto [from,to]=move->second;
        if(from==to)continue;
        if(item.sequence && staged.featured.at(from)==item.sequence){
            if(!pending.at(to))pending.at(to)=item.sequence;
            staged.featured.at(from)=0;
        }
        item.category=to;
    }
    // An incumbent in the target group wins over a migrated favourite.
    for(std::size_t to=0;to<pending.size();++to)
        if(!staged.featured[to])staged.featured[to]=pending[to];
}
} // namespace pal4::portable
