#include "overlay_captions.h"
#include "ui/rmlui/views/viewport.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include <stdexcept>

namespace pal4::rmlui::detail {
class OverlayCaptions::Impl {
public:
    std::string name;Rml::Context* context{};Rml::ElementDocument* document{};
    Rml::Element* clip{};Rml::Element* space{};Rml::Element* canvas{};
    Rml::Element* active{};std::map<std::string,Rml::Element*> captions;
    explicit Impl(const std::string& root){
        static std::uint64_t next{};name="pal4-authored-overlay-"+std::to_string(++next);
        context=Rml::CreateContext(name,{800,600});if(!context)throw std::runtime_error("cannot create caption context");
        try{
            context->SetDensityIndependentPixelRatio(1.f);
            document=context->LoadDocument((std::filesystem::path(root)/"layouts/OverlayCaptions.rml").generic_string());
            if(!document)throw std::runtime_error("authored overlay document missing");
            clip=document->GetElementById("caption-clip");if(!clip)throw std::runtime_error("authored overlay clip missing");
            space=document->GetElementById("caption-space");canvas=document->GetElementById("caption-canvas");
            if(!space||!canvas)throw std::runtime_error("authored overlay coordinate canvas missing");
            Rml::ElementList nodes;document->QuerySelectorAll(nodes,"[data-caption]");
            for(auto* node:nodes){
                const auto key=node->GetAttribute<Rml::String>("data-caption","");
                if(key.empty()||!captions.emplace(key,node).second)throw std::runtime_error("duplicate authored overlay caption");
                node->SetClass("is-active",false);
            }
            document->Show(Rml::ModalFlag::None,Rml::FocusFlag::None);
        }catch(...){Rml::RemoveContext(name);context=nullptr;throw;}
    }
    ~Impl(){if(context)Rml::RemoveContext(name);}
};
OverlayCaptions::OverlayCaptions(std::string root):impl_(std::make_unique<Impl>(root)){}
OverlayCaptions::~OverlayCaptions()=default;
bool OverlayCaptions::Render(UiOverlayCaption caption,const portable::OverlayRectangle& rectangle,
                             const portable::OverlayRectangle& clip,float alpha,int width,int height){
    auto& p=*impl_;
    const auto key=std::to_string(static_cast<unsigned>(caption.kind))+":"+std::to_string(caption.variant);
    const auto found=p.captions.find(key);if(found==p.captions.end())throw std::invalid_argument("undeclared overlay caption: "+key);
    if(alpha<=0||rectangle[2]<=rectangle[0]||rectangle[3]<=rectangle[1]||clip[2]<=clip[0]||clip[3]<=clip[1])return false;
    const bool source=caption.space==UiOverlayCaption::Space::source_canvas;
    auto* node=found->second;
    const auto layout=node->GetAttribute<Rml::String>("data-caption-layout","");
    const bool responsive=layout=="responsive";
    if(!layout.empty()&&!responsive)throw std::invalid_argument("unknown authored caption layout");
    if(responsive&&source)throw std::invalid_argument("responsive caption requires physical target bounds");
    if(!source&&caption.space!=UiOverlayCaption::Space::physical)throw std::invalid_argument("unknown overlay coordinate space");
    if(!source&&(rectangle[2]<=clip[0]||rectangle[0]>=clip[2]||rectangle[3]<=clip[1]||rectangle[1]>=clip[3]))return false;
    p.context->SetDimensions({width,height});
    const float density=responsive?UiViewport(int(rectangle[2]-rectangle[0]),int(rectangle[3]-rectangle[1])).Scale():source?UiViewport(width,height).Scale():1.f;
    p.context->SetDensityIndependentPixelRatio(density);p.canvas->SetClass("source-layer",source);
    auto pixels=[](float v){return std::to_string(v)+"px";};
    p.clip->SetProperty("left",pixels(clip[0]));p.clip->SetProperty("top",pixels(clip[1]));
    p.clip->SetProperty("width",pixels(clip[2]-clip[0]));p.clip->SetProperty("height",pixels(clip[3]-clip[1]));
    // The clipping box does not redefine the viewport's centered origin.
    p.space->SetProperty("left",pixels(-clip[0]));p.space->SetProperty("top",pixels(-clip[1]));
    p.space->SetProperty("width",pixels(float(width)));p.space->SetProperty("height",pixels(float(height)));
    if(p.active&&p.active!=node)p.active->SetClass("is-active",false);
    p.active=node;node->SetClass("is-active",true);node->RemoveProperty("transform");
    node->SetProperty("left","0px");node->SetProperty("top","0px");
    if(responsive){
        node->SetProperty("width",pixels(rectangle[2]-rectangle[0]));node->SetProperty("height",pixels(rectangle[3]-rectangle[1]));
    }
    p.context->Update();const auto base=node->GetBox().GetSize(Rml::BoxArea::Border);
    if(base.x<=0||base.y<=0)throw std::runtime_error("authored overlay requires positive natural dimensions");
    auto position=[source](float v){return std::to_string(v)+(source?"dp":"px");};
    float x=rectangle[0],y=rectangle[1];
    if(!responsive){
        // An animation may change the target aspect. Keep the lettering
        // proportional and centered within the available rectangle.
        const float w=rectangle[2]-x,h=rectangle[3]-y;
        const float scale=std::min(w*density/base.x,h*density/base.y);
        x+=(w-base.x*scale/density)*.5f;
        y+=(h-base.y*scale/density)*.5f;
        node->SetProperty("transform","scale("+std::to_string(scale)+")");
    }
    node->SetProperty("left",position(x));node->SetProperty("top",position(y));
    node->SetProperty("opacity",std::to_string(std::clamp(alpha,0.f,1.f)));
    p.context->Update();p.context->Render();return true;
}
}
