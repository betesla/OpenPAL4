#include "render/librw/librw_combat_matfx.h"
#include "render/librw/librw_render_backend.h"
#include "core/combat/combat_camera_provider.h"
#include "core/objects/object_memory.h"
#include <limits>
#include <stdexcept>

namespace pal4::graphics {
LibrwCombatMatFxServices::LibrwCombatMatFxServices(
    portable::RenderBackend& backend, portable::CombatCameraProvider& camera,
    portable::ObjectMemory& memory, std::uint32_t owner)
    : backend_(backend), camera_(camera), memory_(memory), owner_(owner) {
    if (!owner || owner > std::numeric_limits<std::uint32_t>::max() - 68u)
        throw std::invalid_argument("MatFX requires a valid combat owner");
}
void LibrwCombatMatFxServices::PrepareScripts() {
    if (prepared_ || pipeline_) throw std::logic_error("MatFX already prepared");
    prepared_ = true;
}
void LibrwCombatMatFxServices::ExecuteScript(std::string_view path) {
    if (!prepared_ || pipeline_ || path != portable::CombatMatFxSession::kOriginalEffectPath)
        throw std::logic_error("invalid librw MatFX load");
    pipeline_ = AcquireLibrwMatFxPipeline(backend_);
}
void LibrwCombatMatFxServices::CleanupScripts() {
    if (!prepared_) throw std::logic_error("MatFX scope is not prepared");
    prepared_ = false;
}
std::uint32_t LibrwCombatMatFxServices::SetupCombatCamera(std::uint32_t owner) {
    if (owner != owner_ || prepared_ || !pipeline_)
        throw std::logic_error("invalid CombatCamera setup");
    return camera_.Setup();
}
void LibrwCombatMatFxServices::WriteWord(std::uint32_t address, std::uint32_t value) {
    if (address != owner_ + 68u || value != 0u || !pipeline_ || prepared_)
        throw std::logic_error("invalid combat MatFX owner write");
    memory_.WriteDword(address, value);
}
bool LibrwCombatMatFxServices::EffectReady() const noexcept { return bool(pipeline_); }
void LibrwCombatMatFxServices::ResetEffect() { pipeline_.reset(); }
}
