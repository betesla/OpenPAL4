#pragma once

#include "core/resources/binary_xml_config.h"
#include "core/saves/native_game_save_archive_buffer.h"
#include "core/characters/native_player_basic_field_schema.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace pal4 {

using PlayerSaveValueResolver = std::function<
    std::optional<BinaryXmlAttribute::Value>(const NativePlayerBasicField&)>;

class PlayerBasicSaveDocumentSerializer final {
public:
    [[nodiscard]] static bool Serialize(
        NativeGameSaveArchiveBuffer& archive,
        const PlayerSaveValueResolver& resolve);
};

class PlayerSaveDocumentSerializer final {
public:
    [[nodiscard]] static bool Serialize(
        NativeGameSaveArchiveBuffer& archive,
        const PlayerSaveValueResolver& resolve,
        std::span<const std::int32_t> forbidden_skills);
};

}  // namespace pal4
