#pragma once


#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>

namespace pal4::portable {
struct ChapterHost;

enum class ChapterSaveOrigin { normal, item };
bool CanSaveChapter(const ChapterHost&) noexcept;
bool CanSaveChapterWithItem(const ChapterHost&) noexcept;
struct ChapterSavePointPresentation {
    std::function<void()> open;
    std::function<bool()> visible;
    std::function<void()> render;
    std::function<void()> close;
};
class ChapterSavePointStateOwner final {
public:
    ChapterSavePointStateOwner(ChapterHost&,ChapterSavePointPresentation);
    ~ChapterSavePointStateOwner();
    ChapterSavePointStateOwner(const ChapterSavePointStateOwner&)=delete;
    ChapterSavePointStateOwner& operator=(const ChapterSavePointStateOwner&)=delete;
    bool OpenFromPoint();
    bool Active() const noexcept;
    void Close();
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
// Snapshot the outgoing scene before its live owners are retired.
void CaptureChapterArenaCache(ChapterHost&);
void RestoreChapterMonsterCache(ChapterHost&);

// Captures the current live chapter and publishes a validated archive and its
// 98x75 PNG together. Call on the game thread between frames.
void SaveChapter(ChapterHost&,const std::filesystem::path& root,std::int32_t slot,
                 std::span<const std::uint8_t> encodedThumbnailPng, ChapterSaveOrigin origin=ChapterSaveOrigin::normal);
}
