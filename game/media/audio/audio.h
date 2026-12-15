#pragma once
#include "media/media.h"
#include "media/audio/sound.h"
#include <cstdint>
#include <memory>
#include <functional>
#include <optional>
#include <array>
#include <iosfwd>

namespace pal4::sdl_game {
// Callbacks are borrowed from the application and must outlive the mixer.
struct AudioBindings {
    std::optional<std::array<float,2>> levels;
    std::ostream* trace{};
    std::function<portable::SoundServices*()> sound_owner;
    std::function<std::uint64_t()> sound_generation;
    std::function<std::uint64_t()> music_generation;
    std::function<void(std::uint64_t,std::uint64_t)> music_finished;
};
// 音乐和音效共享一个SDL输出；只在游戏线程投递脚本事件。
class Audio {
public:
    explicit Audio(AudioBindings);
    ~Audio();
    void PlayMusic(std::vector<std::uint8_t> bytes,const portable::MusicPlayback&);
    void PlayMusic(std::vector<std::uint8_t> bytes,const portable::MusicPlayback&,std::uint64_t operation);
    bool MusicPlaying() const;
    portable::MusicBookmark CaptureFieldMusic() const;
    bool ApplyScriptMusicStop(std::uint64_t target_operation,std::uint32_t mode,
                              float seconds,std::uint32_t threshold_bits);
    void PauseMusic(bool);
    void PlaySound(const portable::SoundCommand&);
    void StopSound(std::uint32_t handle);
    void PauseSound(std::uint32_t handle,bool paused);
    void Poll();
    void Pause(bool);
    void MuteForMovie(bool) noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
