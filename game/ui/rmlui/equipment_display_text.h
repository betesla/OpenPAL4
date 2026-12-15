#pragma once

#include "core/base/gbk.h"
#include "ui/game/dialog_layout.h"
#include <stdexcept>

namespace pal4::rmlui {

// Equipment snapshots preserve original CP936 and newer UTF-8 names.
// Normalize only for display, never in the stored item record.
inline std::string EquipmentDisplayText(std::string_view value) {
    try {
        (void)portable::DecodeDialogUtf8(value);
        return std::string(value);
    } catch (const std::invalid_argument&) {
        return portable::DecodeGbk(value);
    }
}

}  // namespace pal4::rmlui
