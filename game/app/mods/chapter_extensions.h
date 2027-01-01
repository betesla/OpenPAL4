#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods {
#ifdef PAL4_ANDROID_MODS
enum class BagState { hidden, available, shown, armed };
enum class BagTap { none, open, buy, close };
BagTap AndroidBagAction(BagState state, std::uint64_t hint);
#endif
class ChapterExtensions {
public:
    ChapterExtensions();
    ~ChapterExtensions();
    bool Inspect(portable::ChapterHost&,std::uint64_t now,bool manager);
#ifdef PAL4_ANDROID_MODS
    void TouchBackpack(portable::ChapterHost&,std::uint64_t now,bool exploring);
#endif
    // When false Tick still runs, with an empty span. This does not control
    // the renderer's retained snapshot or any other thumbnail consumer.
    [[nodiscard]] bool NeedsScenePixels(const portable::ChapterHost&,bool scriptedTest) const;
    void Tick(portable::ChapterHost&,const std::filesystem::path& root,
              std::span<const std::uint8_t> scene,bool scriptedTest);
private:
    bool CanInspect(const portable::ChapterHost&) const;
    struct State;
    std::unique_ptr<State> current_;
};
}
