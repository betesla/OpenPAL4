#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace pal4::portable {
struct OriginalDatabaseCatalogs;
// Numeric records retain the original table order and bit-exact float values.
class CombatAiCatalog final {
public:
    explicit CombatAiCatalog(const OriginalDatabaseCatalogs&);
    [[nodiscard]] const std::vector<std::array<std::uint32_t,14>>& Configs() const noexcept {return configs_;}
    [[nodiscard]] const std::vector<std::array<std::uint32_t,17>>& Properties() const noexcept {return properties_;}
private:
    std::vector<std::array<std::uint32_t,14>> configs_;
    std::vector<std::array<std::uint32_t,17>> properties_;
};
}
