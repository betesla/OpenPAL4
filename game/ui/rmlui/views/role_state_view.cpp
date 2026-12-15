#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/role_state_view.h"
#include "ui/rmlui/views/session.h"
#include "layout_ownership.h"
#include "role_level.h"
#include "role_portrait_variant.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/dialog_layout.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace pal4::rmlui {
namespace {
class RoleView final:public portable::RoleStateView,public std::enable_shared_from_this<RoleView> {
    Rml::Context& context_;std::string root_;Session session_;
    std::map<std::string,float> source_widths_;portable::RoleStateSnapshot state_;
    std::function<void(const portable::RoleStatePointerEvent&)> input_;std::function<void()> activated_;
    std::uint64_t input_revision_{};
    std::string hover_,pressed_;bool down_{};float x_{},y_{};
    static bool Interactive(std::string_view name){return name.starts_with("RolePanel")||name.starts_with("baise");}
    void Emit(portable::RoleStatePointerEvent::Kind kind,const std::string& control){if(input_&&!control.empty()){const auto callback=input_;callback({kind,control,x_,y_});}}
    void Text(const std::string& name,const portable::RoleStateControl& value){
        if(value.level){
            detail::ApplyRoleLevel(session_.Element("role",name),*value.level);
            return;
        }
        if(value.text)session_.SetText("role",name,*value.text);
    }
    void Apply(const std::string& name,const portable::RoleStateControl& c){
        if(c.visible)session_.SetVisible("role",name,*c.visible);
        if(c.enabled)session_.SetEnabled("role",name,*c.enabled);
        if(c.width)session_.Element("role",name).SetProperty("width",std::to_string(*c.width)+"dp");
        auto& e=session_.Element("role",name);
        if(c.variant && !detail::UsesSourceRolePortrait(e,name,*c.variant))session_.SetVariant("role",name,*c.variant);
        if(c.caption_appearance){e.SetClass("role-name-selected",*c.caption_appearance==UiCaptionAppearance::selected);e.SetClass("role-name-hover",*c.caption_appearance==UiCaptionAppearance::hovered);}
        if(c.image&&!detail::LayoutOwns(e,"image")){if(c.image->empty()){if(auto* normal=e.QuerySelector(".normal"))normal->SetProperty("display","none");}
            else{session_.SetImage("role",name,*c.image);e.QuerySelector(".normal")->SetProperty("display","block");}}
    }
    void Open(){if(state_.document_open)return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.Open("role",root_+"/layouts/RoleStateWindow.rml");session_.Document("role").SetProperty("pointer-events","none");
        // These source StaticImages receive original mouse subscriptions; the
        // generic conversion leaves non-button images transparent to input.
        for(unsigned i=1;i<=4;++i)for(const char* stem:{"RolePanel","baise"})session_.Element("role",std::string(stem)+std::to_string(i)).SetProperty("pointer-events","auto");
        state_.document_open=true;session_.SetPageVisible("role",false);
        for(const auto& [name,c]:state_.controls)Apply(name,c);
        context_.Update();for(const auto& [name,c]:state_.controls)Text(name,c);
    }
public:
    RoleView(Rml::Context& c,std::string root,portable::UiReader,std::function<void()> activated)
        :context_(c),root_(std::move(root)),session_(c,root_),activated_(std::move(activated)){}
    ~RoleView()override{try{input_={};PointerCancel();session_.CloseAll();}catch(...) {}}
    void BindInput(std::function<void(const portable::RoleStatePointerEvent&)> f)override{PointerCancel();++input_revision_;hover_.clear();input_=std::move(f);}
    void SetPresented(bool value)override{const auto keep=weak_from_this().lock();++input_revision_;PointerCancel();if(value){if(activated_)activated_();Open();state_.presented=true;session_.SetPageVisible("role",true);session_.Document("role").PullToFront();}
        else{state_.presented=false;hover_.clear();if(state_.document_open){session_.Close("role");context_.Update();state_.document_open=false;}}}
    bool Presented()const noexcept override{return state_.presented;}
    void SetLevel(std::string_view name,int level)override{auto& c=state_.controls[std::string(name)];c.level=level;if(state_.document_open)Text(std::string(name),c);}
    void SetText(std::string_view name,std::string_view text)override{auto& c=state_.controls[std::string(name)];c.text=text;if(state_.document_open){context_.Update();Text(std::string(name),c);}}
    void SetImage(std::string_view name,std::optional<portable::UiImage> image)override{auto& c=state_.controls[std::string(name)];c.image=image?OriginalImageUri(*image):"";if(state_.document_open)Apply(std::string(name),c);}
    void SetVariant(std::string_view name,unsigned value)override{auto& c=state_.controls[std::string(name)];c.variant=value;if(state_.document_open)Apply(std::string(name),c);}
    void SetCaptionAppearance(std::string_view name,UiCaptionAppearance appearance)override{
        if(appearance!=UiCaptionAppearance::normal&&appearance!=UiCaptionAppearance::selected&&appearance!=UiCaptionAppearance::hovered)throw std::invalid_argument("role caption appearance");
        auto& c=state_.controls[std::string(name)];c.caption_appearance=appearance;
        if(state_.document_open)Apply(std::string(name),c);
    }
    void SetVisible(std::string_view name,bool value)override{auto& c=state_.controls[std::string(name)];c.visible=value;if(state_.document_open)Apply(std::string(name),c);}
    bool IsVisible(std::string_view name,bool recursive)override{if(!state_.document_open)return false;auto* e=&session_.Element("role",name);do{if(!e->IsVisible())return false;e=e->GetParentNode();}while(recursive&&e);return true;}
    void SetEnabled(std::string_view name,bool value)override{auto& c=state_.controls[std::string(name)];c.enabled=value;if(state_.document_open)Apply(std::string(name),c);}
    float SourceWidth(std::string_view name)override{Open();const auto key=std::string(name);if(auto it=source_widths_.find(key);it!=source_widths_.end())return it->second;const auto* p=session_.Element("role",name).GetLocalProperty("width");if(!p||p->unit!=Rml::Unit::DP)throw std::runtime_error("role source width must use design pixels");const auto width=p->Get<float>();source_widths_[key]=width;return width;}
    void SetWidth(std::string_view name,float width)override{if(!std::isfinite(width)||width<0)throw std::invalid_argument("role bar width");auto& c=state_.controls[std::string(name)];c.width=width;if(state_.document_open)Apply(std::string(name),c);}
    void SetFont(std::string_view name,std::string_view font)override{if(font!="Level_font")throw std::invalid_argument("role font");auto& c=state_.controls[std::string(name)];c.font=font;if(state_.document_open){context_.Update();Text(std::string(name),c);}}
    void SetFormatting(std::string_view name,unsigned h,unsigned v)override{if(h>2||v>2)throw std::invalid_argument("role formatting");auto& c=state_.controls[std::string(name)];c.horizontal=h;c.vertical=v;if(state_.document_open){context_.Update();Text(std::string(name),c);}}
    portable::RoleStateSnapshot Snapshot()const override{return state_;}
    std::array<float,4> Rectangle(std::string_view name)override{Open();context_.Update();auto& e=session_.Element("role",name);const auto pos=e.GetAbsoluteOffset(Rml::BoxArea::Border),size=e.GetBox().GetSize(Rml::BoxArea::Border);const auto viewport=context_.GetDimensions();return UiViewport(viewport.x,viewport.y).ToSourceRectangle(pos.x,pos.y,size.x,size.y);}
    std::string HitControl(float x,float y)override{if(!Presented())return {};const auto viewport=context_.GetDimensions();const auto pixel=UiViewport(viewport.x,viewport.y).ToPixels(x,y);context_.Update();auto* e=context_.GetElementAtPoint({pixel[0],pixel[1]});
        for(;e;e=e->GetParentNode()){if(e->GetOwnerDocument()!=&session_.Document("role"))return {};const auto name=e->GetAttribute<Rml::String>("data-name","");if(!name.empty())return name;}return {};}
    std::string CapturedControl()const override{return down_?pressed_:"";}
    void Draw(float elapsed)override{if(!Presented())return;const auto viewport=context_.GetDimensions();session_.Resize(viewport.x,viewport.y);session_.AdvanceTime(elapsed);context_.Update();context_.Render();}
    void PointerMove(float x,float y)override{const auto keep=weak_from_this().lock();if(!Presented())return;const auto revision=input_revision_;if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("role pointer");x_=x;y_=y;const auto viewport=context_.GetDimensions();session_.Resize(viewport.x,viewport.y);const auto pixel=UiViewport(viewport.x,viewport.y).ToPixels(x,y);context_.Update();context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);
        auto hit=HitControl(x,y);if(!Interactive(hit))hit.clear();if(hit!=hover_){const auto old=std::exchange(hover_,hit);Emit(portable::RoleStatePointerEvent::Kind::leave,old);}if(revision!=input_revision_||!Presented())return;Emit(portable::RoleStatePointerEvent::Kind::move,hover_);}
    void PointerDown()override{const auto keep=weak_from_this().lock();if(!Presented()||down_)return;pressed_=hover_;down_=true;context_.ProcessMouseButtonDown(0,0);session_.DrainEvents();}
    void PointerUp()override{const auto keep=weak_from_this().lock();if(!down_)return;const auto pressed=std::exchange(pressed_,{});down_=false;context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();if(!pressed.empty()&&pressed==hover_)Emit(portable::RoleStatePointerEvent::Kind::activate,pressed);}
    void PointerCancel()override{if(!down_)return;pressed_.clear();down_=false;if(state_.document_open)session_.SetPageVisible("role",false);context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();if(state_.document_open)session_.SetPageVisible("role",state_.presented);}
};
}
std::shared_ptr<portable::RoleStateView> CreateRoleStateView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated){return std::make_shared<RoleView>(c,std::move(root),std::move(reader),std::move(activated));}
}
