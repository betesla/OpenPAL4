#include "rmlui_combat_choice.h"
#include "ui/rmlui/views/prompt_view.h"
#include "ui/game/prompt_view.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct RmlCombatChoice::Impl {
    std::shared_ptr<portable::PromptView> prompt;
    std::function<void(bool)> suppress;
    std::function<void(std::uint32_t)> selection;
    bool yes{true};
    Impl(Rml::Context& context,const std::string& assets,portable::UiReader reader,std::function<void(bool)> callback)
        :prompt(rmlui::CreatePromptView(context,assets,std::move(reader),portable::PromptKind::common,[]{return 1u;})),suppress(std::move(callback)) {
        if(!suppress)throw std::invalid_argument("Combat choice requires scenario-dialog owner");
        prompt->SetVisible(portable::PromptControl::ok,false);
        prompt->BindInput([this](bool key,std::uint32_t value){
            if(key)return;
            if(value==std::uint32_t(portable::PromptControl::yes))Complete(1);
            else if(value==std::uint32_t(portable::PromptControl::no))Complete(2);
        });
    }
    void Select(bool value){yes=value;prompt->SetSelected(portable::PromptControl::yes,yes);prompt->SetSelected(portable::PromptControl::no,!yes);}
    void Close(){prompt->PointerCancel();prompt->SetPresented(false);selection={};}
    void Complete(std::uint32_t value){auto callback=std::move(selection);Close();if(callback)callback(value);}
    void Show(std::string_view text,std::function<void(std::uint32_t)> callback){
        if(!callback)throw std::invalid_argument("Combat choice requires selection owner");
        Close();selection=std::move(callback);prompt->SetText(text);
        portable::LayoutGamePrompt(*prompt);Select(true);prompt->SetPresented(true);
    }
};
RmlCombatChoice::RmlCombatChoice(Rml::Context& c,const std::string& a,portable::UiReader r,std::function<void(bool)> s)
    :impl_(std::make_unique<Impl>(c,a,std::move(r),std::move(s))){}
RmlCombatChoice::~RmlCombatChoice(){try{impl_->Close();}catch(...) {}}
CombatSceneUiServices RmlCombatChoice::Services(){return {
    [this](bool v){impl_->suppress(v);},[this]{impl_->Close();},
    [this](std::string_view text,std::function<void(std::uint32_t)> select){impl_->Show(text,std::move(select));}};}
bool RmlCombatChoice::Visible()const{return impl_->prompt->Presented();}
bool RmlCombatChoice::Key(std::uint32_t key){
    if(!Visible())return false;
    if(key==1)impl_->Complete(2);else if(key==28)impl_->Complete(impl_->yes?1:2);
    else if(key==200 || key==203)impl_->Select(true);else if(key==208 || key==205)impl_->Select(false);
    else return false;return true;
}
void RmlCombatChoice::Draw(float dt){if(Visible())impl_->prompt->Draw(dt);}
void RmlCombatChoice::PointerMove(float x,float y){if(Visible())impl_->prompt->PointerMove(x,y);}
void RmlCombatChoice::PointerDown(){if(Visible())impl_->prompt->PointerDown();}
void RmlCombatChoice::PointerUp(){if(Visible())impl_->prompt->PointerUp();}
void RmlCombatChoice::PointerCancel(){impl_->prompt->PointerCancel();}
}
