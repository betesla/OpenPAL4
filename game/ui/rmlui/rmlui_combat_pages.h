#pragma once

#include "ui/game/control_page_view.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace Rml { class Context; }
namespace pal4::portable { class CombatCommandSelection; class CombatActorRegistry; }
namespace pal4::sdl_game {

// Rendering and input transport for original Combat layouts. The caller owns
// actual battle commands and must bind each visible page before accepting input.
class RmlCombatPages final {
public:
    enum class Page : unsigned { main, action, role, ending };
    using Input = std::function<void(const portable::ControlPointerEvent&)>;
    RmlCombatPages(Rml::Context&,const std::string& assets,portable::UiReader);
    ~RmlCombatPages();
    void Bind(Page,Input);
    void BindFeedback(std::function<void(SoundEvent)>);
    // Dispatches the original Attack command through the live actor registry;
    // all other Action controls remain the caller's responsibility.
    void BindAction(portable::CombatCommandSelection&,portable::CombatActorRegistry&,
                    std::function<std::optional<std::uint32_t>()> actor,Input other);
    portable::ControlPageView& View(Page);
    std::shared_ptr<portable::ControlPageView> RetainView(Page);
    void SetVisible(Page,bool);
    // Read-only target hint; zero clears selection. Does not acquire input or a modal.
    // Screen-space center and horizontal radius, keyed by battle instance.
    using MonsterProjection=std::function<std::optional<std::array<float,3>>(std::uint32_t,int,int)>;
    void BindMonsterProjection(MonsterProjection project){monsterProjection_=std::move(project);}
    void ShowMonsterInfo(const portable::CombatActorRegistry&,std::uint32_t target);
    void ShowMonsterDetails(const portable::CombatActorRegistry&,std::uint32_t target,const std::string* suffix);
    void SetModal(std::shared_ptr<portable::ControlPageView>);
    void Draw(float elapsed);
    void PointerMove(float x,float y);
    bool PointerDown();
    bool PointerUp();
    void PointerCancel();
    bool ScrollModal(float steps);
    // A semantic controller press goes through the same installed callback
    // as a pointer release. It cannot click through the current selector.
    bool Activate(Page page,std::string control){
        const auto i=Index(page);
        auto& view=*pages_[i];
        if((modal_ && modal_->Presented()) || captured_ || modalCaptured_ || !inputs_[i] ||
           !view.Presented() || !view.IsVisible(control,true) || !view.IsEnabled(control))return false;
        inputs_[i]({portable::ControlPointerEvent::Kind::activate,std::move(control)});
        return true;
    }
private:
    static std::size_t Index(Page);
    void FitMonsterInfo();
    MonsterProjection monsterProjection_;
    std::uint32_t monsterActor_{};
    Rml::Context& context_;
    std::optional<std::array<float,2>> monsterAnchor_;
    std::array<int,2> monsterViewport_{};
    std::array<std::shared_ptr<portable::ControlPageView>,4> pages_;
    std::array<Input,4> inputs_;
    std::function<void(SoundEvent)> feedback_;
    std::shared_ptr<portable::ControlPageView> modal_;
    std::optional<std::size_t> hovered_,captured_;
    std::optional<std::int32_t> monsterInfoRecord_;
    std::optional<std::array<float,2>> modalPointer_;
    bool modalCaptured_{};
};
}
