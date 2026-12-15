#include "rmlui_inn_selector.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/prompt_view.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace { constexpr std::array<const char*,3> names{"BtnSettle","BtnDelegate","BtnExit"}; }
struct RmlInnSelector::Impl {
    std::shared_ptr<portable::ControlPageView> view;
    Choose choose;
    std::array<std::array<float,2>,3> positions{};
    std::array<float,2> panel_size{},bottom_position{};
    float button_height{};
    unsigned focus{};
    bool delegate_enabled{}, initialized{};
    Impl(Rml::Context& context,std::string root,portable::UiReader reader,Choose callback)
        :view(rmlui::CreateControlPageView(context,std::move(root),std::move(reader),"SettleSelectWindow")),choose(std::move(callback)) {
        if(!choose)throw std::invalid_argument("Inn selector requires a result owner");
        view->BindInput([this](const portable::ControlPointerEvent& event){
            if(event.kind!=portable::ControlPointerEvent::Kind::activate)return;
            if(event.control==names[0])choose(1);
            else if(event.control==names[1] && delegate_enabled)choose(2);
            else if(event.control==names[2])choose(0);
        });
    }
    std::array<float,2> Position(const char* name){const auto p=view->RelativePosition(name),s=view->ParentSize(name);return {p[0]*s[0],p[1]*s[1]};}
    void Highlight(){for(unsigned i=0;i<names.size();++i)view->SetHighlighted(names[i],i==focus);}
};
RmlInnSelector::RmlInnSelector(Rml::Context& c,std::string root,portable::UiReader reader,Choose choose)
    :impl_(std::make_unique<Impl>(c,std::move(root),std::move(reader),std::move(choose))){}
RmlInnSelector::~RmlInnSelector()=default;
void RmlInnSelector::Sync(bool visible,bool delegate_enabled,const std::array<std::string,3>& labels){
    auto& p=*impl_;if(!visible){if(p.view->Presented()){p.view->PointerCancel();p.view->SetPresented(false);}return;}
    if(!p.view->Presented()){
        p.view->SetPresented(true);
        if(!p.initialized){for(unsigned i=0;i<names.size();++i)p.positions[i]=p.Position(names[i]);
            const auto panel=p.view->Rectangle("PanelButton");p.panel_size={panel[2],panel[3]};
            p.bottom_position=p.Position("imgBottom");p.button_height=p.view->Rectangle("BtnExit")[3];p.initialized=true;}
        p.focus=0;
    }
    p.delegate_enabled=delegate_enabled;
    for(unsigned i=0;i<names.size();++i)p.view->SetText(names[i],labels[i]);
    p.view->SetVisible(names[1],delegate_enabled);
    p.view->SetPosition(names[2],p.positions[delegate_enabled?2:1]);
    auto bottom=p.bottom_position;if(!delegate_enabled)bottom[1]-=p.button_height;
    p.view->SetPosition("imgBottom",bottom);
    auto panel=p.panel_size;if(!delegate_enabled)panel[1]-=p.button_height;
    p.view->SetSize("PanelButton",panel);
    if(!delegate_enabled && p.focus==1)p.focus=2;
    p.Highlight();
}
bool RmlInnSelector::Active()const noexcept{return impl_->view->Presented();}
bool RmlInnSelector::Key(std::uint32_t key){auto& p=*impl_;if(!Active())return false;
    if(key==1u){p.choose(0);return true;}
    if(key==28u){p.choose(p.focus==0?1u:p.focus==1?2u:0u);return true;}
    if(key!=200u && key!=208u)return false;
    do {p.focus=(p.focus+(key==208u?1u:2u))%3u;}while(p.focus==1 && !p.delegate_enabled);
    p.Highlight();return true;
}
void RmlInnSelector::Draw(float dt){if(Active())impl_->view->Draw(dt);}
void RmlInnSelector::PointerMove(float x,float y){if(Active())impl_->view->PointerMove(x,y);}
void RmlInnSelector::PointerDown(){if(Active())impl_->view->PointerDown();}
void RmlInnSelector::PointerUp(){if(Active())impl_->view->PointerUp();}
void RmlInnSelector::PointerCancel(){impl_->view->PointerCancel();}
struct RmlCommonSelection::Impl {
    std::shared_ptr<portable::PromptView> view; RmlInnSelector::Choose choose;bool yes{true},message_only{};std::uint64_t id{};
    Impl(Rml::Context& c,std::string root,portable::UiReader reader,RmlInnSelector::Choose callback)
        :view(rmlui::CreatePromptView(c,std::move(root),std::move(reader),portable::PromptKind::common,[]{return 1u;})),choose(std::move(callback)){
        if(!choose)throw std::invalid_argument("Common selection requires a result owner");
        view->BindInput([this](bool key,std::uint32_t value){if(key)return;
            if(value==std::uint32_t(portable::PromptControl::ok) && message_only)choose(1);
            else if(value==std::uint32_t(portable::PromptControl::yes) && !message_only)choose(1);
            else if(value==std::uint32_t(portable::PromptControl::no) && !message_only)choose(2);});
    }
    void Select(bool value){yes=value;view->SetSelected(portable::PromptControl::yes,yes);view->SetSelected(portable::PromptControl::no,!yes);}
};
RmlCommonSelection::RmlCommonSelection(Rml::Context& c,std::string root,portable::UiReader reader,RmlInnSelector::Choose callback)
    :impl_(std::make_unique<Impl>(c,std::move(root),std::move(reader),std::move(callback))){}
RmlCommonSelection::~RmlCommonSelection()=default;
void RmlCommonSelection::Sync(bool visible,std::string_view text,float x,float y,bool message_only,std::uint64_t id){using P=portable::PromptControl;auto& p=*impl_;
    if(!visible){if(p.view->Presented()){p.view->PointerCancel();p.view->SetPresented(false);}return;}
    if(p.view->Presented() && p.id==id)return;
    if(p.view->Presented()){p.view->PointerCancel();p.view->SetPresented(false);}
    p.id=id;p.message_only=message_only;p.view->SetText(text);
    portable::LayoutGamePrompt(*p.view,{x,y});
    p.view->SetVisible(P::ok,message_only);p.view->SetVisible(P::yes,!message_only);p.view->SetVisible(P::no,!message_only);p.view->SetPresented(true);p.Select(true);
}
bool RmlCommonSelection::Active()const noexcept{return impl_->view->Presented();}
bool RmlCommonSelection::Key(std::uint32_t key){auto& p=*impl_;if(!Active())return false;
    if(p.message_only){if(key==1u || key==28u)p.choose(1);else return false;return true;}
    if(key==1u)p.choose(2);else if(key==28u)p.choose(p.yes?1u:2u);else if(key==200u || key==203u)p.Select(true);else if(key==208u || key==205u)p.Select(false);else return false;return true;}
void RmlCommonSelection::Draw(float dt){if(Active())impl_->view->Draw(dt);}
void RmlCommonSelection::PointerMove(float x,float y){if(Active())impl_->view->PointerMove(x,y);}
void RmlCommonSelection::PointerDown(){if(Active())impl_->view->PointerDown();}
void RmlCommonSelection::PointerUp(){if(Active())impl_->view->PointerUp();}
void RmlCommonSelection::PointerCancel(){impl_->view->PointerCancel();}
}
