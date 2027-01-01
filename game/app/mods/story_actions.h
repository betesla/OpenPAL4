#pragma once
#include <memory>
#include <filesystem>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods {
class StoryActions {
    struct State;
    std::unique_ptr<State> state_;
public:
    StoryActions();
    ~StoryActions();
    void BindNodes(portable::ChapterHost&,bool scriptedTest,const std::filesystem::path& root);
    void Tick(portable::ChapterHost&,bool entryBusy,bool scriptedTest,const std::filesystem::path& root);
};
}
