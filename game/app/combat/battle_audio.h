#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
namespace pal4::portable {class OpenAlCombatListener;class Sound3dServices;enum class OpenAlDistanceModel;}
namespace pal4::sdl_game {
// Owns the live spatial service and its OpenAL device for one generation.
class ChapterCombatAudio final {
public:
    ChapterCombatAudio(const std::filesystem::path& game_data,std::uint64_t generation,portable::OpenAlDistanceModel);
    ~ChapterCombatAudio();
    ChapterCombatAudio(const ChapterCombatAudio&)=delete;
    ChapterCombatAudio& operator=(const ChapterCombatAudio&)=delete;
    portable::OpenAlCombatListener& Listener() noexcept;
    portable::Sound3dServices& Spatial() noexcept;
    void Pump();
    void Pause(bool paused) noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
