#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
namespace pal4::portable {
void SceneAudioFocus(bool focused);
class SceneAudio {
public:
    SceneAudio();~SceneAudio();
    SceneAudio(const SceneAudio&)=delete;SceneAudio& operator=(const SceneAudio&)=delete;
    bool start(std::string_view logical);
    std::optional<std::uint64_t> milliseconds();
    bool pause(bool paused);
    // Per-scene gain, independent of the persistent field-music bus.
    bool gain(unsigned percent);
    bool seek(std::uint64_t milliseconds);
    void stop() noexcept;
private:
    friend void SceneAudioFocus(bool focused);
    bool transport(bool paused);
    struct State;std::unique_ptr<State> state_;
};
}
