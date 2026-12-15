#pragma once
#include "core/characters/player_display_settings.h"
#include <functional>
#include <string>
#include <vector>

namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {
// Adapts the shared settings draft to the SDL game's live, persisted owners.
// Audio callback applies both normalized mixer levels to all live channels.
class VulkanPlayerOptions final {
public:
    using ApplyAudio = std::function<void(float music,float sound)>;
    explicit VulkanPlayerOptions(portable::ChapterHost&,ApplyAudio audio={},std::string controller_backend={});
    std::vector<portable::PlayerSettingOption> Read() const;
    void Apply(const std::vector<portable::PlayerSettingOption>&);
private:
    portable::ChapterHost& host_;
    ApplyAudio audio_;
    std::string controller_backend_;
};
}
