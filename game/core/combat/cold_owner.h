#pragma once

#include "core/combat/combat_system_session.h"
#include "core/combat/combat_matfx_session.h"
#include "core/combat/combat_translation_catalog.h"

#include <filesystem>
#include <functional>
#include <optional>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ChapterCombatSystemOwner;
class CombatSkillSystemOwner;

// Concrete cold composition. The console callback must dispatch the original
// callback entry to a real UI owner. All dependencies outlive this owner.
class ChapterCombatColdOwner final : public ICombatSystemColdRuntime {
public:
    using ConsoleDispatch = std::function<void(std::uint32_t, std::uint32_t, std::uint32_t)>;
    ChapterCombatColdOwner(ChapterCombatSystemOwner&, CombatSkillSystemOwner&,
        NativeScriptEventRouter&, ICombatMatFxSessionServices&,
        std::filesystem::path game_data, ConsoleDispatch);
    ~ChapterCombatColdOwner() override;
    ChapterCombatColdOwner(const ChapterCombatColdOwner&) = delete;
    ChapterCombatColdOwner& operator=(const ChapterCombatColdOwner&) = delete;

    void WriteByte(std::uint32_t, std::uint8_t) override;
    void LogInitialization(bool) override;
    std::uint32_t LogInitialized() override;
    void GetSkillSystem() override;
    void LoadTranslator(std::uint32_t, std::string_view) override;
    std::uint32_t GetConsole() override;
    void SubscribeConsoleEvents(std::uint32_t) override;
    void InitializeMatFx(std::uint32_t) override;
    void UnsubscribeConsoleEvents() noexcept;
    [[nodiscard]] std::uint32_t ConsoleSubscriptionCount() const noexcept;
    [[nodiscard]] bool MatFxReady() const noexcept { return matfx_.Ready(); }
    [[nodiscard]] bool TranslatorLoaded() const noexcept { return translations_.has_value(); }
    [[nodiscard]] bool UsesSkillSystem(const CombatSkillSystemOwner& skill) const noexcept { return &skill_==&skill; }

private:
    ChapterCombatSystemOwner& system_;
    CombatSkillSystemOwner& skill_;
    NativeScriptEventRouter& router_;
    CombatMatFxSession matfx_;
    std::filesystem::path game_data_;
    ConsoleDispatch dispatch_;
    std::optional<CombatTranslationCatalog> translations_;
    std::uint32_t console_{};
};
} // namespace pal4::portable
