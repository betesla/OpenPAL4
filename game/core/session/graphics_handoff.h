#pragma once
#include <functional>
#include <memory>
namespace pal4::portable {
struct ChapterHost;class RenderBackend;
class ChapterGraphicsHandoff {
public:ChapterGraphicsHandoff();~ChapterGraphicsHandoff();
private:
    friend void SuspendChapterGraphics(ChapterHost&);
    friend void ResumeChapterGraphics(ChapterHost&,RenderBackend&,std::function<void(int,int)>);
    struct Data;std::shared_ptr<Data> data_;
};
bool ChapterGraphicsSuspended(const ChapterHost&)noexcept;
void RequireChapterGraphicsRunning(const ChapterHost&);
// GL/platform composition must call before losing the current context. Captures
// every actual chapter/monster resource, then retires GPU borrowers only.
void SuspendChapterGraphics(ChapterHost&);
void ResumeChapterGraphics(ChapterHost&,RenderBackend&,std::function<void(int,int)> prepare_target);
// The platform must notify its backend of actual loss first. No checkpoint is
// invented. This is terminal for this scene until StopGame/new loading.
void AbandonChapterGraphics(ChapterHost&);
}
