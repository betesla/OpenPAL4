#include "ports/windows_rw/bink/native_miles_digital_driver.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <stdexcept>
#include <cmath>

static_assert(sizeof(void*) == 4u);

namespace pal4 {
namespace {

void* Export(void* library, const char* name) {
    auto* address = GetProcAddress(static_cast<HMODULE>(library), name);
    if (address == nullptr)
        throw std::runtime_error(std::string("Missing Miles export: ") + name);
    return reinterpret_cast<void*>(address);
}

using SetRedistDirectory = void (__stdcall*)(const char*);
using Startup = std::uint32_t (__stdcall*)();
using Shutdown = void (__stdcall*)();
using OpenDriver = void* (__stdcall*)(int, int, int, int);
using CloseDriver = void (__stdcall*)(void*);
using SetMasterVolumeFn = void (__stdcall*)(void*, float);
using MasterVolumeFn = float (__stdcall*)(void*);
using LastErrorFn = const char* (__stdcall*)();

}  // namespace

NativeMilesDigitalDriver::NativeMilesDigitalDriver(
    const std::string& original_root)
    : redist_directory_(original_root + "\\mss\\win32") {
    const auto library_path = original_root + "\\mss32.dll";
    library_ = LoadLibraryExA(library_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (library_ == nullptr)
        throw std::runtime_error("Cannot load original Miles library " + library_path +
                                 " (Win32 error " + std::to_string(GetLastError()) + ")");
    try {
        set_redist_directory_ = Export(library_,
                                        "_AIL_set_redist_directory@4");
        startup_ = Export(library_, "_AIL_startup@0");
        shutdown_ = Export(library_, "_AIL_shutdown@0");
        open_driver_ = Export(library_, "_AIL_open_digital_driver@16");
        close_driver_ = Export(library_, "_AIL_close_digital_driver@4");
        set_master_volume_ = Export(
            library_, "_AIL_set_digital_master_volume_level@8");
        master_volume_ = Export(library_, "_AIL_digital_master_volume_level@4");
        last_error_ = Export(library_, "_AIL_last_error@0");
    } catch (...) {
        FreeLibrary(static_cast<HMODULE>(library_));
        library_ = nullptr;
        throw;
    }
}

NativeMilesDigitalDriver::~NativeMilesDigitalDriver() {
    Close();
    if (library_ != nullptr)
        FreeLibrary(static_cast<HMODULE>(library_));
}

bool NativeMilesDigitalDriver::Open(OpenPolicy policy) {
    if (driver_ != nullptr) return true;
    if (silent_ && policy == OpenPolicy::allow_silent_playback) return true;
    silent_ = false;
    open_error_.clear();
    reinterpret_cast<SetRedistDirectory>(set_redist_directory_)(
        redist_directory_.c_str());
    if (!started_)
        started_ = reinterpret_cast<Startup>(startup_)() != 0u;
    if (started_)
        driver_ = reinterpret_cast<OpenDriver>(open_driver_)(44100, 16, 2, 0);
    if (driver_ == nullptr) {
        auto error = LastError();
        const auto* operation = started_ ? "AIL_open_digital_driver" : "AIL_startup";
        Close();
        open_error_ = std::string(operation) + " failed";
        if (!error.empty()) open_error_ += ": " + error;
        silent_ = policy == OpenPolicy::allow_silent_playback;
        return silent_;
    }
    SetMasterVolume(1.0f);
    return true;
}

void NativeMilesDigitalDriver::SetMasterVolume(const float level) {
    if (driver_ == nullptr || !std::isfinite(level) || level < 0.0f ||
        level > 1.0f)
        throw std::invalid_argument("Miles master volume");
    reinterpret_cast<SetMasterVolumeFn>(set_master_volume_)(driver_, level);
}

float NativeMilesDigitalDriver::MasterVolume() const {
    if (driver_ == nullptr)
        throw std::logic_error("Miles master volume requires an open driver");
    return reinterpret_cast<MasterVolumeFn>(master_volume_)(driver_);
}

void NativeMilesDigitalDriver::Close() {
    silent_ = false;
    if (driver_ != nullptr) {
        reinterpret_cast<CloseDriver>(close_driver_)(driver_);
        driver_ = nullptr;
    }
    if (started_) {
        reinterpret_cast<Shutdown>(shutdown_)();
        started_ = false;
    }
}

std::string NativeMilesDigitalDriver::LastError() const {
    if (!open_error_.empty()) return open_error_;
    const auto* error = reinterpret_cast<LastErrorFn>(last_error_)();
    return error == nullptr ? std::string{} : std::string(error);
}

}  // namespace pal4
