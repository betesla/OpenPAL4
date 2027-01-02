#include "original_font_source.h"
#include "ui/rmlui/host/context_geometry.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/text_window_view.h"
#include "frame_skin_layers.h"
#include "layout_ownership.h"
#include "tutorial_backdrop.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/rmlui/views/rich_text_viewport.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/rich_text_layout.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
using namespace portable;
std::string Colour(std::uint32_t argb){char value[10]{};std::snprintf(value,sizeof(value),"#%08x",(argb<<8)|(argb>>24));return value;}
std::string Box(float x,float y,float w,float h){return "position:absolute;left:"+std::to_string(x)+"dp;top:"+std::to_string(y)+"dp;width:"+std::to_string(w)+"dp;height:"+std::to_string(h)+"dp;";}
class TextWindow final:public TextWindowView {
    Rml::Context& context_;std::string root_;Session session_;DialogAssets assets_;TextWindowClose close_;
    TutorialView view_;TutorialPresentation p_;DialogFontMetrics normal_;
    TextWindowSnapshot snapshot_;std::string family_;
    std::unique_ptr<RichTextViewport> viewport_;bool down_{};
    Rml::Vector2i hintViewport_{};
    void PositionHint(){
        const auto& first=p_.patches.front().rect;
        const auto& last=p_.patches.back().rect;
        const float width=last[2]-first[0],height=last[3]-first[1];
        float x=first[0],y=first[1];
        hintViewport_=context_.GetDimensions();
        const bool adaptive=session_.Document("text-window").GetElementById("canvas")->IsClassSet("viewport-canvas");
        if(adaptive || snapshot_.layout=="minimaphintWindow"){
            const UiViewport viewport(hintViewport_.x,hintViewport_.y);
            const auto origin=viewport.ToSource(0,0);
            const auto edge=viewport.ToSource(float(hintViewport_.x),float(hintViewport_.y));
            // Keep the script anchor in source space. Minimap tips may be
            // outside the 4:3 area, so fit them to the actual screen edges.
            x=std::clamp(x,origin[0],std::max(origin[0],edge[0]-width));
            y=std::clamp(y,origin[1],std::max(origin[1],edge[1]-height));
            if(adaptive){x-=origin[0];y-=origin[1];}
        }
        session_.SetRectangle("text-window","ImgFrame",{x,y,width,height});
    }
    void Hint(){
        auto& frame=session_.Element("text-window","ImgFrame");auto& edit=session_.Element("text-window","EditMessage");
        edit.SetInnerRML("");const auto text=DecodeDialogUtf8At(p_.text,"text-window");
        std::vector<std::pair<std::size_t,std::size_t>> rows;std::size_t begin=0;float width=1;
        for(std::size_t i=0;i<=text.size();++i)if(i==text.size()||text[i]=='\n'){rows.push_back({begin,i});width=std::max(width,normal_.extent(std::u32string_view(text).substr(begin,i-begin)));begin=i+1;}
        ResizeHintPresentation(p_,width,normal_.line_spacing*float(rows.size())+p_.line_space*float(rows.size()-1));
        const auto& bounds=p_.patches.front().rect;
        PositionHint();
        session_.SetRectangle("text-window","EditMessage",{p_.text_rect[0]-bounds[0],p_.text_rect[1]-bounds[1],p_.text_rect[2]-p_.text_rect[0],p_.text_rect[3]-p_.text_rect[1]});
        if(!detail::LayoutOwns(frame,"image")){
            detail::ClearFrameSkinLayers(frame);
            for(const auto& patch:p_.patches){
                auto image=session_.Document("text-window").CreateElement("img");
                image->SetAttribute("src",OriginalImageUri(patch.image));
                image->SetAttribute("style",Box(patch.rect[0]-bounds[0],patch.rect[1]-bounds[1],patch.rect[2]-patch.rect[0],patch.rect[3]-patch.rect[1])+"image-color:"+Colour(patch.color)+";pointer-events:none;");
                frame.InsertBefore(std::move(image),&edit);
            }
        }
        std::string markup;unsigned line{};
        for(const auto& [start,end]:rows){snapshot_.lines.push_back(EncodeDialogUtf8(std::u32string_view(text).substr(start,end-start)));
            for(const auto& run:p_.text_runs){const auto first=std::max<std::size_t>(run.begin,start),last=std::min<std::size_t>(run.end,end);if(first>=last)continue;
                markup+="<span style=\"position:absolute;display:block;white-space:pre;left:"+std::to_string(normal_.extent(std::u32string_view(text).substr(start,first-start)))+"dp;top:"+std::to_string(line*(normal_.line_spacing+p_.line_space))+"dp;line-height:"+std::to_string(normal_.line_spacing)+"dp;color:"+Colour(run.color)+";\">"+EscapeText(EncodeDialogUtf8(std::u32string_view(text).substr(first,last-first)))+"</span>";
            }++line;
        }
        edit.SetInnerRML(markup);edit.SetProperty("font-kerning","none");
        snapshot_.viewport_width=p_.text_rect[2]-p_.text_rect[0];snapshot_.viewport_height=p_.text_rect[3]-p_.text_rect[1];snapshot_.content_height=snapshot_.viewport_height;
    }
    void Events(){for(const auto& event:session_.DrainEvents())if(event.type=="click"&&event.control=="BtnOk"&&!snapshot_.hint){if(close_(view_.generation,view_.id)){Close();break;}}}
public:
    TextWindow(Rml::Context& context,std::string root,UiReader reader,TextWindowClose close):context_(context),root_(std::move(root)),session_(context,root_),assets_(std::move(reader)),close_(std::move(close)){if(!close_)throw std::invalid_argument("missing text window close callback");}
    ~TextWindow() override{try{Close();}catch(...) {}}
    void Prepare(const TutorialView& view,const TutorialPresentation& presentation) override{
        if(!view.visible){Close();return;}
        if(snapshot_.visible&&view_.generation==view.generation&&view_.id==view.id&&view_.revision==view.revision)return;
        Close();view_=view;p_=presentation;snapshot_.visible=true;snapshot_.hint=p_.button.member.empty();
        snapshot_.layout=p_.layout.empty()?(snapshot_.hint?"hintWindow":"TutorialWindow"):p_.layout;
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.Open("text-window",root_+"/layouts/"+(p_.layout.empty()?(snapshot_.hint?"hintWindow.rml":"TutorialWindow.rml"):p_.layout+".rml"));
        const auto& edit=session_.Element("text-window",snapshot_.hint?"EditMessage":"EditInfo");const auto font_name=edit.GetAttribute<Rml::String>("data-font","system");family_="pal4-"+font_name;
        if(snapshot_.hint){
            session_.Document("text-window").SetProperty("pointer-events","none");
            session_.Element("text-window","ImgFrame").SetProperty("pointer-events","none");
            session_.Element("text-window","EditMessage").SetProperty("pointer-events","none");
            normal_=FontMetrics(family_,int(std::lround(p_.font_size)),*OriginalFontSource(assets_,font_name));Hint();}else {
            viewport_=std::make_unique<RichTextViewport>(session_,assets_,"text-window","EditInfo");viewport_->Prepare(p_,view_.source);
            for(const auto& patch:p_.patches)if(!patch.control.empty())if(auto* image=session_.Element("text-window",patch.control).QuerySelector(".normal"))image->SetProperty("image-color",Colour(patch.color));
            if(snapshot_.layout=="TutorialWindow")
                detail::ExpandLegacyTutorialBackdrop(session_.Document("text-window"));
        }context_.Update();
    }
    void Update(float elapsed) override{
        if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid text window delta");
        if(!snapshot_.visible)return;
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        if(snapshot_.hint && hintViewport_!=size)PositionHint();
        session_.AdvanceTime(elapsed);context_.Update();
    }
    void Draw(float elapsed) override{
        if(!snapshot_.visible)return;Update(elapsed);RenderUiContext(context_);
    }
    void Close() override{
        if(!snapshot_.visible)return;
        PointerCancel();viewport_.reset();session_.Close("text-window");snapshot_={};view_={};
    }
    void Scroll(float pixels) override{if(viewport_)viewport_->Scroll(pixels);}
    TextWindowSnapshot Snapshot() const override{return viewport_?viewport_->Snapshot():snapshot_;}
    void PointerMove(float x,float y) override{
        if(!snapshot_.visible)return;
        if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("invalid text window pointer");
        if(viewport_)viewport_->PointerMove(x,y);
        const auto size=context_.GetDimensions();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);
        context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();
    }
    void PointerDown() override{if(!snapshot_.visible||down_)return;down_=true;if(viewport_)viewport_->PointerDown();context_.ProcessMouseButtonDown(0,0);Events();}
    void PointerUp() override{if(!snapshot_.visible||!down_)return;down_=false;if(viewport_)viewport_->PointerUp();context_.ProcessMouseButtonUp(0,0);Events();}
    void PointerCancel() override{if(!snapshot_.visible||!down_)return;session_.SetPageVisible("text-window",false);context_.ProcessMouseButtonUp(0,0);session_.SetPageVisible("text-window",true);session_.DrainEvents();down_=false;if(viewport_)viewport_->PointerCancel();}

};
}
std::unique_ptr<portable::TextWindowView> CreateTextWindowView(Rml::Context& context,std::string root,portable::UiReader reader,TextWindowClose close){return std::make_unique<TextWindow>(context,std::move(root),std::move(reader),std::move(close));}
}
