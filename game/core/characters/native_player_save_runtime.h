#pragma once

#include "core/saves/native_game_save_archive_buffer.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/characters/player_save_document_serializer.h"

#include <cstdint>
#include <span>

namespace pal4 {

class NativeInventorySession;

class NativePlayerSaveRuntime final {
public:
    using ValueResolver = PlayerSaveValueResolver;

    explicit NativePlayerSaveRuntime(NativeGameSaveArchiveBuffer& archive)
        : archive_(archive) {}

    [[nodiscard]] bool Serialize(const ValueResolver& resolve,
                                 std::span<const std::int32_t> forbidden_skills);
    [[nodiscard]] bool SerializeSlot(std::uint32_t player_slot,
                                     NativeInventorySession& inventory);

private:
    NativeGameSaveArchiveBuffer& archive_;
};

}  // namespace pal4
