#pragma once
#include <cstdint>
#include <functional>
#include <span>

namespace pal4 { class NativeDialogSettingsSnapshot; }
namespace pal4::portable {
struct OriginalMission;
double ChapterStoryProgress(NativeDialogSettingsSnapshot&,std::span<const std::int32_t> globals,
                            std::span<const OriginalMission> missions);
// Borrows the process settings and the live script-global array. The provider
// returns an empty span while no game session owns the globals.
class ChapterStorySynchronizer final {
public:
    using Globals=std::function<std::span<const std::int32_t>()>;
    ChapterStorySynchronizer(NativeDialogSettingsSnapshot&,Globals);
    ~ChapterStorySynchronizer();
    ChapterStorySynchronizer(const ChapterStorySynchronizer&)=delete;
    ChapterStorySynchronizer& operator=(const ChapterStorySynchronizer&)=delete;
private:
    NativeDialogSettingsSnapshot& settings_;
    Globals globals_;
    void Synchronize();
};
}
