#include "core/combat/combat_matfx_session.h"

#include <exception>
#include <limits>
#include <stdexcept>

namespace pal4::portable {

class CombatMatFxSession::BootRuntime final : public IMatFxScriptBootRuntime {
public:
    explicit BootRuntime(CombatMatFxSession& owner) : owner_(owner) {}

    void PrepareScripts() override {
        if (owner_.scripts_active_ || owner_.effect_started_)
            throw std::logic_error("Combat MatFX scripts already prepared");
        owner_.scripts_active_ = true;
        owner_.services_.PrepareScripts();
    }

    void ExecuteScript(std::string_view path) override {
        if (!owner_.scripts_active_ || owner_.effect_started_ ||
            path != CombatMatFxSession::kOriginalEffectPath)
            throw std::invalid_argument("Combat MatFX original script contract mismatch");
        owner_.effect_started_ = true;
        owner_.services_.ExecuteScript(path);
        if (!owner_.services_.EffectReady())
            throw std::runtime_error("Combat MatFX script did not produce a live effect");
    }

    void CleanupScripts() override {
        if (!owner_.scripts_active_ || !owner_.effect_started_ ||
            !owner_.services_.EffectReady())
            throw std::logic_error("Combat MatFX script cleanup before effect creation");
        owner_.services_.CleanupScripts();
        owner_.scripts_active_ = false;
    }

    std::uint32_t SetupCombatCamera(std::uint32_t owner) override {
        if (owner != owner_.owner_ || owner_.scripts_active_ ||
            !owner_.effect_started_ || !owner_.services_.EffectReady() ||
            camera_ready_)
            throw std::logic_error("Combat MatFX camera setup is out of order");
        const auto result = owner_.services_.SetupCombatCamera(owner);
        camera_ready_ = true;
        return result;
    }

    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        if (!camera_ready_ || address != owner_.owner_ + 68u || value != 0u ||
            owner_word_cleared_)
            throw std::invalid_argument("Combat MatFX owner tail write mismatch");
        owner_.services_.WriteWord(address, value);
        owner_word_cleared_ = true;
    }

private:
    CombatMatFxSession& owner_;

public:
    bool camera_ready_{};
    bool owner_word_cleared_{};
};

CombatMatFxSession::CombatMatFxSession(ICombatMatFxSessionServices& services)
    : services_(services) {}

CombatMatFxSession::~CombatMatFxSession() {
    try { Reset(); } catch (...) {}
}

std::uint32_t CombatMatFxSession::Initialize(std::uint32_t system_owner) {
    if (started_ || ready_ || effect_started_ || scripts_active_ || services_.EffectReady())
        throw std::logic_error("Combat MatFX requires a fresh unloaded session");
    if (!system_owner || system_owner > std::numeric_limits<std::uint32_t>::max() - 68u)
        throw std::invalid_argument("Combat MatFX requires a valid system owner");

    owner_ = system_owner;
    started_ = true;
    BootRuntime runtime(*this);
    try {
        const auto result = MatFxScriptBoot::Initialize(system_owner, runtime);
        if (scripts_active_ || !effect_started_ || !runtime.camera_ready_ ||
            !runtime.owner_word_cleared_ || !services_.EffectReady())
            throw std::runtime_error("Combat MatFX boot did not complete its original contract");
        ready_ = true;
        return result;
    } catch (...) {
        if (scripts_active_) {
            try { services_.CleanupScripts(); } catch (...) {}
            scripts_active_ = false;
        }
        try { services_.ResetEffect(); } catch (...) {}
        owner_ = 0u;
        started_ = effect_started_ = ready_ = false;
        throw;
    }
}

void CombatMatFxSession::Reset() {
    std::exception_ptr failure;
    if (scripts_active_) {
        try { services_.CleanupScripts(); }
        catch (...) { failure = std::current_exception(); }
    }
    if (started_) {
        try { services_.ResetEffect(); }
        catch (...) { if (!failure) failure = std::current_exception(); }
    }
    scripts_active_ = false;
    owner_ = 0u;
    started_ = effect_started_ = ready_ = false;
    if (failure) std::rethrow_exception(failure);
}

CombatMatFxColdRuntimeAdapter::CombatMatFxColdRuntimeAdapter(
    std::uint32_t system_owner, ICombatSystemColdRuntime& platform,
    CombatMatFxSession& matfx)
    : owner_(system_owner), platform_(platform), matfx_(matfx) {
    if (!owner_ || owner_ > std::numeric_limits<std::uint32_t>::max() - 517u)
        throw std::invalid_argument("Combat MatFX cold adapter requires a valid owner");
}

void CombatMatFxColdRuntimeAdapter::WriteByte(std::uint32_t address,
                                             std::uint8_t value) {
    if (address == owner_ + 517u && value == 1u &&
        (!matfx_.Ready() || matfx_.Owner() != owner_))
        throw std::logic_error("Combat cold commit requires the MatFX session");
    platform_.WriteByte(address, value);
}

void CombatMatFxColdRuntimeAdapter::LogInitialization(bool beginning) {
    platform_.LogInitialization(beginning);
}

std::uint32_t CombatMatFxColdRuntimeAdapter::LogInitialized() {
    return platform_.LogInitialized();
}

void CombatMatFxColdRuntimeAdapter::GetSkillSystem() {
    platform_.GetSkillSystem();
}

void CombatMatFxColdRuntimeAdapter::LoadTranslator(std::uint32_t translator,
                                                   std::string_view path) {
    platform_.LoadTranslator(translator, path);
}

std::uint32_t CombatMatFxColdRuntimeAdapter::GetConsole() {
    return platform_.GetConsole();
}

void CombatMatFxColdRuntimeAdapter::SubscribeConsoleEvents(std::uint32_t console) {
    platform_.SubscribeConsoleEvents(console);
}

void CombatMatFxColdRuntimeAdapter::InitializeMatFx(std::uint32_t object) {
    if (object != owner_)
        throw std::invalid_argument("Combat MatFX system owner mismatch");
    (void)matfx_.Initialize(owner_);
}

} // namespace pal4::portable
