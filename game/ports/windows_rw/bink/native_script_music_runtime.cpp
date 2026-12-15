#include "core/scripting/native_script_music_runtime.h"

#include "ports/windows_rw/bink/native_miles_music_stream.h"
#include "media/audio/background_music_player.h"

#include <stdexcept>
#include <utility>

static_assert(sizeof(void*) == sizeof(std::uint32_t));

namespace pal4 {

NativeScriptMusicRuntime::NativeScriptMusicRuntime(
    NativeMilesMusicStream& stream, std::string track)
    : stream_(stream), track_(std::move(track)) {}

bool NativeScriptMusicRuntime::Start() {
    const bool opened = stream_.Open(track_);
    player_.sound = opened ? 1u : 0u;
    return opened;
}

std::uint32_t NativeScriptMusicRuntime::BackgroundMusicPlayer() {
    if (shared_player_) return reinterpret_cast<std::uint32_t>(shared_player_);
    return reinterpret_cast<std::uint32_t>(&player_);
}

void NativeScriptMusicRuntime::BindSharedPlayer(pal4::BackgroundMusicPlayer& player,
                                               IBackgroundMusicRuntime& runtime) noexcept {
    shared_player_ = &player;
    shared_runtime_ = &runtime;
}

std::uint8_t NativeScriptMusicRuntime::StopSound(
    const std::uint32_t sound_slot) {
    if (sound_slot != BackgroundMusicPlayer() + 0x30u)
        throw std::invalid_argument("PAL4 background music sound slot");
    if (shared_player_)
        return static_cast<std::uint8_t>(shared_runtime_->StopAudioImmediately(shared_player_->AudioHandle()));
    if (!stream_.Active()) return 0u;
    stream_.Stop();
    player_.sound = 0u;
    return 1u;
}

std::uint8_t NativeScriptMusicRuntime::LoadAndPlay(
    const std::uint32_t player) {
    if (player != BackgroundMusicPlayer())
        throw std::invalid_argument("PAL4 background music player");
    if (shared_player_) return shared_player_->LoadAndPlayTrack(*shared_runtime_);
    const bool playing = stream_.Active() ? stream_.Resume() : Start();
    player_.sound = playing ? 1u : 0u;
    return playing ? 1u : 0u;
}

}  // namespace pal4
