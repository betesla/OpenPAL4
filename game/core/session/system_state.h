#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace pal4::portable {
struct ChapterHost;

class IChapterSystemPresentation {
public:
    virtual ~IChapterSystemPresentation() = default;
    // Selectors 1 through 7 use the original System frame event.
    virtual bool CanOpenPage(std::uint32_t selector) const = 0;
    // Borrowed original 800x600 scene color. Copy or upload it during Open.
    virtual void Open(std::span<const std::uint8_t> sceneRgba) = 0;
    virtual void SelectPage(std::uint32_t selector) = 0;
    // Return true when the user has requested a return to Scene.
    virtual bool Update(float elapsed) = 0;
    virtual void Render(float elapsed) = 0;
    // Accept both normal and partially opened presentations.
    virtual void Close() noexcept = 0;
};

// One per live ChapterHost session, constructed after InitializeChapterGameSession.
// Close before StopGame and before retiring the platform's rendering providers.
class ChapterSystemStateOwner final {
public:
    using CaptureRgba = std::function<std::vector<std::uint8_t>()>;
    ChapterSystemStateOwner(ChapterHost&,std::unique_ptr<IChapterSystemPresentation>,CaptureRgba);
    ~ChapterSystemStateOwner();
    ChapterSystemStateOwner(const ChapterSystemStateOwner&) = delete;
    ChapterSystemStateOwner& operator=(const ChapterSystemStateOwner&) = delete;
    bool OpenFromHud();
    bool Active() const noexcept;
    void RequestClose() noexcept;
    void Close();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
