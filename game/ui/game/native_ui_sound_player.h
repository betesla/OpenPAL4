#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <windows.h>

namespace pal4 {
// Actual game SoundPlayer image and retained event map. The DLL and playback
// endpoint outlive Close; this owner restores the previous WindowManager sink.
class NativeUiSoundPlayer final {
public:
    using Playback=std::function<void(std::string_view,std::uint8_t)>;
    NativeUiSoundPlayer(HMODULE,Playback);
    ~NativeUiSoundPlayer();
    NativeUiSoundPlayer(const NativeUiSoundPlayer&)=delete;
    NativeUiSoundPlayer& operator=(const NativeUiSoundPlayer&)=delete;
    void Close();
    void RethrowCallbackError();
    std::uint32_t Address() const noexcept;
    std::size_t OutstandingAllocations() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4
