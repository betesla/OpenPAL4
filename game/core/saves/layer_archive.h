#pragma once
#include "../../../shared/saves/layer_archive.h"

namespace pal4::portable {
inline bool HasSaveLayers(const SaveLayers& state) {
    return !state.layers.empty() || !state.lineage.empty() || !state.snapshot.empty() ||
           !state.parent.empty() || !state.lock.empty() || state.world!="pal4.base";
}

// Branch only from the loaded in-memory state, never from the destination.
// The caller adopts the returned head after successful publication.
inline SaveLayers AdvanceSaveLayers(const SaveLayers& current, std::string id) {
    auto next=current;
    if(id.empty() || id==current.snapshot || id==current.parent)
        throw std::invalid_argument("new save snapshot ID required");
    if(next.lineage.empty())next.lineage=id;
    next.parent=next.snapshot;
    next.snapshot=std::move(id);
    return next;
}
} // namespace pal4::portable
