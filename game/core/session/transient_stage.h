#pragma once

namespace pal4::portable {
struct ChapterHost;
class GameCameraSystem;

// A presentation may temporarily add renderer-owned world actors. This is
// strictly a same-thread loan; it is not part of saves or graphics snapshots.
// The owner must unbind before destruction. Retire before the renderer's
// dynamic-actor-empty checks, including loads requested outside simulation.
struct TransientStage {
    ChapterHost& host;
    GameCameraSystem& camera;
    bool hidePlayers;
    explicit TransientStage(ChapterHost& h,GameCameraSystem& c,bool hide):host(h),camera(c),hidePlayers(hide) {}
    virtual void retire()=0;
protected:
    ~TransientStage()=default;
};
inline thread_local TransientStage* activeStage{};
inline TransientStage* ChapterStage(ChapterHost& host) noexcept {
    return activeStage && &activeStage->host==&host?activeStage:nullptr;
}
inline void RetireChapterStage(ChapterHost& host) {
    if (auto* stage=ChapterStage(host)) stage->retire();
}
}
