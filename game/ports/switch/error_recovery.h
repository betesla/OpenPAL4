#pragma once
#include "recovery_record.h"
namespace pal4::dev {
// Call before SDL/game owners are constructed. Pre-arms the loader return to
// Dev Launcher; normal game cleanup still runs on ordinary exits.
void InitializeErrorRecovery(const char* version) noexcept;
bool ErrorRecoveryAvailable() noexcept;
void SetRecoveryArtifact(int argc,char** argv) noexcept;
void ShutdownErrorRecovery() noexcept;
// Fatal paths skip game/SDL C++ destruction, which may itself be the failure.
// The loader receives success; the actual failure remains in recovery_path.
[[noreturn]] void ExitAfterError(RecoveryKind,const char* message) noexcept;
}
