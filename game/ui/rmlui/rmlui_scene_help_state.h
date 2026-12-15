#pragma once
#include <functional>
#include <memory>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {
class RmlSceneHelp;
class RmlSceneHelpState final {
    struct Impl;std::shared_ptr<Impl> impl_;
public:
    RmlSceneHelpState(portable::ChapterHost&,RmlSceneHelp&,std::function<void(float)> draw);
    ~RmlSceneHelpState();
    bool OpenFromHud();bool Active()const noexcept;void Close();
};
}
