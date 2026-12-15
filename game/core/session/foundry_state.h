#pragma once

#include <functional>
#include <memory>

namespace pal4::portable {
struct ChapterHost;

// Close must accept a partially opened presentation, must not notify the
// state owner, and must not throw. Frame callbacks are driven by the registry.
struct ChapterFoundryPresentation {
    std::function<void()> open;
    std::function<void(float)> update;
    std::function<void(float)> draw;
    std::function<void()> close;
};

// Construct once per chapter, after session initialization; close before StopGame.
class ChapterFoundryStateOwner final {
public:
    ChapterFoundryStateOwner(ChapterHost&, ChapterFoundryPresentation);
    ~ChapterFoundryStateOwner();
    ChapterFoundryStateOwner(const ChapterFoundryStateOwner&) = delete;
    ChapterFoundryStateOwner& operator=(const ChapterFoundryStateOwner&) = delete;

    bool OpenFromShop();
    void RequestClose() noexcept;
    bool Active() const noexcept;
    void Close();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
