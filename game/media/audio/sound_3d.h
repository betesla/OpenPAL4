#pragma once
#include "media/audio/sound_asset.h"
#include <optional>
#include <string>
#include <array>
#include <memory>

namespace pal4::portable {
enum class Sound3dCommandKind { play, suspend, resume, stop, position };
struct Sound3dCommand {
    Sound3dCommandKind kind{};
    std::uint64_t generation{};
    std::uint32_t handle{}, loops{};
    std::string member;
    std::array<float,3> position{};
    float max_distance{}, min_distance{};
    std::vector<std::uint8_t> bytes;
};

// Platform command consumer owns spatialization. Distances are the original
// Miles arguments; no portable attenuation curve is inferred here.
class Sound3dServices final {
public:
    Sound3dServices(std::uint64_t generation, SoundReader read);
    ~Sound3dServices();
    Sound3dServices(const Sound3dServices&)=delete;
    Sound3dServices& operator=(const Sound3dServices&)=delete;
    std::uint32_t Play(std::string_view path, const std::array<float,3>& position,
                       std::uint32_t loops, float max_distance, float min_distance);
    bool Suspend(std::uint32_t handle);
    bool Resume(std::uint32_t handle);
    bool Stop(std::uint32_t handle);
    bool SetPosition(std::uint32_t handle, const std::array<float,3>& position);
    bool Exists(std::uint32_t handle) const noexcept;
    bool IsPlaying(std::uint32_t handle) const noexcept;
    std::optional<Sound3dCommand> TakeCommand();
    bool Event(std::uint64_t generation, std::uint32_t handle, std::string_view event);
private:
    struct Impl; std::unique_ptr<Impl> impl_;
};
}
