#include "original_font_source.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/prompt_view.h"
#include "ui/rmlui/views/session.h"
#include "button_feedback.h"
#include "frame_skin_layers.h"
#include "layout_ownership.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include "ui/game/rich_text_layout.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
using portable::PromptControl;
class Prompt final:public portable::PromptView,public std::enable_shared_from_this<Prompt> {
    Rml::Context& context_;Session session_;portable::DialogAssets assets_;
    Input input_;std::function<std::uint64_t()> activate_;
    std::function<void(SoundEvent)> feedback_;std::uint64_t input_revision_{};float x_{},y_{};
    void Feedback(SoundEvent event){const auto callback=feedback_;if(callback)callback(event);}
    std::uint64_t order_{};bool presented_{},down_{};float text_height_{};
    std::string family_;portable::DialogFontMetrics normal_,bold_;
    std::map<PromptControl,portable::UiFrameSkin> frames_;
    static std::string Colour(std::uint32_t argb){char value[10]{};std::snprintf(value,sizeof(value),"#%08x",(argb<<8)|(argb>>24));return value;}
    void Frame(PromptControl id){
        const auto found=frames_.find(id);if(found==frames_.end())return;
        auto& element=Element(id);const auto box=Geometry(id);
        detail::ClearFrameSkinLayers(element);
        auto* before=element.GetFirstChild();
        for(const auto& patch:portable::UiFramePatches(found->second,{0,0,box[2],box[3]})){
            auto image=session_.Document("prompt").CreateElement("img");image->SetAttribute("src",OriginalImageUri(patch.image));
            image->SetAttribute("style","position:absolute;pointer-events:none;left:"+std::to_string(patch.rect[0])+"dp;top:"+std::to_string(patch.rect[1])+
                "dp;width:"+std::to_string(patch.rect[2]-patch.rect[0])+"dp;height:"+std::to_string(patch.rect[3]-patch.rect[1])+"dp;image-color:"+Colour(patch.color)+";");
            element.InsertBefore(std::move(image),before);
        }
    }
    Rml::Element& Element(PromptControl id) const{return const_cast<Session&>(session_).Element("prompt",portable::PromptControlName(id));}
    float Property(Rml::Element& e,const char* name) const {
        const auto* p=e.GetLocalProperty(name);
        if(!p || p->unit!=Rml::Unit::DP)throw std::runtime_error("prompt geometry must use original design pixels");
        return p->Get<float>();
    }
    void Events(){const auto keep=weak_from_this().lock();const auto revision=input_revision_;
        for(const auto& event:session_.DrainEvents()){
            if(revision!=input_revision_)break;
            if(event.type=="click"&&(event.control=="BtOk"||event.control=="BtYes"||event.control=="BtNo"))
                Activate(portable::PromptControlFromName(event.control));
        }
    }
public:
    Prompt(Rml::Context& context,std::string root,portable::UiReader reader,portable::PromptKind kind,
           std::function<std::uint64_t()> activate,std::function<void(SoundEvent)> feedback)
        :context_(context),session_(context,root),assets_(std::move(reader)),activate_(std::move(activate)),feedback_(std::move(feedback)) {
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.Open("prompt",root+"/layouts/"+(kind==portable::PromptKind::common?"CommonDialog.rml":"CommonDialog2.rml"));
        session_.SetPageVisible("prompt",false);
        const auto layout=std::string("layouts/")+(kind==portable::PromptKind::common?"CommonDialog.xml":"CommonDialog2.xml");
        for(const auto id:{PromptControl::message_frame,PromptControl::button_frame}){
            // The two nine-slice skins define their own opacity. An opaque
            // backing here hides the page behind the translucent message.
            // A native nine-slice layer stretches with SetGeometry. Rebuilding
            // it from the original archive would replace the authored artwork.
            if(detail::LayoutOwns(Element(id),"image"))continue;
            frames_.emplace(id,portable::ReadUiFrameSkin(assets_,layout,portable::PromptControlName(id)));Frame(id);
        }
        auto& message=Element(PromptControl::message);const auto font=message.GetAttribute<Rml::String>("data-font","systemBold");
        const int font_size=static_cast<int>(std::lround(Property(message,"font-size")));
        family_="pal4-"+font;normal_=FontMetrics(family_,font_size,*OriginalFontSource(assets_,font));
        bold_=FontMetrics("pal4-systembold",font_size,*OriginalFontSource(assets_,"systemBold"));
        message.SetProperty("pointer-events","none");message.SetProperty("font-kerning","none");message.SetProperty("clip","always");
        context_.Update();
    }
    // The message is a child of its frame. Fade only the skin layers so
    // the message and interactive buttons retain their original contrast.
    void FadeSkipBackground(){
        for(const auto id:{PromptControl::message_frame,PromptControl::button_frame}){
            auto& frame=Element(id);
            for(int i=0;i<frame.GetNumChildren();++i){
                auto* child=frame.GetChild(i);
                if(child->IsClassSet("frame"))child->SetProperty("opacity","0.84");
            }
        }
    }
    ~Prompt() override{try{PointerCancel();session_.CloseAll();}catch(...) {}}
    void BindInput(Input input) override{PointerCancel();++input_revision_;input_=std::move(input);}
    void SetPresented(bool value) override {
        const auto keep=weak_from_this().lock();++input_revision_;
        if(value){order_=activate_();presented_=true;session_.SetPageVisible("prompt",true);session_.Document("prompt").PullToFront();}
        else {PointerCancel();presented_=false;session_.SetPageVisible("prompt",false);}
    }
    bool Presented() const noexcept override{return presented_;}
    std::uint64_t Order() const noexcept override{return order_;}
    void SetVisible(PromptControl id,bool value) override{
        if(id==PromptControl::root)SetPresented(value);else session_.SetVisible("prompt",portable::PromptControlName(id),value);
    }
    bool Visible(PromptControl id) const override {
        if(id==PromptControl::root)return presented_;
        const auto* display=Element(id).GetLocalProperty("display");return !display || display->ToString()!="none";
    }
    bool Disabled(PromptControl id) const override{return Element(id).IsPseudoClassSet("disabled");}
    void SetSelected(PromptControl id,bool selected) override {
        auto& element=Element(id);element.SetPseudoClass("focus",selected);
        // Let :active override keyboard focus while the pointer is down.
        if(element.IsClassSet("hd-prompt-button"))return;
        for(const char* state:{"normal","hover","pressed","disabled"})if(auto* image=element.QuerySelector(std::string(".")+state)) {
            if(selected)image->SetProperty("display",std::string_view(state)=="hover"?"block":"none");else image->RemoveProperty("display");
        }
    }
    void SetText(std::string_view text) override {
        if(text.empty()){
            text_height_=0;
            Element(PromptControl::message).SetInnerRML("");
            return;
        }
        const auto width=Geometry(PromptControl::message)[2];
        // CommonDialog's original FormatEditbox has no forced vertical bar;
        // OLMultiLineEditbox reserves only its five-pixel right text padding.
        const auto lines=portable::LayoutRichText(portable::DecodeDialogUtf8At(text,"prompt"),normal_,bold_,std::max(1.f,width-5),false,
            [&](const std::string& set,const std::string& name){const auto image=portable::ResolveTutorialImage(assets_,set,name);
                return portable::RichTextImage{set,name,image.logical_width,image.logical_height};},0xffffffffu);
        std::string markup;float y=0;text_height_=0;
        for(const auto& line:lines){float x=0;
            for(const auto& run:line.runs){
                if(run.image){const auto image=portable::ResolveTutorialImage(assets_,run.image->set,run.image->name);
                    const float width=run.width*line.height/run.height;
                    markup+="<img src=\""+OriginalImageUri(image)+"\" style=\"position:absolute;pointer-events:none;left:"+std::to_string(x)+
                        "dp;top:"+std::to_string(y)+"dp;width:"+std::to_string(width)+"dp;height:"+std::to_string(line.height)+"dp;\"/>";
                    x+=width;continue;}
                const auto& metrics=run.bold?bold_:normal_;
                markup+="<span style=\"position:absolute;display:block;white-space:pre;left:"+std::to_string(x)+"dp;top:"+
                    std::to_string(y+line.height-metrics.line_spacing-1)+"dp;line-height:"+std::to_string(metrics.line_spacing)+
                    "dp;font-family:"+(run.bold?"pal4-systembold":family_)+";color:"+Colour(run.color.value_or(0xffffffffu))+";\">"+EscapeText(portable::EncodeDialogUtf8(run.text))+"</span>";
                x+=run.width;
            }
            y+=line.height;text_height_+=line.height;
        }
        Element(PromptControl::message).SetInnerRML(markup);
    }
    float TextHeight() const override{return text_height_;}
    std::array<float,4> Geometry(PromptControl id) const override {
        auto& e=Element(id);return {Property(e,"left"),Property(e,"top"),Property(e,"width"),Property(e,"height")};
    }
    std::array<float,2> ParentExtent(PromptControl id) const override {
        if(id==PromptControl::root)return {800,600};
        auto* parent=Element(id).GetParentNode();if(!parent)throw std::logic_error("prompt control parent missing");
        return {Property(*parent,"width"),Property(*parent,"height")};
    }
    void SetGeometry(PromptControl id,std::array<float,4> box) override{
        // CEGUI 0.4.1 Window::setPosition/setSize(Absolute) apply
        // PixelAligned before storing the coordinates, including half pixels.
        for(auto& value:box)value=std::floor(value+0.5f);
        session_.SetRectangle("prompt",portable::PromptControlName(id),box);
        Frame(id);
    }
    void Activate(PromptControl id) override {const auto keep=weak_from_this().lock();
        if(!presented_||!Visible(id)||Disabled(id))return;
        if(input_){const auto callback=input_;callback(false,static_cast<std::uint32_t>(id));}
        if(id==PromptControl::ok||id==PromptControl::yes||id==PromptControl::no)Feedback(SoundEvent::Clicked);
    }
    void Key(std::uint32_t scan) override {const auto keep=weak_from_this().lock();if(input_){const auto callback=input_;callback(true,scan);}}
    void Draw(float elapsed) override {const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.AdvanceTime(elapsed);context_.Update();context_.Render();}
    void PointerMove(float x,float y) override {
        const auto keep=weak_from_this().lock();if(!presented_)return;x_=x;y_=y;
        const auto size=context_.GetDimensions();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);
        context_.Update();context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();
    }
    void PointerDown() override {const auto keep=weak_from_this().lock();if(presented_&&!down_){down_=true;context_.ProcessMouseButtonDown(0,0);Events();}}
    void PointerUp() override {const auto keep=weak_from_this().lock();if(presented_&&detail::DisabledFeedbackButton(context_,session_,"prompt",x_,y_))Feedback(SoundEvent::ClickDenied);if(down_){down_=false;context_.ProcessMouseButtonUp(0,0);Events();}}
    void PointerCancel() override {if(down_){session_.SetPageVisible("prompt",false);context_.ProcessMouseButtonUp(0,0);session_.SetPageVisible("prompt",presented_);session_.DrainEvents();down_=false;}}
};
}
std::shared_ptr<portable::PromptView> CreateSkipPromptView(Rml::Context& context,std::string root,portable::UiReader reader,std::function<std::uint64_t()> activate){
    auto prompt=std::make_shared<Prompt>(context,std::move(root),std::move(reader),portable::PromptKind::common,std::move(activate),nullptr);
    prompt->FadeSkipBackground();
    return prompt;
}
std::shared_ptr<portable::PromptView> CreatePromptView(Rml::Context& context,std::string root,portable::UiReader reader,portable::PromptKind kind,std::function<std::uint64_t()> activate,std::function<void(SoundEvent)> feedback){return std::make_shared<Prompt>(context,std::move(root),std::move(reader),kind,std::move(activate),std::move(feedback));}
std::shared_ptr<portable::PromptView> CreatePromptView(Rml::Context& context,std::string root,portable::UiReader reader,portable::PromptKind kind,std::function<std::uint64_t()> activate){return CreatePromptView(context,std::move(root),std::move(reader),kind,std::move(activate),{});}
}
