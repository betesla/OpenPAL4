#pragma once
#include "core/characters/actor.h"
#include <functional>
namespace pal4::portable {
struct ChapterHost;
class RenderDevice;
// Shared pose/camera preparation and real model consumers. Platform presenters
// select a target through ChapterHost's callback; no native API is used here.
Matrix PrepareChapterRenderFrame(ChapterHost&,float elapsed);
// Optional synchronous composition or readback runs after scene passes, while the frame is active.
// The callback must not end/present the frame or retain the borrowed device.
void DrawChapterSceneModels(ChapterHost&,int width,int height,const Matrix& view_projection,
                            const std::function<void(RenderDevice&)>& readback={});
// Internal render body used by the registered Scene state after the public
// platform wrapper has staged its synchronous frame arguments.
void DrawChapterSceneModelsBody(ChapterHost&,int width,int height,const Matrix& view_projection,
                                const std::function<void(RenderDevice&)>& readback);
}
