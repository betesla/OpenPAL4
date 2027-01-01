#pragma once
#include <memory>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods {
// Construct after the host, destroy before it. On a consumed step the caller
// still pumps UI, presents a normal scene frame and skips chapter simulation.
class ChapterTimeline {
public:
    ChapterTimeline();
    ~ChapterTimeline();
    bool Tick(portable::ChapterHost&,float delta,bool available=true);
    bool Cancel();
    void Stop();
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
