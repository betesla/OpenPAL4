#pragma once
#include <memory>
#include <filesystem>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods {
class StoryNodes {
    struct State;
    std::unique_ptr<State> state;
public:
    StoryNodes();
    ~StoryNodes();
    bool tick(portable::ChapterHost&,bool scriptedTest,const std::filesystem::path& root);
};
}
