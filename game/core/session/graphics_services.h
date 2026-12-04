#pragma once
#include "core/characters/actor.h"

namespace pal4::portable {
struct ChapterHost;
struct RenderCamera;
// Optional compatibility/presentation owner. Main 3D rendering uses the separate
// RenderBackend interfaces. No native renderer/context type enters this API.
// An absent owner contains no compatibility resources; requested GPU work must
// reject until platform composition binds a real implementation.
class ChapterGraphicsServices {
public:
    virtual ~ChapterGraphicsServices()=default;
    virtual void Abandon() noexcept=0;
    // Optional presentation owner decides whether this stage is enabled.
    // Runs after opaque world/characters/shadows and before particles or UI.
    virtual void ApplySceneLighting(const RenderCamera&,int width,int height)=0;
    virtual void UploadWorld(const Scene&)=0;
    virtual void UploadPlayer(const Scene&)=0;
    virtual void ReleasePlayer()=0;
    virtual void ReleasePlayback()=0;
    virtual void ReleaseSequence()=0;
    virtual void ReleaseEnvironmentGraphics(ChapterHost&)=0;
    virtual void UploadEnvironmentGraphics(ChapterHost&)=0;
    virtual void DrawEnvironmentGraphics(ChapterHost&,const Matrix&,bool sky)=0;
    virtual void ReleaseNpcGraphics(ChapterHost&)=0;
    virtual void UploadNpcGraphics(ChapterHost&)=0;
    virtual void ReleaseObjectGraphics(ChapterHost&)=0;
    virtual void UploadObjectGraphics(ChapterHost&)=0;
};
}
