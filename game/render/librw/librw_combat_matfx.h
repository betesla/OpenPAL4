#pragma once

#include "core/combat/combat_matfx_session.h"
#include <memory>

namespace pal4::portable {
class CombatCameraProvider;
class ObjectMemory;
class RenderBackend;
}

namespace pal4::graphics {

// All borrowed owners must outlive this service and its CombatMatFxSession.
// Reset the session on the current graphics context before retiring it.
class LibrwCombatMatFxServices final : public portable::ICombatMatFxSessionServices {
public:
    LibrwCombatMatFxServices(portable::RenderBackend&, portable::CombatCameraProvider&,
                             portable::ObjectMemory&, std::uint32_t owner);
    void PrepareScripts() override;
    void ExecuteScript(std::string_view) override;
    void CleanupScripts() override;
    std::uint32_t SetupCombatCamera(std::uint32_t) override;
    void WriteWord(std::uint32_t, std::uint32_t) override;
    bool EffectReady() const noexcept override;
    void ResetEffect() override;
private:
    portable::RenderBackend& backend_;
    portable::CombatCameraProvider& camera_;
    portable::ObjectMemory& memory_;
    std::uint32_t owner_;
    bool prepared_{};
    std::shared_ptr<void> pipeline_;
};
}
