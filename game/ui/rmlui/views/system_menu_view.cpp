#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/system_menu_view.h"
#include "ui/rmlui/views/session.h"
#include "button_feedback.h"
#include "ui/rmlui/views/original_image.h"
#include "system_options_panel.h"
#include "ui/rmlui/views/slot_list_view.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
constexpr std::array<const char*,4> buttons{"BtnSaveData","BtnLoadData","BtnSystemSetting","BtnExit"};
class SystemMenu final:public portable::SystemMenuView,public std::enable_shared_from_this<SystemMenu> {
    Rml::Context& context_;std::string root_;Session session_;portable::DialogAssets assets_;portable::UiReader reader_;std::shared_ptr<portable::SlotListView> storage_;
    portable::SystemMenuSnapshot state_;SystemOptionsPanel options_;std::function<void(unsigned)> input_,option_input_;std::function<void()> activated_;bool down_{},slider_down_{};
    std::function<void(SoundEvent)> feedback_;float pointer_x_{},pointer_y_{};bool has_pointer_{};
    std::uint64_t input_revision_{};
    void Feedback(SoundEvent event){const auto callback=feedback_;if(callback)callback(event);}
    // Re-showing the document clears RmlUI's hover/focus pseudo-classes. Replay
    // the last pointer position once so button skins are not left greyed out
    // until the user happens to move/click over a button again.
    void RefreshHover(){
        if(!state_.document_open||!has_pointer_)return;
        const auto size=context_.GetDimensions();
        const auto pixel=UiViewport(size.x,size.y).ToPixels(pointer_x_,pointer_y_);
        context_.Update();
        context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);
        session_.DrainEvents();
    }
    std::map<std::string,bool> source_visible_;std::map<std::string,portable::UiImage> source_images_;
    void ApplySource(){for(const auto& [n,v]:source_visible_)session_.SetVisible("system",n,v);for(const auto& [n,v]:source_images_)session_.SetImage("system",n,OriginalImageUri(v));}
    void Open(){if(state_.document_open)return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.Open("system",root_+"/layouts/SystemSetting.rml");session_.Document("system").SetProperty("pointer-events","none");state_.document_open=true;
        session_.SetPageVisible("system",false);
        options_.Open();ApplyMode();
        for(unsigned i=0;i<10;++i)ApplyOption(i);
        for(unsigned i=0;i<14;++i)session_.SetText("system","StaticInfo"+std::to_string(i+1),state_.stats[i]);
        for(unsigned i=0;i<4;++i){session_.SetEnabled("system",buttons[i],state_.enabled[i]);ApplySelection(i);}
    }
    void ApplyMode(){if(!state_.document_open)return;
        for(unsigned i=0;i<3;++i){session_.SetVisible("system","SettingWindow"+std::to_string(i),state_.options);session_.SetVisible("system","SaveWindow"+std::to_string(i),state_.storage!=0);}
        session_.SetVisible("system","Savewindowblanknew",state_.options||state_.storage!=0);
        for(unsigned i=0;i<3;++i)ApplySelection(i);
        session_.SetVariant("system","cucunyouxi",state_.options?3u:state_.storage);options_.Dirty();ApplySource();}
    void ApplyOption(unsigned i){if(!state_.document_open)return;auto& e=session_.Element("system",SystemOptionNames.at(i));e.SetClass("chosen",state_.option_selected[i]);e.SetPseudoClass("focus",state_.option_highlighted[i]);}
    void ApplySelection(unsigned i){
        if(!state_.document_open)return;
        auto& e=session_.Element("system",buttons.at(i));
        // A page keeps its own coloured disc after the pointer leaves it.
        const bool current=e.IsClassSet("hd-system-disc") &&
            (i==2 ? state_.options : state_.storage==i+1);
        e.SetClass("chosen",state_.selected[i]||current);
        e.SetPseudoClass("focus",state_.highlighted[i]);
    }
    void ReleaseDiscFocus(){
        // Mouse-down gives the disc keyboard focus. A release outside removes
        // :active but would leave the yellow focus face behind indefinitely.
        if(!state_.document_open)return;
        auto* focused=context_.GetFocusElement();
        if(focused && focused->IsClassSet("hd-system-disc") &&
           focused->GetOwnerDocument()==&session_.Document("system"))focused->Blur();
    }
    std::array<float,4> DesignRectangle(std::string_view name){Open();context_.Update();auto& e=session_.Element("system",name);const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border),size=e.GetBox().GetSize(Rml::BoxArea::Border);const auto v=context_.GetDimensions();return UiViewport(v.x,v.y).ToSourceRectangle(p.x,p.y,size.x,size.y);}
    void Events(){const auto keep=weak_from_this().lock();const auto revision=input_revision_;
        for(const auto& event:session_.DrainEvents()){
            if(revision!=input_revision_)break;
            if(event.type!="click"||!state_.document_open)continue;
            const bool button=detail::SourceFeedbackButton(session_,"system",event.control);
            if(input_)for(unsigned i=0;i<buttons.size();++i)if(event.control==buttons[i]&&state_.enabled[i]){const auto callback=input_;callback(i);break;}
            if(state_.options&&option_input_)for(unsigned i=0;i<SystemOptionNames.size();++i)if(event.control==SystemOptionNames[i]){const auto callback=option_input_;callback(i);break;}
            if(button)Feedback(SoundEvent::Clicked);
        }
    }
public:
    SystemMenu(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback):context_(c),root_(std::move(root)),session_(c,root_),assets_(reader),reader_(std::move(reader)),options_(c,session_,assets_,state_),activated_(std::move(activated)),feedback_(std::move(feedback)){}
    ~SystemMenu()override{try{SetPresented(false);}catch(...) {}}
    void BindInput(std::function<void(unsigned)> callback)override{PointerCancel();++input_revision_;input_=std::move(callback);}
    void BindOptions(std::function<void(unsigned)> clicked,std::function<void(unsigned,float,bool)> changed)override{PointerCancel();++input_revision_;option_input_=std::move(clicked);options_.Bind(std::move(changed));}
    void SetSourceVisible(std::string_view n,bool v)override{source_visible_[std::string(n)]=v;if(state_.document_open)session_.SetVisible("system",n,v);}
    void SetSourceImage(std::string_view n,const portable::UiImage& v)override{source_images_[std::string(n)]=v;if(state_.document_open)session_.SetImage("system",n,OriginalImageUri(v));}
    void SetOptions(bool value)override{PointerCancel();state_.storage=0;if(storage_)storage_->SetPresented(false);state_.options=value;ApplyMode();RefreshHover();}
    void SetStorage(bool load)override{PointerCancel();state_.options=false;state_.storage=load?2u:1u;ApplyMode();StorageList()->SetPresented(true);RefreshHover();}
    std::shared_ptr<portable::SlotListView> StorageList()override{Open();if(!storage_)storage_=CreateSystemSlotListPanel(context_,session_,root_,reader_,[this](unsigned index){if(input_&&state_.enabled.at(index)){const auto callback=input_;callback(index);}},feedback_);return storage_;}
    void SetOptionSelected(unsigned i,bool value)override{state_.option_selected.at(i)=value;ApplyOption(i);}
    void SetOptionHighlighted(unsigned i,bool value)override{state_.option_highlighted.at(i)=value;ApplyOption(i);}
    void SetSliderHighlighted(unsigned i,bool value)override{state_.slider_highlighted.at(i)=value;options_.Dirty();}
    void SetSliderValue(unsigned i,float value)override{if(!std::isfinite(value))throw std::invalid_argument("system slider value");state_.slider_values.at(i)=std::clamp(value,0.f,1.f);options_.Dirty();}
    void SetStat(unsigned i,std::string_view value)override{state_.stats.at(i)=value;if(state_.document_open)session_.SetText("system","StaticInfo"+std::to_string(i+1),value);}
    std::array<float,4> OptionRectangle(unsigned i)override{return DesignRectangle(SystemOptionNames.at(i));}
    std::array<float,4> SliderRectangle(unsigned i)override{Open();return options_.DesignBox(i);}
    std::array<float,4> ThumbRectangle(unsigned i)override{Open();return options_.Thumb(i);}
    void SetPresented(bool value)override{
        const auto keep=weak_from_this().lock();++input_revision_;
        if(!value){PointerCancel();if(storage_)storage_->SetPresented(false);state_.presented=false;if(state_.document_open){session_.Close("system");context_.Update();state_.document_open=false;}return;}
        Open();if(state_.storage)StorageList()->SetPresented(true);if(activated_)activated_();state_.presented=true;session_.SetPageVisible("system",true);session_.Document("system").PullToFront();RefreshHover();
    }
    bool Presented()const noexcept override{return state_.presented;}
    void SetEnabled(unsigned i,bool value)override{state_.enabled.at(i)=value;if(state_.document_open)session_.SetEnabled("system",buttons.at(i),value);}
    void SetSelected(unsigned i,bool value)override{state_.selected.at(i)=value;ApplySelection(i);}
    void SetHighlighted(unsigned i,bool value)override{state_.highlighted.at(i)=value;ApplySelection(i);}
    portable::SystemMenuSnapshot Snapshot()const override{return state_;}
    std::array<float,4> ButtonRectangle(unsigned i)override{return DesignRectangle(buttons.at(i));}
    void Draw(float elapsed)override{if(!state_.presented)return;if(state_.storage){StorageList()->Draw(elapsed);return;}const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.AdvanceTime(elapsed);options_.Build();context_.Update();context_.Render();}
    void SetPointer(float x,float y)override{if(!std::isfinite(x)||!std::isfinite(y))return;pointer_x_=x;pointer_y_=y;has_pointer_=true;}
    void PointerMove(float x,float y)override{const auto keep=weak_from_this().lock();if(!state_.presented)return;SetPointer(x,y);if(state_.storage){StorageList()->PointerMove(x,y);return;}if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("system pointer");const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);options_.Move(x,y);options_.Build();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);context_.Update();context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();}
    void PointerDown()override{const auto keep=weak_from_this().lock();if(!state_.presented)return;if(state_.storage){StorageList()->PointerDown();return;}if(down_)return;down_=true;slider_down_=options_.Down();if(slider_down_){options_.Build();return;}context_.ProcessMouseButtonDown(0,0);Events();}
    void PointerUp() override{
        const auto keep=shared_from_this();
        if(state_.storage){StorageList()->PointerUp();ReleaseDiscFocus();return;}
        if(state_.presented&&state_.document_open&&detail::DisabledFeedbackButton(context_,session_,"system",pointer_x_,pointer_y_))
            Feedback(SoundEvent::ClickDenied);
        if(!down_)return;
        down_=false;
        if(slider_down_){slider_down_=false;(void)options_.Up();options_.Build();return;}
        context_.ProcessMouseButtonUp(0,0);
        ReleaseDiscFocus();
        Events();
    }
    void PointerCancel()override{
        if(storage_)storage_->PointerCancel();
        options_.Cancel();
        if(!down_){ReleaseDiscFocus();return;}
        down_=false;
        if(slider_down_){slider_down_=false;return;}
        session_.SetPageVisible("system",false);
        context_.ProcessMouseButtonUp(0,0);
        ReleaseDiscFocus();
        session_.DrainEvents();
        session_.SetPageVisible("system",state_.presented);
    }
};
}
std::shared_ptr<portable::SystemMenuView> CreateSystemMenuView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback){return std::make_shared<SystemMenu>(c,std::move(root),std::move(reader),std::move(activated),std::move(feedback));}
std::shared_ptr<portable::SystemMenuView> CreateSystemMenuView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated){return CreateSystemMenuView(c,std::move(root),std::move(reader),std::move(activated),{});}
}
