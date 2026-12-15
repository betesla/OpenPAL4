#pragma once
#include "core/resources/original_database.h"
#include <stdexcept>

namespace pal4::portable {
class DatabaseRecordError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Keep the binary framing checks for every table, but leave the title-only
// Introduction records to the full reader used by the cast and about pages.
OriginalDatabaseCatalogs ReadGameplayDatabase(std::span<const std::uint8_t> bytes);
OriginalDatabaseCatalogs ReadGameplayDatabasePackage(const std::filesystem::path& game_data);
}
