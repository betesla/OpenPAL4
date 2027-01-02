#pragma once

#include "media/audio/audio_stream.h"

#include <SDL_mixer.h>
#include <cstdint>
#include <functional>

namespace pal4::sdl_game {
class SwitchMusicClock;

// Adapts one SDL_mixer music owner to the shared PAL4 stream update contract.
class MusicStream final : private pal4::IAudioStreamUpdateRuntime {
public:
    using Completion = std::function<void(std::uint64_t)>;

    MusicStream(Mix_Music* music, std::uint64_t operation, bool loop,
                bool on_script_finish, Completion completion);
    ~MusicStream() override;
    MusicStream(const MusicStream&) = delete;
    MusicStream& operator=(const MusicStream&) = delete;

    [[nodiscard]] bool Owns(std::uint64_t operation) const;
    [[nodiscard]] bool Playing() const;
    [[nodiscard]] std::uint32_t LoopPositionMs() const;
    [[nodiscard]] std::uint64_t Operation() const;
    [[nodiscard]] bool SetRemainingThreshold(std::uint32_t bits);
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
    void UsePlaybackClock(const SwitchMusicClock& clock){clock_=&clock;}
#endif
    void FadeOut(float seconds);
    void StopImmediately();
    void Update(float seconds);

private:
    void InitializePath(pal4::AudioStreamState&) override;
    [[nodiscard]] std::uint32_t CleanupPath(pal4::AudioStreamState&) override;
    void CloseMilesStream(std::uint32_t stream) override;
    [[nodiscard]] std::uint32_t InvokeCallback(
        std::uint32_t callback, std::uint32_t parent) override;
    [[nodiscard]] std::uint32_t CloseTempFile(std::uint32_t file) override;
    [[nodiscard]] std::uint32_t StreamStatus(std::uint32_t stream) override;
    void StreamMilliseconds(std::uint32_t stream, std::uint32_t& total,
                            std::uint32_t& current) override;
    [[nodiscard]] bool ReadMilliseconds(std::uint32_t& total,
                                        std::uint32_t& current) const;
    [[nodiscard]] float MasterVolume() override;
    [[nodiscard]] std::uint32_t SetStreamVolume(
        std::uint32_t stream, std::uint32_t left_bits,
        std::uint32_t right_bits) override;
    void ReadStreamVolume(std::uint32_t stream, std::uint32_t& left_bits,
                          std::uint32_t& right_bits) override;

    void RestoreFadeVolume() noexcept;
    int volume_before_fade_{-1};
    int last_fade_volume_{-1};
    Mix_Music* music_{}; // borrowed from Audio; freed only after this adapter.
    std::uint64_t operation_{};
    std::uint32_t stream_token_{};
    bool loop_{};
    Completion completion_;
    pal4::AudioStreamState state_{};
    std::uint32_t sampled_total_ms_{};
    std::uint32_t sampled_current_ms_{};
    bool position_sample_ready_{};
#if defined(__SWITCH__) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
    const SwitchMusicClock* clock_{}; // owned by Audio, outlives this stream
#endif
};

} // namespace pal4::sdl_game
