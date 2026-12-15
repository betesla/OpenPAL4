#include "ports/windows_rw/bink/native_bink_decoder.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstring>
#include <limits>
#include <stdexcept>

static_assert(sizeof(void*) == 4u);

namespace pal4 {
namespace {

template <class Function>
Function Export(void* library, const char* name) {
    const auto address = GetProcAddress(static_cast<HMODULE>(library), name);
    if (address == nullptr)
        throw std::runtime_error(std::string("Missing Bink export: ") + name);
    return reinterpret_cast<Function>(address);
}

std::uint32_t WordAt(const void* object, const std::size_t offset) {
    std::uint32_t value{};
    std::memcpy(&value, static_cast<const std::uint8_t*>(object) + offset,
                sizeof(value));
    return value;
}

using BinkOpenFn = void* (__stdcall*)(const char*, std::uint32_t);
using BinkCloseFn = void (__stdcall*)(void*);
using BinkDoFrameFn = void (__stdcall*)(void*);
using BinkWaitFn = std::uint32_t (__stdcall*)(void*);
using BinkCopyToBufferFn = void (__stdcall*)(void*, void*, std::uint32_t,
                                             std::uint32_t, std::int32_t,
                                             std::int32_t, std::uint32_t);
using BinkNextFrameFn = void (__stdcall*)(void*);
using BinkGetErrorFn = const char* (__stdcall*)();
using BinkSetSoundSystemFn = std::uint32_t (__stdcall*)(void*, void*);
using BinkSetSoundTrackFn = void (__stdcall*)(std::uint32_t, const std::uint32_t*);
using BinkPauseFn = std::uint32_t (__stdcall*)(void*, std::uint32_t);

constexpr std::uint32_t kBinkSoundTrack = 0x00004000u;
constexpr std::uint32_t kBinkNoSkip = 0x00080000u;

}  // namespace

NativeBinkDecoder::NativeBinkDecoder(const char* dll_path) {
    library_ = LoadLibraryExA(dll_path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (library_ == nullptr)
        throw std::runtime_error("Cannot load original binkw32.dll");
    try {
        open_ = Export<BinkOpenFn>(library_, "_BinkOpen@8");
        close_ = Export<BinkCloseFn>(library_, "_BinkClose@4");
        do_frame_ = Export<BinkDoFrameFn>(library_, "_BinkDoFrame@4");
        wait_ = Export<BinkWaitFn>(library_, "_BinkWait@4");
        copy_to_buffer_ = Export<BinkCopyToBufferFn>(
            library_, "_BinkCopyToBuffer@28");
        next_frame_ = Export<BinkNextFrameFn>(library_, "_BinkNextFrame@4");
        get_error_ = Export<BinkGetErrorFn>(library_, "_BinkGetError@0");
        set_sound_system_ = Export<BinkSetSoundSystemFn>(
            library_, "_BinkSetSoundSystem@8");
        set_sound_track_ = Export<BinkSetSoundTrackFn>(library_, "_BinkSetSoundTrack@8");
        open_miles_ = Export<void*>(library_, "_BinkOpenMiles@4");
        pause_ = Export<BinkPauseFn>(library_, "_BinkPause@8");
    } catch (...) {
        FreeLibrary(static_cast<HMODULE>(library_));
        library_ = nullptr;
        throw;
    }
}

NativeBinkDecoder::~NativeBinkDecoder() {
    Close();
    if (library_ != nullptr)
        FreeLibrary(static_cast<HMODULE>(library_));
}

bool NativeBinkDecoder::OpenFile(const char* path) {
    Close();
    if (path == nullptr) return false;
    auto flags = kBinkNoSkip;
    if (silent_) {
        reinterpret_cast<BinkSetSoundTrackFn>(set_sound_track_)(0u, nullptr);
        flags |= kBinkSoundTrack;
    }
    movie_ = reinterpret_cast<BinkOpenFn>(open_)(path, flags);
    return movie_ != nullptr;
}

bool NativeBinkDecoder::ConfigureMilesSound(void* digital_driver) {
    silent_ = false;
    return digital_driver != nullptr &&
           reinterpret_cast<BinkSetSoundSystemFn>(set_sound_system_)(
               open_miles_, digital_driver) != 0u;
}

void NativeBinkDecoder::Close() {
    if (movie_ == nullptr) return;
    reinterpret_cast<BinkCloseFn>(close_)(movie_);
    movie_ = nullptr;
}

NativeBinkFrameInfo NativeBinkDecoder::FrameInfo() const {
    if (movie_ == nullptr) return {};
    return {WordAt(movie_, 0u), WordAt(movie_, 4u),
            WordAt(movie_, 8u), WordAt(movie_, 12u)};
}

bool NativeBinkDecoder::WaitForFrame() const {
    return movie_ != nullptr &&
           reinterpret_cast<BinkWaitFn>(wait_)(movie_) == 1u;
}

bool NativeBinkDecoder::DecodeFrame(
    const std::span<std::uint8_t> bgra_pixels) {
    const auto info = FrameInfo();
    if (info.width == 0u || info.height == 0u ||
        info.width > std::numeric_limits<std::uint32_t>::max() / 4u)
        return false;
    const auto stride = info.width * 4u;
    if (info.height > bgra_pixels.size() / stride)
        return false;
    reinterpret_cast<BinkDoFrameFn>(do_frame_)(movie_);
    reinterpret_cast<BinkCopyToBufferFn>(copy_to_buffer_)(
        movie_, bgra_pixels.data(), stride, info.width, 0, 0,
        0x80000003u);
    return true;
}

bool NativeBinkDecoder::NextFrame() {
    const auto info = FrameInfo();
    if (info.frame_number == 0u || info.frame_number >= info.frame_count)
        return false;
    reinterpret_cast<BinkNextFrameFn>(next_frame_)(movie_);
    return true;
}

std::string NativeBinkDecoder::LastError() const {
    const auto* error = reinterpret_cast<BinkGetErrorFn>(get_error_)();
    return error == nullptr ? std::string{} : std::string(error);
}

bool NativeBinkDecoder::SetPaused(bool paused) {
    return movie_ && (reinterpret_cast<BinkPauseFn>(pause_)(movie_, paused ? 1u : 0u) != 0u) == paused;
}

}  // namespace pal4
