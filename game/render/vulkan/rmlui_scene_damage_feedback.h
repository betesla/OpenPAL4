#pragma once

#include <memory>
#include <string>
#include "ui/game/dialog_assets.h"

namespace pal4::portable { struct ChapterHost; class IChapterDamageFeedback; }
namespace pal4::vulkan {
class SdlPlayerPlatform;

// Binds the four original Scene player animation queues and their live camera
// projection to the chapter. The chapter and graphics platform outlive it.
std::unique_ptr<portable::IChapterDamageFeedback> CreateRmlSceneDamageFeedback(
    portable::ChapterHost&,SdlPlayerPlatform&,std::string assets,portable::UiReader);
}
