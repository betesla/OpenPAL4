#pragma once
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/session/game_session.h"
#include "ui/game/slot_list_view.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <ostream>

namespace pal4::sdl_game {
// Original pal4.set stores the zero-based slot and the list offset in design pixels.
inline void RestoreSavePosition(portable::ChapterHost& host,portable::SlotListView& list,int slot) {
    const auto* settings=host.global_settings;
    if(!settings || slot<0 || settings->Word(44)!=static_cast<unsigned>(slot))return;
    const float offset=std::bit_cast<float>(settings->Word(48));
    if(std::isfinite(offset))list.SetScroll(offset);
    list.SetHover(slot%10,true);
}

inline void RememberSavePosition(portable::ChapterHost& host,portable::SlotListView& list,int selected=-1) {
    auto* settings=host.global_settings;
    if(!settings || !list.Presented())return;
    const auto state=list.Snapshot();
    if(state.page<0 || state.page>=10 || state.rows!=10 || !(state.row_height>0) ||
       !std::isfinite(state.scroll))return;
    int row=state.hover;
    // A scrollbar drag can leave the old hover outside the viewport.
    if(row<0 || row>=10 || (row+1)*state.row_height<=state.scroll ||
       row*state.row_height>=state.scroll+state.page_size)
        row=std::clamp(int(std::ceil(state.scroll/state.row_height)),0,9);
    const auto slot=static_cast<unsigned>(selected>=0?selected:state.page*10+row);
    const auto offset=std::bit_cast<std::uint32_t>(state.scroll);
    if(slot>=100 || (settings->Word(44)==slot && settings->Word(48)==offset))return;
    settings->SetWord(44,slot);
    settings->SetWord(48,offset);
    try {if(host.save_global_settings)host.save_global_settings();}
    catch(const std::exception& e){host.trace<<"Could not save slot list position: "<<e.what()<<'\n';}
}
}
