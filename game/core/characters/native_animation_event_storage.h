#pragma once

#include "core/characters/animation_string_table_collection.h"
#include "core/base/string_buffer.h"
#include <functional>
#include <optional>

namespace pal4 {

// Native AMF/AMD ownership for one actual 68-byte animation record. Readers
// supply packed-resource bytes; existing game loaders parse and insert them.
class NativeAnimationEventStorage final {
public:
    using Reader = std::function<std::optional<std::vector<std::uint8_t>>(std::string_view)>;
    [[nodiscard]] static bool Load(IStringBufferStorageRuntime& memory,
        std::uint32_t record, const Reader& reader);
    static void ReleaseSidecar(IStringBufferStorageRuntime& memory, std::uint32_t collection);
    [[nodiscard]] static std::vector<AnimationStringTableData> SnapshotSidecar(
        IStringBufferStorageRuntime& memory, std::uint32_t collection);
};
} // namespace pal4
