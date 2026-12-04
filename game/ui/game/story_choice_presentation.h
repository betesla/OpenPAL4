#pragma once
#include "core/scripting/story_choice.h"
#include "ui/game/control_page_view.h"
#include <functional>
#include <memory>
namespace pal4::portable {
class StoryChoicePresentation final {
public:
    using Choose=std::function<bool(std::uint64_t,std::int32_t)>;
    using Cancel=std::function<bool(std::uint64_t)>;
    StoryChoicePresentation(std::shared_ptr<ControlPageView>,UiReader,Choose,Cancel);
    ~StoryChoicePresentation();
    StoryChoicePresentation(const StoryChoicePresentation&)=delete;
    StoryChoicePresentation& operator=(const StoryChoicePresentation&)=delete;
    void Synchronize(const StoryChoiceView&);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
