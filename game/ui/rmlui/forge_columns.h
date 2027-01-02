#pragma once
#include "ui/game/control_page_view.h"
#include <array>
#include <span>

namespace pal4::rmlui {
// SmithWindow renders the headings separately. Match the native list fractions
// so the row dividers and the heading spans share the same rounded widths.
inline std::span<const portable::ControlListColumn> ForgeColumns(bool foundry) {
    static const std::array<portable::ControlListColumn,3> products{{
        {"",.5f,{}},{"",.197f,{}},{"",.197f,{}}}};
    static const std::array<portable::ControlListColumn,2> requirements{{
        {"",.5f,{}},{"",.395f,{}}}};
    if(foundry)return products;
    return requirements;
}
}
