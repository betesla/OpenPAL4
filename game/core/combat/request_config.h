#pragma once

#include "core/combat/runtime.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace pal4::portable {

// Accesses the state-owned request used by CombatSystemStart and invokes the
// shared CombatMonsterCreation algorithm against an actual actor factory.
class ChapterCombatRequestConfig final {
public:
    using CreateMonster = std::function<void(std::int32_t, std::uint32_t, std::int32_t)>;
    explicit ChapterCombatRequestConfig(ChapterCombatRuntime& runtime);
    [[nodiscard]] std::int32_t ChildCount(std::uint32_t config) const;
    [[nodiscard]] std::optional<std::string> FindAttributeString(
        std::uint32_t config, std::string_view key) const;
    [[nodiscard]] std::int32_t GetConfigInt(std::uint32_t config,
        std::string_view key, std::int32_t fallback) const;
    void CreateMonsters(std::uint32_t config, std::int32_t count,
                        const CreateMonster& create) const;
private:
    ChapterCombatRuntime& runtime_;
};
}
