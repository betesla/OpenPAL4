#pragma once
#include "ui/game/dialog_assets.h"
#include <cstdint>
#include <functional>
#include <memory>
namespace Rml {class Context;}
namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {
// Scene Help owns only its document/controller; the host owns input routing,
// modal Scene transition, game RNG and the settings file.
struct SceneHelpSnapshot {
    bool visible{},content_visible{};std::uint32_t topic_id{},content_id{},topic_rows{},content_rows{};
};
class RmlSceneHelp final {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    using SeedRandom=std::function<void(std::uint32_t)>;
    RmlSceneHelp(portable::ChapterHost&,Rml::Context&,const std::string&,portable::UiReader,SeedRandom);
    ~RmlSceneHelp();
    void Show(unsigned topic);void Hide();bool Visible()const;
    SceneHelpSnapshot Snapshot()const;
    void Draw(float);void Key(unsigned);void PointerMove(float,float);void PointerDown();void PointerUp();void PointerCancel();void Scroll(float);
};
}
