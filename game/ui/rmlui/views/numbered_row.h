#pragma once
#include "ui/game/numbered_row_render.h"
#include <functional>

namespace pal4::rmlui {
using RowImageUri=std::function<std::string(std::uint32_t)>;
using RowTextCodec=std::function<std::string(std::string_view)>;
// Content for a single original save card. The list owns focus, scrolling and
// pointer dispatch; this renderer does not read files or mutate game state.
std::string NumberedRowMarkup(const NumberedRowData&,float width,float height,
    INumberedListRenderDataRuntime&,const RowImageUri&,const RowTextCodec&);
}
