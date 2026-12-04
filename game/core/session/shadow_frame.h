#pragma once
#include "core/base/fog_config.h"
#include "core/effects/portable_shadow_camera.h"
#include <functional>
#include <optional>
namespace pal4::portable {
enum class ChapterShadowStage { before_world,after_scene };
struct ChapterShadowCollections {
    std::function<void(std::uint32_t)> players,npcs;
};
struct ChapterShadowFrameStats {
    unsigned before_world{},after_scene{},player_visits{},npc_visits{},projected_actors{};
    ShadowProjectionStats projection;
};
// Borrowed actual scene metadata, actual camera and collection consumers.
// Does not begin/end the GPU frame or apply scene fog. after_scene belongs
// after the scene render-state clear, before effects and GPU presentation.
void RenderChapterShadows(ChapterShadowStage,std::uint32_t camera,
    const std::optional<pal4::FogConfigState>&,const ChapterShadowCollections&);
}
