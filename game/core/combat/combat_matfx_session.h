#pragma once

#include "core/combat/combat_system_session.h"
#include "core/combat/recovered_combat_entries.h"

#include <cstdint>
#include <string_view>

namespace pal4::portable {

// The backend owns the platform effect session and actual CombatCamera. It may
// execute the original script or bind a verified platform equivalent for that
// exact source; EffectReady must represent a real owned effect/lease. ResetEffect
// must also retire partial loads after exceptions.
class ICombatMatFxSessionServices : public IMatFxScriptBootRuntime {
public:
    ~ICombatMatFxSessionServices() override = default;
    [[nodiscard]] virtual bool EffectReady() const noexcept = 0;
    virtual void ResetEffect() = 0;
};

// Owns one successful original MatFX boot against a concrete backend. It
// reuses MatFxScriptBoot for script, camera, and owner+68 ordering.
class CombatMatFxSession final {
public:
    explicit CombatMatFxSession(ICombatMatFxSessionServices&);
    ~CombatMatFxSession();
    CombatMatFxSession(const CombatMatFxSession&) = delete;
    CombatMatFxSession& operator=(const CombatMatFxSession&) = delete;

    [[nodiscard]] std::uint32_t Initialize(std::uint32_t system_owner);
    void Reset();
    [[nodiscard]] bool Ready() const noexcept { return ready_; }
    [[nodiscard]] std::uint32_t Owner() const noexcept { return ready_ ? owner_ : 0u; }

    static constexpr std::string_view kOriginalEffectPath =
        "gamedata\\MatFX\\Shader\\ltMap.fx";

private:
    class BootRuntime;
    ICombatMatFxSessionServices& services_;
    std::uint32_t owner_{};
    bool started_{};
    bool ready_{};
    bool effect_started_{};
    bool scripts_active_{};
};

// Routes the shared cold initializer's MatFX step through the owned session
// and prevents byte+517 from committing unless the real effect/camera boot
// completed for the same system owner.
class CombatMatFxColdRuntimeAdapter final : public ICombatSystemColdRuntime {
public:
    CombatMatFxColdRuntimeAdapter(std::uint32_t system_owner,
                                  ICombatSystemColdRuntime& platform,
                                  CombatMatFxSession& matfx);

    void WriteByte(std::uint32_t address, std::uint8_t value) override;
    void LogInitialization(bool beginning) override;
    [[nodiscard]] std::uint32_t LogInitialized() override;
    void GetSkillSystem() override;
    void LoadTranslator(std::uint32_t translator,
                        std::string_view path) override;
    [[nodiscard]] std::uint32_t GetConsole() override;
    void SubscribeConsoleEvents(std::uint32_t console) override;
    void InitializeMatFx(std::uint32_t object) override;

private:
    std::uint32_t owner_;
    ICombatSystemColdRuntime& platform_;
    CombatMatFxSession& matfx_;
};

} // namespace pal4::portable
