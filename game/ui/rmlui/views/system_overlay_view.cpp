#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/system_overlay_view.h"
#include "mobile_corner_close.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include <tinyxml.h>
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <optional>
#include <map>
#include <utility>
namespace pal4::rmlui {
namespace {
constexpr std::array<const char*,4> pages{"gameInfo","frameToolbar","decorator","sysToolBar"};
constexpr std::array<const char*,5> texts{"staticMoney","staticTime","staticTimeInfo","staticGameTime","staticGameTimeInfo"};
constexpr std::array<const char*,7> buttons{"Property","Magic","Role","Equipment","Task","System","Forging"};
class Overlay final:public portable::SystemOverlayView {
    Rml::Context& context_;std::string root_;Session session_;portable::SystemOverlaySnapshot state_;
    std::function<void(portable::SystemOverlayEvent)> decorations_;std::function<void(unsigned)> toolbar_;bool down_{};
    std::function<void(portable::ToolbarPointerEvent)> toolbar_pointer_;
    std::function<void(SoundEvent)> feedback_;
    portable::UiReader reader_;std::array<portable::UiImage,4> help_images_;
    std::array<std::optional<OriginalImagePixels>,4> help_masks_;
    bool help_precise_{},help_pressed_{};int help_visual_{-1};
    void ReadHelpSource(){
        portable::DialogAssets assets(reader_);const auto bytes=assets.Read("layouts/gameInfo.xml");const std::string text(bytes.begin(),bytes.end());TiXmlDocument xml;xml.Parse(text.c_str());if(xml.Error()||!xml.RootElement())throw std::runtime_error("overlay source gameInfo XML");
        const TiXmlElement* found{};std::function<void(const TiXmlElement*)> visit=[&](const TiXmlElement* node){for(;node;node=node->NextSiblingElement("Window")){if(node->Attribute("Name")&&std::string_view(node->Attribute("Name"))=="btnHelp")found=node;visit(node->FirstChildElement("Window"));}};visit(xml.RootElement()->FirstChildElement("Window"));
        if(!found)throw std::runtime_error("overlay source Help missing");std::map<std::string,std::string> properties;for(const auto* p=found->FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))if(p->Attribute("Name")&&p->Attribute("Value"))properties[p->Attribute("Name")]=p->Attribute("Value");help_precise_=properties["PreciseHitTest"]=="True";
        if(help_precise_){const char* keys[]{"olNormalImage","olHighlightImage","olDisabledImage","olPushedImage"};for(unsigned i=0;i<4;++i){const auto& ref=properties.at(keys[i]);const auto split=ref.find(" image:");if(!ref.starts_with("set:")||split==ref.npos)throw std::runtime_error("overlay Help source image");help_images_[i]=portable::ResolveTutorialImage(assets,ref.substr(4,split-4),ref.substr(split+7));}}
    }
    unsigned HelpImage(){const auto& e=session_.Element(pages[0],"btnHelp");return e.IsPseudoClassSet("disabled")?2:e.IsPseudoClassSet("hover")?(down_&&help_pressed_?3:1):0;}
    bool HelpVisuals(){if(!state_.presented[0]||!state_.document_open[0])return false;const auto state=HelpImage();if(help_visual_==int(state))return false;help_visual_=int(state);auto& e=session_.Element(pages[0],"btnHelp");const char* names[]{"normal","hover","disabled","pressed"};for(unsigned i=0;i<4;++i)if(auto* image=e.QuerySelector(std::string(".")+names[i]))image->SetProperty("display",i==state?"block":"none");if(auto* selected=e.QuerySelector(".selected"))selected->SetProperty("display","none");return true;}
    bool HelpHit(float x,float y){
        if(!state_.presented[0])return false;const auto r=Rectangle(portable::SystemOverlayPanel::info,0);if(x<r[0]||y<r[1]||x>=r[0]+r[2]||y>=r[1]+r[3])return false;if(!help_precise_)return true;
        const auto image=HelpImage();
        auto& mask=help_masks_[image];if(!mask)mask=ReadOriginalImage(reader_,OriginalImageUri(help_images_[image]));return OriginalImageAlphaHit(*mask,(x-r[0])/r[2],(y-r[1])/r[3]);
    }
    void FilterHelp(){if(state_.presented[0]&&state_.document_open[0])session_.Element(pages[0],"btnHelp").SetProperty("pointer-events",HelpHit(x_,y_)?"auto":"none");}
    unsigned pointer_revision_{};std::optional<unsigned> pending_revision_;
    int pressed_toolbar_{-1},hover_toolbar_{-1};float x_{-1},y_{-1};
    int ToolbarHit(float x,float y){if(!state_.presented[3])return -1;
        for(unsigned i=0;i<7;++i)if(state_.enabled[i]){const auto r=Rectangle(portable::SystemOverlayPanel::toolbar,i);if(x>=r[0]&&x<r[0]+r[2]&&y>=r[1]&&y<r[1]+r[3])return int(i);}return -1;}
    void ToolbarPointer(portable::ToolbarPointerEvent::Kind kind,int index){if(index>=0&&toolbar_pointer_){const auto callback=toolbar_pointer_;callback({kind,unsigned(index)});}}
    void Open(unsigned panel){if(state_.document_open.at(panel))return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        const auto key=pages.at(panel);session_.Open(key,root_+"/layouts/"+key+".rml");state_.document_open[panel]=true;
        // Only source buttons intercept input; transparent document canvas passes through.
        session_.Document(key).SetProperty("pointer-events","none");session_.SetPageVisible(key,false);
        if(panel==0){session_.Element(key,"btnHelp").SetProperty("pointer-events","auto");for(unsigned i=0;i<texts.size();++i)if(i!=1&&i!=3)session_.SetText(key,texts[i],state_.text[i]);}
        if(panel==1){
            auto& close=session_.Element(key,"btnClose");
            close.SetProperty("pointer-events","auto");
            detail::ConfigureCornerClose(close);
        }
        if(panel==3)for(unsigned i=0;i<buttons.size();++i){session_.Element(key,buttons[i]).SetProperty("pointer-events","auto");ApplyButton(i);}
    }
    void ApplyButton(unsigned i){if(!state_.document_open[3])return;session_.SetEnabled(pages[3],buttons.at(i),state_.enabled[i]);auto& e=session_.Element(pages[3],buttons[i]);e.SetClass("chosen",state_.selected[i]);e.SetPseudoClass("focus",state_.highlighted[i]);}
    template<class Callback> void Click(Callback callback){const auto feedback=feedback_;std::exception_ptr error;
        try{callback();}catch(...){error=std::current_exception();}try{if(feedback)feedback(SoundEvent::Clicked);}catch(...){if(!error)error=std::current_exception();}if(error)std::rethrow_exception(error);}
    void Events(){for(const auto& event:session_.DrainEvents())if(event.type=="click"){
        if(event.layout==pages[0]&&event.control=="btnHelp"&&state_.presented[0]&&decorations_){const auto callback=decorations_;Click([&]{callback({portable::SystemOverlayEvent::Kind::help,0});});}
        else if(event.layout==pages[1]&&event.control=="btnClose"&&state_.presented[1]&&decorations_){const auto callback=decorations_;Click([&]{callback({portable::SystemOverlayEvent::Kind::close,0});});}
        else if(event.layout==pages[3]&&state_.presented[3]&&toolbar_)for(unsigned i=0;i<buttons.size();++i)if(event.control==buttons[i]&&state_.enabled[i]){const auto callback=toolbar_;Click([&]{callback(i);});break;}
    }}
public:
    Overlay(Rml::Context& context,std::string root,portable::UiReader reader,std::function<void(SoundEvent)> feedback):context_(context),root_(std::move(root)),session_(context,root_),feedback_(std::move(feedback)),reader_(std::move(reader)){if(!reader_)throw std::invalid_argument("overlay requires original resource reader");ReadHelpSource();}
    ~Overlay()override{try{PointerCancel();session_.CloseAll();}catch(...) {}}
    void BindDecorations(std::function<void(portable::SystemOverlayEvent)> f)override{PointerCancel();decorations_=std::move(f);}
    void BindToolbar(std::function<void(unsigned)> f)override{PointerCancel();++pointer_revision_;toolbar_=std::move(f);}
    void BindToolbarPointer(std::function<void(portable::ToolbarPointerEvent)> f)override{PointerCancel();++pointer_revision_;hover_toolbar_=-1;toolbar_pointer_=std::move(f);}
    void SetPresented(portable::SystemOverlayPanel value,bool shown)override{const auto panel=unsigned(value);PointerCancel();if(panel==3&&state_.presented[3]!=shown)hover_toolbar_=-1;state_.presented.at(panel)=shown;
        if(shown){Open(panel);session_.SetPageVisible(pages[panel],true);session_.Document(pages[panel]).PullToFront();}
        else if(state_.document_open[panel]){session_.Close(pages[panel]);context_.Update();state_.document_open[panel]=false;if(panel==0){help_pressed_=false;help_visual_=-1;for(auto& mask:help_masks_)mask.reset();}}}
    // Shared GameInfo writes text to both labels and value controls; its two StaticImage labels render their source background sprites.
    void SetText(unsigned i,std::string_view value)override{state_.text.at(i)=value;if(state_.document_open[0]&&i!=1&&i!=3)session_.SetText(pages[0],texts.at(i),value);}
    void SetToolbarEnabled(unsigned i,bool value)override{state_.enabled.at(i)=value;if(!value&&pressed_toolbar_==int(i))PointerCancel(true);ApplyButton(i);}
    void SetToolbarSelected(unsigned i,bool value)override{state_.selected.at(i)=value;ApplyButton(i);}
    void SetToolbarHighlighted(unsigned i,bool value)override{state_.highlighted.at(i)=value;ApplyButton(i);}
    bool Visible()const noexcept override{return std::any_of(state_.presented.begin(),state_.presented.end(),[](bool value){return value;});}
    portable::SystemOverlaySnapshot Snapshot()const override{return state_;}
    std::array<float,4> Rectangle(portable::SystemOverlayPanel value,unsigned index)override{const auto panel=unsigned(value);Open(panel);context_.Update();
        const auto name=panel==0?"btnHelp":panel==1?"btnClose":panel==3?buttons.at(index):"Root";auto& e=session_.Element(pages.at(panel),name);
        const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border),size=e.GetBox().GetSize(Rml::BoxArea::Border);const auto viewport=context_.GetDimensions();
        return UiViewport(viewport.x,viewport.y).ToSourceRectangle(p.x,p.y,size.x,size.y);}
    bool Hit(float x,float y)override{for(unsigned panel:{0u,1u,3u})if(state_.presented[panel])for(unsigned i=0;i<(panel==3?7u:1u);++i){const auto r=Rectangle(portable::SystemOverlayPanel(panel),i);if(x>=r[0]&&x<r[0]+r[2]&&y>=r[1]&&y<r[1]+r[3]&&(panel!=0||HelpHit(x,y)))return true;}return false;}
    void Update(float elapsed)override{if(!Visible())return;const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.AdvanceTime(elapsed);context_.Update();if(HelpVisuals())context_.Update();}
    void PointerMove(float x,float y)override{
        if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("system overlay pointer");
        const bool moved=x!=x_||y!=y_;x_=x;y_=y;
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);context_.Update();
        FilterHelp();context_.Update();context_.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);Events();HelpVisuals();
        const auto hit=ToolbarHit(x,y);const bool changed=hit!=hover_toolbar_;hover_toolbar_=hit;
        if(moved||changed)ToolbarPointer(portable::ToolbarPointerEvent::Kind::move,hit);
    }
    void ActivateToolbar(unsigned index)override{
        if(index>=buttons.size())throw std::out_of_range("toolbar activation index");if(!state_.presented[3]||!state_.enabled[index])return;
        const auto revision=pointer_revision_;const auto callback=toolbar_;std::exception_ptr error;
        try{Click([&]{if(callback)callback(index);});}catch(...){error=std::current_exception();}
        if(revision==pointer_revision_)try{ToolbarPointer(portable::ToolbarPointerEvent::Kind::release,int(index));}catch(...){if(!error)error=std::current_exception();}
        if(error)std::rethrow_exception(error);
    }
    void PointerDown()override{if(down_)return;help_pressed_=HelpHit(x_,y_);FilterHelp();pending_revision_=pointer_revision_;pressed_toolbar_=ToolbarHit(x_,y_);down_=true;context_.ProcessMouseButtonDown(0,0);Events();HelpVisuals();}
    void PointerUp()override{
        FilterHelp();
        if(state_.presented[3]&&state_.document_open[3]&&feedback_)for(unsigned i=0;i<buttons.size();++i)if(!state_.enabled[i]){const auto r=Rectangle(portable::SystemOverlayPanel::toolbar,i);if(x_>=r[0]&&x_<r[0]+r[2]&&y_>=r[1]&&y_<r[1]+r[3]){const auto feedback=feedback_;feedback(SoundEvent::ClickDenied);break;}}
        const auto pending=std::exchange(pending_revision_,{});const bool was_down=std::exchange(down_,false);
        const auto hit=was_down?std::exchange(pressed_toolbar_,-1):ToolbarHit(x_,y_);
        const auto revision=pointer_revision_;std::exception_ptr error;
        if(was_down)try{context_.ProcessMouseButtonUp(0,0);Events();}catch(...){error=std::current_exception();}help_pressed_=false;HelpVisuals();
        // Original Clicked precedes captured MouseButtonUp. Finish the original
        // listener even if activation hides a page, but never a replacement.
        if((!pending||*pending==revision)&&revision==pointer_revision_)try{ToolbarPointer(portable::ToolbarPointerEvent::Kind::release,hit);}catch(...){if(!error)error=std::current_exception();}
        if(error)std::rethrow_exception(error);
    }
    void PointerCancel(bool allow_raw_release=false)override{
        help_pressed_=false;
        if(!allow_raw_release&&pending_revision_)++pointer_revision_;
        pressed_toolbar_=-1;if(!down_)return;down_=false;
        // Session queues clicks. Drop the canceled release without Hide/Show,
        // which would reorder these four independently layered documents.
        context_.ProcessMouseButtonUp(0,0);session_.DrainEvents();HelpVisuals();
    }
};
}
std::unique_ptr<portable::SystemOverlayView> CreateSystemOverlayView(Rml::Context& context,std::string root,portable::UiReader reader,std::function<void(SoundEvent)> feedback){return std::make_unique<Overlay>(context,std::move(root),std::move(reader),std::move(feedback));}
}
