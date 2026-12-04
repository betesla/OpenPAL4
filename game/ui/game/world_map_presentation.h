#pragma once
#include "ui/game/control_page_view.h"
#include "ui/game/prompt_view.h"
#include <array>
#include <functional>
#include <memory>
namespace pal4::portable {
struct ChapterWorldMapView;
class WorldMapPresentation final {
public:
    using Layout=std::function<void(const std::array<std::array<float,2>,21>&)>;
    using Select=std::function<void(std::size_t)>;
    using PromptFactory=std::function<std::shared_ptr<PromptView>(PromptKind)>;
    using PromptText=std::function<std::string(std::uint32_t)>;
    using Confirm=std::function<void(bool)>;
    WorldMapPresentation(std::shared_ptr<ControlPageView>,Layout,Select,PromptFactory,PromptText,Confirm);
    ~WorldMapPresentation();
    WorldMapPresentation(const WorldMapPresentation&)=delete;WorldMapPresentation& operator=(const WorldMapPresentation&)=delete;
    void Synchronize(const ChapterWorldMapView&);
    void Draw(float);void Key(std::uint32_t);
    void PointerMove(float,float);void PointerDown();void PointerUp();void PointerCancel();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
