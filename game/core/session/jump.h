#pragma once
#include "core/scene/world.h"
#include <functional>
#include <memory>

namespace pal4::portable {
struct ChapterHost;

struct ChapterJumpAudio {
    std::function<void(Point3)> listener;
    std::function<void(std::string_view,Point3,std::uint32_t,float,float)> spatial_sample;
};

class ChapterJump final {
public:
    explicit ChapterJump(ChapterHost&);
    ~ChapterJump();
    ChapterJump(const ChapterJump&)=delete;
    ChapterJump& operator=(const ChapterJump&)=delete;
    bool Advance(float elapsed);
    bool InFlight() const noexcept;
    void CancelCharge();
    void ResetPlayerToStart();
    void DrawPreview();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
