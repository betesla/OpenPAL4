#include "original_font_source.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/introduction_view.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/rmlui/views/rich_text_viewport.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
class Introduction final:public portable::IntroductionView {
    Rml::Context& context_;std::string root_;Session session_;portable::DialogAssets assets_;
    portable::TutorialPresentation style_;std::unique_ptr<RichTextViewport> text_;Click click_;bool open_{},down_{},abandoned_{};
    void Events(){for(const auto& e:session_.DrainEvents())if(e.type=="click"&&click_)click_(e.control);}
public:
    Introduction(Rml::Context& c,std::string root,portable::UiReader reader):context_(c),root_(std::move(root)),session_(c,root_),assets_(std::move(reader)){}
    ~Introduction() override{try{Close();}catch(...) {}}
    void Open(Click click) override{
        if(open_||abandoned_)throw std::logic_error("introduction view cannot open");
        style_=portable::PrepareTextPanelPresentation(assets_,"layouts/IntroductionWindow.xml","EditInfo");
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.Open("about",root_+"/layouts/IntroductionWindow.rml");
        text_=std::make_unique<RichTextViewport>(session_,assets_,"about","EditInfo");click_=std::move(click);open_=true;context_.Update();
    }
    void Close() override{if(!open_)return;PointerCancel();text_.reset();session_.Close("about");click_={};open_=false;}
    void Draw(float elapsed) override{
        if(!open_||abandoned_)throw std::logic_error("introduction view closed");
        if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid introduction delta");
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.AdvanceTime(elapsed);context_.Update();context_.Render();
    }
    void AbandonGraphics() noexcept override{abandoned_=true;}
    void SetText(std::string_view value) override{text_->Prepare(style_,value);}
    void SetButtonText(std::string_view name,std::string_view value) override{
        session_.SetText("about",name,value);auto& button=session_.Element("about",name);auto* content=button.QuerySelector(".content");
        const auto font=button.GetAttribute<Rml::String>("data-font","system");const auto metrics=FontMetrics("pal4-"+font,int(std::lround(style_.font_size)),*OriginalFontSource(assets_,font));
        const auto* height=button.GetLocalProperty("height");if(!height||height->unit!=Rml::Unit::DP)throw std::runtime_error("introduction button must use original design height");
        // Match the existing Oiram MenuButton text area, including its -1 offset.
        content->SetProperty("text-align","center");content->SetProperty("white-space","pre");
        content->SetProperty("top",std::to_string((height->Get<float>()-metrics.line_spacing)*.5f-1)+"dp");
        content->SetProperty("height",std::to_string(metrics.line_spacing)+"dp");content->SetProperty("line-height",std::to_string(metrics.line_spacing)+"dp");
    }
    void SetVisible(std::string_view name,bool v) override{session_.SetVisible("about",name,v);}
    void SetEnabled(std::string_view name,bool v) override{session_.SetEnabled("about",name,v);}
    void SetSelected(std::string_view name,bool v) override{
        auto& button=session_.Element("about",name);button.SetPseudoClass("focus",v);
        // Selection is semantic state. RML/RCSS owns the skin and text colour.
        button.SetClass("chosen",v);
    }
    void PointerMove(float x,float y) override{
        if(!open_)return;if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("invalid introduction pointer");
        text_->PointerMove(x,y);const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);context_.Update();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);
        context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();
    }
    void PointerDown() override{if(!open_||down_)return;down_=true;text_->PointerDown();context_.ProcessMouseButtonDown(0,0);Events();}
    void PointerUp() override{if(!open_||!down_)return;down_=false;text_->PointerUp();context_.ProcessMouseButtonUp(0,0);Events();}
    void PointerCancel() override{if(!open_||!down_)return;session_.SetPageVisible("about",false);context_.ProcessMouseButtonUp(0,0);session_.SetPageVisible("about",true);session_.DrainEvents();down_=false;text_->PointerCancel();}
    void Scroll(float pixels) override{if(text_)text_->Scroll(pixels);}
    portable::TextWindowSnapshot TextSnapshot() const override{return text_?text_->Snapshot():portable::TextWindowSnapshot{};}
};
}
std::unique_ptr<portable::IntroductionView> CreateIntroductionView(Rml::Context& context,std::string root,portable::UiReader reader){return std::make_unique<Introduction>(context,std::move(root),std::move(reader));}
}
