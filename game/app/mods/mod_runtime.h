#pragma once
#include <memory>
#include <string>
namespace pal4::mods {
// Game-thread application lease. Null means no MOD root was selected.
// Releasing the last lease withdraws resources and stops all package VMs.
[[nodiscard]] std::shared_ptr<void> AcquireModRuntime();
// Non-owning game-thread check. Never loads an engine or re-reads environment.
[[nodiscard]] bool HasModRuntime() noexcept;
[[nodiscard]] std::string SaveProfileKey();
}
