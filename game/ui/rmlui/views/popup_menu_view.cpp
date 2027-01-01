#include "original_font_source.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/popup_menu_view.h"
#include "frame_skin_layers.h"
#include "layout_ownership.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
class Popup final:public portable::PopupMenuView,public std::enable_shared_from_this<Popup> {
    Rml::Context& context_;std::string root_;Session session_;portable::DialogAssets assets_;portable::UiFrameSkin frame_;
    portable::PopupMenuSnapshot state_;std::vector<Rml::Element*> buttons_;
    std::function<void(std::optional<unsigned>)> input_;std::function<void(unsigned)> key_;std::function<void()> activated_;
    std::map<std::string,std::array<float,4>> source_;
    bool down_{};float line_spacing_{},x_{},y_{};
    Rml::Vector2i layout_size_{};
    std::function<void(SoundEvent)> feedback_;
    Rml::Element& Panel(){return session_.Element("popup","PanelMenu");}
    static float P(Rml::Element& e,const char* key){const auto* p=e.GetLocalProperty(key);if(!p||p->unit!=Rml::Unit::DP)throw std::runtime_error("popup requires source design pixels");return p->Get<float>();}
    static std::string Colour(unsigned argb){char text[10]{};std::snprintf(text,sizeof(text),"#%08x",(argb<<8)|(argb>>24));return text;}
    void Frame(){auto& panel=Panel();
        if(detail::LayoutOwns(panel,"image"))return;
        detail::ClearFrameSkinLayers(panel);
        auto* before=panel.GetFirstChild();for(const auto& patch:portable::UiFramePatches(frame_,{0,0,P(panel,"width"),state_.height})){
            auto image=session_.Document("popup").CreateElement("img");image->SetAttribute("src",OriginalImageUri(patch.image));
            image->SetAttribute("style","position:absolute;pointer-events:none;left:"+std::to_string(patch.rect[0])+"dp;top:"+std::to_string(patch.rect[1])+"dp;width:"+std::to_string(patch.rect[2]-patch.rect[0])+"dp;height:"+std::to_string(patch.rect[3]-patch.rect[1])+"dp;image-color:"+Colour(patch.color)+";");panel.InsertBefore(std::move(image),before);}}
    void Entries(){for(auto* button:buttons_)Panel().RemoveChild(button);buttons_.clear();auto& model=session_.Element("popup","BtnModel");
        const auto [left,top,width,height]=source_.at("BtnModel");
        for(unsigned i=0;i<state_.entries.size();++i){auto button=model.Clone();button->RemoveAttribute("id");button->SetAttribute("data-name","popItem_"+std::to_string(i));button->SetProperty("display","block");
            // Renaming the clone no longer matches the source BtnModel selectors.
            button->SetProperty("left",std::to_string(left)+"dp");
            button->SetProperty("top",std::to_string(top+height*i)+"dp");
            button->SetProperty("width",std::to_string(width)+"dp");
            button->SetProperty("height",std::to_string(height)+"dp");
            for(const char* property:{"font-family","font-size"})
                if(const auto* value=model.GetLocalProperty(property))button->SetProperty(property,value->ToString());
            button->SetProperty("color",state_.entries[i].enabled?"#000000":"#4c4c4c");button->SetProperty("pointer-events",state_.entries[i].enabled?"auto":"none");button->SetPseudoClass("disabled",!state_.entries[i].enabled);button->SetPseudoClass("focus",state_.entries[i].highlighted);
            auto* content=button->QuerySelector(".content");content->SetProperty("text-align","center");content->SetProperty("white-space","pre");content->SetProperty("font-kerning","none");content->SetProperty("top",std::to_string((P(model,"height")-line_spacing_)/2-1)+"dp");content->SetProperty("line-height",std::to_string(line_spacing_)+"dp");content->SetProperty("height",std::to_string(line_spacing_)+"dp");content->SetInnerRML(EscapeText(state_.entries[i].text));buttons_.push_back(Panel().AppendChild(std::move(button)));}}
    void Open(){if(state_.document_open)return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.Open("popup",root_+"/layouts/menuWindow.rml");state_.document_open=true;
        if(source_.empty())for(const auto* name:{"Root","PanelMenu","BtnModel"}){auto& e=session_.Element("popup",name);source_[name]={P(e,"left"),P(e,"top"),P(e,"width"),P(e,"height")};}
        session_.Document("popup").SetProperty("pointer-events","auto");session_.Element("popup","Root").SetProperty("pointer-events","auto");Panel().SetProperty("pointer-events","auto");
        session_.SetVisible("popup","BtnModel",false);session_.SetEnabled("popup","BtnModel",false);session_.SetPageVisible("popup",false);
        auto& model=session_.Element("popup","BtnModel");const auto font=model.GetAttribute<Rml::String>("data-font","system");line_spacing_=FontMetrics("pal4-"+font,int(std::lround(P(model,"font-size"))),*OriginalFontSource(assets_,font)).line_spacing;
        if(!state_.height)state_.height=P(Panel(),"height");ApplyGeometry();Entries();}
    void ApplyGeometry(){
        auto& root=session_.Element("popup","Root");
        auto& panel=Panel();
        auto x=state_.x,y=state_.y;
        layout_size_=context_.GetDimensions();
        if(detail::LayoutOwns(root,"width") && detail::LayoutOwns(root,"height")){
            // Positions arrive in centered game coordinates. Fit the whole
            // list in the physical viewport even on the extended side rails.
            root.SetProperty("width","100%");
            root.SetProperty("height","100%");
            const UiViewport viewport(layout_size_.x,layout_size_.y);
            const auto pixel=viewport.ToPixels(x,y);
            const auto scale=viewport.Scale();
            x=std::clamp(pixel[0]/scale,0.f,std::max(0.f,layout_size_.x/scale-P(panel,"width")));
            y=std::clamp(pixel[1]/scale,0.f,std::max(0.f,layout_size_.y/scale-state_.height));
        }
        panel.SetProperty("left",std::to_string(x)+"dp");
        panel.SetProperty("top",std::to_string(y)+"dp");
        panel.SetProperty("height",std::to_string(state_.height)+"dp");
        Frame();
    }
    void Events(){for(const auto& event:session_.DrainEvents())if(event.type=="click"&&input_&&Presented()){
        std::optional<unsigned> index;if(event.control.starts_with("popItem_"))index=unsigned(std::stoul(event.control.substr(8)));
        if(index&&(*index>=state_.entries.size()||!state_.entries[*index].enabled))continue;
        const auto callback=input_;const auto feedback=feedback_;callback(index);if(index&&feedback)feedback(SoundEvent::Clicked);break;}}
public:
    Popup(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback):context_(c),root_(std::move(root)),session_(c,root_),assets_(std::move(reader)),frame_(portable::ReadUiFrameSkin(assets_,"layouts/menuWindow.xml","PanelMenu")),activated_(std::move(activated)),feedback_(std::move(feedback)){}
    ~Popup()override{try{input_={};key_={};PointerCancel();session_.CloseAll();}catch(...) {}}
    void BindInput(std::function<void(std::optional<unsigned>)> f,std::function<void(unsigned)> key)override{PointerCancel();input_=std::move(f);key_=std::move(key);}
    void SetEntries(const std::vector<portable::PopupMenuEntry>& entries)override{if(Presented())throw std::logic_error("popup entries immutable while shown");state_.entries=entries;if(state_.document_open)Entries();}
    void SetHeight(float height)override{if(!std::isfinite(height)||height<0)throw std::invalid_argument("popup height");state_.height=height;if(state_.document_open)ApplyGeometry();}
    void SetPosition(float x,float y)override{if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("popup position");state_.x=x;state_.y=y;if(state_.document_open)ApplyGeometry();}
    void SetHighlighted(unsigned i,bool value)override{state_.entries.at(i).highlighted=value;if(state_.document_open)buttons_.at(i)->SetPseudoClass("focus",value);}
    void SetPresented(bool shown)override{PointerCancel();if(shown){if(activated_)activated_();Open();state_.presented=true;session_.SetPageVisible("popup",true);session_.Document("popup").PullToFront();}
        else{state_.presented=false;if(state_.document_open){session_.Close("popup");context_.Update();state_.document_open=false;buttons_.clear();}}}
    bool Presented()const noexcept override{return state_.presented;}
    portable::PopupMenuSnapshot Snapshot()const override{return state_;}
    std::array<float,4> Rectangle(std::optional<unsigned> i)override{Open();context_.Update();auto& e=i?*buttons_.at(*i):Panel();const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border),s=e.GetBox().GetSize(Rml::BoxArea::Border);const auto size=context_.GetDimensions();return UiViewport(size.x,size.y).ToSourceRectangle(p.x,p.y,s.x,s.y);}
    std::array<float,4> SourceRectangle(std::string_view name)override{Open();return source_.at(std::string(name));}
    void Key(unsigned scan)override{const auto keep=shared_from_this();if(Presented()&&key_){const auto callback=key_;callback(scan);}}
    void Draw(float elapsed)override{if(!Presented())return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);if(size!=layout_size_)ApplyGeometry();session_.AdvanceTime(elapsed);context_.Update();context_.Render();}
    void PointerMove(float x,float y)override{const auto keep=shared_from_this();if(!Presented())return;x_=x;y_=y;if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("popup pointer");const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);context_.Update();context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();}
    void Activate(unsigned index)override{const auto keep=shared_from_this();if(!Presented())return;if(index>=state_.entries.size())throw std::out_of_range("popup activation entry");const auto feedback=feedback_;if(!state_.entries[index].enabled){if(feedback)feedback(SoundEvent::ClickDenied);return;}const auto callback=input_;if(callback)callback(index);if(feedback)feedback(SoundEvent::Clicked);}
    void PointerDown()override{const auto keep=shared_from_this();if(!Presented()||down_)return;down_=true;context_.ProcessMouseButtonDown(0,0);Events();}
    void PointerUp()override{const auto keep=shared_from_this();if(Presented()&&state_.document_open&&feedback_){for(unsigned i=0;i<state_.entries.size();++i)if(!state_.entries[i].enabled){const auto r=Rectangle(i);if(x_>=r[0]&&x_<r[0]+r[2]&&y_>=r[1]&&y_<r[1]+r[3]){const auto feedback=feedback_;feedback(SoundEvent::ClickDenied);break;}}}if(!down_)return;down_=false;context_.ProcessMouseButtonUp(0,0);Events();}
    void PointerCancel()override{if(!down_)return;down_=false;if(state_.document_open)session_.SetPageVisible("popup",false);context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();if(state_.document_open)session_.SetPageVisible("popup",state_.presented);}
};
}
std::shared_ptr<portable::PopupMenuView> CreatePopupMenuView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated){return CreatePopupMenuView(c,std::move(root),std::move(reader),std::move(activated),{});}
std::shared_ptr<portable::PopupMenuView> CreatePopupMenuView(Rml::Context& c,std::string root,portable::UiReader reader,std::function<void()> activated,std::function<void(SoundEvent)> feedback){return std::make_shared<Popup>(c,std::move(root),std::move(reader),std::move(activated),std::move(feedback));}
}
