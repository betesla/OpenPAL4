#include "core/effects/native_dialog_voice_playback.h"
#include "ports/windows_rw/bink/native_miles_sound_2d_runtime.h"
#include <stdexcept>

namespace pal4 {
NativeDialogVoicePlayback::~NativeDialogVoicePlayback(){Stop();}
std::uint32_t NativeDialogVoicePlayback::Play(std::string_view path){
    constexpr std::string_view prefix="gamedata\\PALSound\\";
    if(!path.starts_with(prefix) || !path.ends_with(".mp3"))
        throw std::invalid_argument("dialogue voice path contract");
    // 5DFB10 assigns the returned handle directly. A failed/missing clip is
    // handle0 and must not prevent the dialogue wait/text from being created.
    handle_=sounds_.PlayNamedSound(path.substr(prefix.size()),1);
    return handle_;
}
void NativeDialogVoicePlayback::Stop() noexcept {
    if(handle_)(void)sounds_.StopSample(handle_);
    handle_=0u;
}
}
