#pragma once
#include "core/effects/scene_render_queue.h"
#include <array>
#include <functional>
#include <span>
#include <vector>

namespace pal4::portable {
enum class SceneQueueRole { primary, geometry, environment };
// Actual frame-local queues for world+268/+300/+284, never a mixed queue.
class SceneFrameQueues {
public:
    SceneRenderQueue& Get(SceneQueueRole);
    bool Empty()const;
    void Clear();
private:
    std::array<SceneRenderQueue,3> queues_;
};
// Render-only view of the creating owner's enabled flag and ordered resources.
// Does not load sequence.xml or simulate texture/animation resource ownership.
class ArenaSequenceRenderList {
public:
    using RenderResource=std::function<void(std::uint32_t)>;
    ArenaSequenceRenderList(bool enabled,std::vector<RenderResource>);
    void Render(std::uint32_t camera)const;
private:
    bool enabled_;
    std::vector<RenderResource> resources_;
};
struct ChapterScenePass {
    bool world_loaded{};
    std::uint32_t camera{};
    std::function<void()> sky,water;
    // Mandatory actual sequence owner; an empty list requires loader evidence.
    const ArenaSequenceRenderList& sequence;
};
// Reuses GameWorldScenePass::Process, including sequence and all queue phases.
void RenderChapterScenePass(const ChapterScenePass&,SceneFrameQueues&);
}
