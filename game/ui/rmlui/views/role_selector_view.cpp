#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/role_selector_view.h"
#include "source_root_size.h"
#include "layout_ownership.h"
#include "layout_sprite.h"
#include <tinyxml.h>
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/original_image.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <exception>
namespace pal4::rmlui {
namespace {
class Selector final:public portable::RoleSelectorView,public std::enable_shared_from_this<Selector> {
    Rml::Context& context_;std::string root_;Session session_;
    portable::RoleSelectorSnapshot state_;
    std::optional<std::array<float,4>> root_maximum_;
    std::map<std::string,std::array<float,4>> source_;
    std::map<std::string,std::array<float,2>> parents_;
    std::function<void()> activated_;
    std::function<void(SoundEvent)> feedback_;
    std::function<void(const portable::RoleSelectorPointerEvent&)> input_;
    std::function<void(std::uint32_t)> key_;
    std::function<void(const portable::RoleSelectorPointerEvent&)> release_;
    unsigned input_revision_{};std::optional<unsigned> pending_release_;
    std::string hover_,pressed_;float x_{},y_{};bool down_{};
    static float P(Rml::Element& e,const char* key){const auto* p=e.GetLocalProperty(key);if(!p||p->unit!=Rml::Unit::DP)throw std::runtime_error("selector source geometry must use design pixels");return p->Get<float>();}
    Rml::Element& E(std::string_view name){return session_.Element("selector",name);}
    void Apply(const std::string& name,const portable::RoleSelectorControl& c){
        if(c.rectangle)session_.SetRectangle("selector",name,*c.rectangle);
        if(c.text)session_.SetText("selector",name,*c.text);
        if(c.image){
            const auto sprite=detail::HudSprite(E(name),*c.image);
            session_.SetImage("selector",name,sprite.empty()?*c.image:sprite);
        }
        if(c.visible)session_.SetVisible("selector",name,*c.visible);
        if(c.selected)E(name).SetPseudoClass("focus",*c.selected);
    }
    void Open(){if(state_.document_open)return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.Open("selector",root_+"/layouts/RoleSelectorWindow.rml");state_.document_open=true;
        auto& root=E("Root");
        if(root_maximum_ && !(detail::LayoutOwns(root,"width") && detail::LayoutOwns(root,"height"))){
            auto* parent=root.GetParentNode();
            if(!parent)throw std::runtime_error("selector source root parent missing");
            const auto& max=*root_maximum_;
            const auto w=max[0]*P(*parent,"width")+max[1],h=max[2]*P(*parent,"height")+max[3];
            if(w<=0||h<=0)throw std::runtime_error("selector source root maximum must be positive");
            session_.SetRectangle("selector","Root",{P(root,"left"),P(root,"top"),
                std::min(P(root,"width"),w),std::min(P(root,"height"),h)});
        }
        session_.SetPageVisible("selector",false);for(const auto& [name,c]:state_.controls)Apply(name,c);}
    void Source(std::string_view name){const auto key=std::string(name);if(source_.contains(key))return;Open();auto& e=E(name);source_[key]={P(e,"left"),P(e,"top"),P(e,"width"),P(e,"height")};auto* parent=e.GetParentNode();parents_[key]={P(*parent,"width"),P(*parent,"height")};}
    std::string Hit(){if(!Presented())return {};context_.Update();const auto size=context_.GetDimensions();const auto pixel=UiViewport(size.x,size.y).ToPixels(x_,y_);auto* e=context_.GetElementAtPoint({pixel[0],pixel[1]});for(;e;e=e->GetParentNode()){if(e->GetOwnerDocument()!=&session_.Document("selector"))return {};if(e->IsPseudoClassSet("disabled"))return {};const auto name=e->GetAttribute<Rml::String>("data-name","");if(name=="BtnClose"||name.starts_with("BtnRole"))return name;}return {};}
    void Emit(portable::RoleSelectorPointerEvent::Kind kind,const std::string& name){if(input_&&!name.empty()){const auto f=input_;const auto feedback=feedback_;f({kind,name,x_,y_});if(kind==portable::RoleSelectorPointerEvent::Kind::activate&&feedback)feedback(SoundEvent::Clicked);}}
public:
    Selector(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback):context_(c),root_(std::move(root)),session_(c,root_),activated_(std::move(activated)),feedback_(std::move(feedback)){
        portable::DialogAssets assets(std::move(reader));const auto bytes=assets.Read("layouts/RoleSelectorWindow.xml");TiXmlDocument xml;const std::string text(bytes.begin(),bytes.end());xml.Parse(text.c_str());if(xml.Error()||!xml.RootElement())throw std::runtime_error("selector source XML invalid");const auto* node=xml.RootElement()->FirstChildElement("Window");if(!node||!node->Attribute("Name")||std::string_view(node->Attribute("Name"))!="Root")throw std::runtime_error("selector source root missing");for(const auto* p=node->FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))if(p->Attribute("Name")&&std::string_view(p->Attribute("Name"))=="UnifiedMaxSize"){if(!p->Attribute("Value"))throw std::runtime_error("selector source root maximum missing");root_maximum_=detail::ParseSourceRootMaximum(p->Attribute("Value"));}
    }
    ~Selector()override{try{input_={};key_={};SetPresented(false);}catch(...) {}}
    void BindInput(std::function<void(const portable::RoleSelectorPointerEvent&)> input,std::function<void(std::uint32_t)> key)override{PointerCancel();++input_revision_;input_=std::move(input);key_=std::move(key);}
    void BindPointerRelease(std::function<void(const portable::RoleSelectorPointerEvent&)> release)override{PointerCancel();++input_revision_;release_=std::move(release);}
    void SetPresented(bool value)override{PointerCancel();if(value){if(activated_)activated_();Open();state_.presented=true;session_.SetPageVisible("selector",true);session_.Document("selector").PullToFront();}else{state_.presented=false;hover_.clear();if(state_.document_open){session_.Close("selector");context_.Update();state_.document_open=false;}}}
    bool Presented()const noexcept override{return state_.presented;}
    void SetText(std::string_view name,std::string_view value)override{auto& c=state_.controls[std::string(name)];c.text=value;if(state_.document_open)Apply(std::string(name),c);}
    void SetImage(std::string_view name,const portable::UiImage& value)override{auto& c=state_.controls[std::string(name)];c.image=OriginalImageUri(value);if(state_.document_open)Apply(std::string(name),c);}
    void SetVisible(std::string_view name,bool value)override{auto& c=state_.controls[std::string(name)];c.visible=value;if(state_.document_open)Apply(std::string(name),c);}
    bool IsVisible(std::string_view name)override{if(!Presented())return false;context_.Update();auto* e=&E(name);do{if(!e->IsVisible())return false;e=e->GetParentNode();}while(e);return true;}
    void SetSelected(std::string_view name,bool value)override{auto& c=state_.controls[std::string(name)];c.selected=value;if(state_.document_open)Apply(std::string(name),c);}
    std::array<float,4> LocalRectangle(std::string_view name)override{Source(name);const auto key=std::string(name);const auto it=state_.controls.find(key);return it!=state_.controls.end()&&it->second.rectangle?*it->second.rectangle:source_.at(key);}
    std::array<float,2> ParentExtent(std::string_view name)override{Source(name);return parents_.at(std::string(name));}
    void SetPosition(std::string_view name,float x,float y)override{if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("selector position");auto box=LocalRectangle(name);box[0]=std::floor(x+.5f);box[1]=std::floor(y+.5f);auto& c=state_.controls[std::string(name)];c.rectangle=box;if(state_.document_open)Apply(std::string(name),c);}
    void SetWidth(std::string_view name,float width)override{if(!std::isfinite(width)||width<0)throw std::invalid_argument("selector width");auto box=LocalRectangle(name);box[2]=std::floor(width+.5f);auto& c=state_.controls[std::string(name)];c.rectangle=box;if(state_.document_open)Apply(std::string(name),c);}
    std::array<float,4> Rectangle(std::string_view name)override{Open();context_.Update();const auto p=E(name).GetAbsoluteOffset(Rml::BoxArea::Border),d=E(name).GetBox().GetSize(Rml::BoxArea::Border);const auto size=context_.GetDimensions();return UiViewport(size.x,size.y).ToSourceRectangle(p.x,p.y,d.x,d.y);}
    portable::RoleSelectorSnapshot Snapshot()const override{return state_;}
    void Key(std::uint32_t scan)override{const auto keep=shared_from_this();if(Presented()&&key_){const auto f=key_;f(scan);}}
    void Update(float elapsed)override{if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("selector delta");if(!Presented())return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.AdvanceTime(elapsed);context_.Update();}
    void Draw(float elapsed)override{if(!Presented())return;Update(elapsed);context_.Render();}
    void PointerMove(float x,float y)override{const auto keep=shared_from_this();if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("selector pointer");if(!Presented())return;x_=x;y_=y;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);context_.Update();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);session_.DrainEvents();hover_=Hit();Emit(portable::RoleSelectorPointerEvent::Kind::move,hover_);}
    void Activate(std::string_view name)override{
        const auto keep=shared_from_this();if(!Presented()||!IsVisible(name))return;
        if(name!="BtnClose"&&!name.starts_with("BtnRole"))throw std::invalid_argument("selector activation control");
        const auto box=Rectangle(name);const portable::RoleSelectorPointerEvent event{portable::RoleSelectorPointerEvent::Kind::activate,std::string(name),box[0]+box[2]/2,box[1]+box[3]/2};
        const auto epoch=input_revision_;const auto callback=input_;const auto feedback=feedback_;if(callback)callback(event);if(feedback)feedback(SoundEvent::Clicked);
        if(epoch==input_revision_&&release_&&Presented()&&state_.document_open&&IsVisible(event.control)){const auto release=release_;release(event);}
    }
    void PointerDown()override{const auto keep=shared_from_this();if(!Presented()||down_)return;pending_release_=input_revision_;down_=true;pressed_=Hit();context_.ProcessMouseButtonDown(0,0);session_.DrainEvents();}
    void PointerUp()override{
        const auto keep=shared_from_this();const auto pending=std::exchange(pending_release_,{});const auto epoch=input_revision_;
        const auto target=down_?pressed_:Hit();std::exception_ptr error;
        try{if(down_){down_=false;const auto pressed=std::exchange(pressed_,{});const auto hit=Hit();context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();if(!pressed.empty()&&pressed==hit)Emit(portable::RoleSelectorPointerEvent::Kind::activate,pressed);}}catch(...){error=std::current_exception();}
        if(pending&&*pending==epoch&&epoch==input_revision_&&release_&&!target.empty()&&IsVisible(target)){const auto callback=release_;callback({portable::RoleSelectorPointerEvent::Kind::activate,target,x_,y_});}
        if(error)std::rethrow_exception(error);
    }
    void PointerCancel(bool allow_raw_release=false)override{const auto keep=weak_from_this().lock();if(!allow_raw_release){pending_release_.reset();++input_revision_;}pressed_.clear();if(!down_)return;down_=false;if(state_.document_open)session_.SetPageVisible("selector",false);context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();if(state_.document_open)session_.SetPageVisible("selector",state_.presented);}

};
}
std::shared_ptr<portable::RoleSelectorView> CreateRoleSelectorView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated){return CreateRoleSelectorView(c,std::move(root),std::move(reader),std::move(activated),{});}
std::shared_ptr<portable::RoleSelectorView> CreateRoleSelectorView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback){return std::make_shared<Selector>(c,std::move(root),std::move(reader),std::move(activated),std::move(feedback));}
}
