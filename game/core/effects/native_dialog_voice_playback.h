#pragma once
#include <cstdint>
#include <string_view>

namespace pal4 {
class NativeMilesSound2dRuntime;

// Application-wide palScriptExe voice handle. All script contexts share this
// owner; dialogue close stops it, while typing completion/page changes do not.
// The borrowed sample runtime must outlive this object.
class NativeDialogVoicePlayback final {
public:
    explicit NativeDialogVoicePlayback(NativeMilesSound2dRuntime& sounds):sounds_(sounds){}
    ~NativeDialogVoicePlayback();
    NativeDialogVoicePlayback(const NativeDialogVoicePlayback&)=delete;
    NativeDialogVoicePlayback& operator=(const NativeDialogVoicePlayback&)=delete;
    std::uint32_t Play(std::string_view path);
    void Stop() noexcept;
    std::uint32_t Handle() const noexcept {return handle_;}
private:
    NativeMilesSound2dRuntime& sounds_;
    std::uint32_t handle_{};
};
}
