#include "core/characters/native_player_equipment_save_text.h"

namespace pal4 {

std::string NativePlayerEquipmentSaveText::Format(
    const std::int32_t instance_id,
    const std::optional<std::string_view> name) {
    auto text = std::to_string(instance_id);
    if (name) {
        text += ' ';
        text += *name;
    } else {
        text += "...";
    }
    return text;
}

}  // namespace pal4
