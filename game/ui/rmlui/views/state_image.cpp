#include "state_image.h"
#include "state_image_transition.h"
#include "ui/rmlui/host/texture_source.h"
#include "ui/rmlui/host/atlas_index.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <algorithm>

namespace pal4::rmlui::detail {
namespace {
class StateImage final:public Rml::Element {
    std::array<OriginalImagePixels,4> frames_;
    StateImageTransition transition_;
    std::array<float,4> rendered_{-1,-1,-1,-1};
    Rml::CallbackTexture texture_;
    Rml::Geometry geometry_;
    Rml::Vector2f geometry_size_{};
    Rml::ColourbPremultiplied geometry_colour_{};
    bool loaded_{};
    double duration_{.15};
    unsigned State()const{
        auto* owner=GetParentNode();if(!owner)return 0;
        for(auto* p=owner;p;p=p->GetParentNode())
            if(p->IsPseudoClassSet("disabled"))return 3;
        if(owner->IsPseudoClassSet("active")||owner->IsClassSet("chosen"))return 2;
        return owner->IsPseudoClassSet("hover")||owner->IsPseudoClassSet("focus")?1:0;
    }
    void Load(){
        const char* names[]{"src-normal","src-hover","src-pressed","src-disabled"};
        const auto* doc=GetOwnerDocument();if(!doc)throw std::runtime_error("state image has no document");
        // The packer groups an icon's four frames on one page. Keep that page
        // only during extraction; transitions blend the four CPU buffers.
        std::string pagePath;
        std::optional<OriginalImagePixels> page;
        for(unsigned i=0;i<4;++i){Rml::String path;const auto member=GetAttribute<Rml::String>(names[i],"");
            if(member.empty())throw std::runtime_error("state image missing frame");
            Rml::GetSystemInterface()->JoinPath(path,doc->GetSourceURL(),member);
            std::optional<OriginalImagePixels> image;
            if(const auto region=FindAtlasRegion(path)){
                if(pagePath!=region->page){
                    pagePath=region->page;
                    page=ReadUiTexture({},pagePath);
                    if(!page)throw std::runtime_error("missing state image atlas: "+pagePath);
                }
                ValidateAtlasRegion(*region,page->width,page->height);
                const auto w=unsigned(region->width),h=unsigned(region->height);
                image.emplace(OriginalImagePixels{w,h,{}});
                image->rgba.resize(std::size_t(w)*h*4);
                for(unsigned y=0;y<h;++y){
                    const auto offset=(std::size_t(region->y+y)*page->width+region->x)*4;
                    std::copy_n(page->rgba.data()+offset,w*4,image->rgba.data()+std::size_t(y)*w*4);
                }
            }else image=ReadUiTexture({},path);
            if(!image)throw std::runtime_error("state image cannot load: "+path);
            if(i&&(image->width!=frames_[0].width||image->height!=frames_[0].height))throw std::runtime_error("state image frame size mismatch");
            frames_[i]=std::move(*image);
        }
        duration_=GetAttribute<float>("duration",.15f);
        if(!std::isfinite(duration_)||duration_<0||duration_>2)throw std::runtime_error("invalid state image duration");
        loaded_=true;
    }
public:
    explicit StateImage(const Rml::String& tag):Rml::Element(tag){}
    void OnUpdate()override{
        Rml::Element::OnUpdate();const double now=Rml::GetSystemInterface()->GetElapsedTime();
        transition_.Target(State(),now,duration_);
        const auto w=transition_.Weights(now,duration_);
        if(std::any_of(w.begin(),w.end(),[](float v){return v>0&&v<1;}))if(auto* c=GetContext())c->RequestNextUpdate(0);
    }
    void OnRender()override{
        if(!loaded_)Load();auto* manager=GetRenderManager();if(!manager)return;
        const auto weights=transition_.Weights(Rml::GetSystemInterface()->GetElapsedTime(),duration_);
        if(weights!=rendered_||!texture_){
            // Only the 150ms transition performs byte blending/upload. Steady
            // states reuse their GPU texture; no outline or blur runs here.
            std::vector<std::uint8_t> mixed(frames_[0].rgba.size());
            std::array<std::span<const std::uint8_t>,4> sources;
            for(unsigned i=0;i<4;++i)sources[i]=frames_[i].rgba;
            BlendStateImages(sources,weights,mixed);
            const Rml::Vector2i size{int(frames_[0].width),int(frames_[0].height)};
            texture_=manager->MakeCallbackTexture([pixels=std::move(mixed),size](const Rml::CallbackTextureInterface& target){return target.GenerateTexture(pixels,size);});
            rendered_=weights;
        }
        const auto size=GetBox().GetSize(Rml::BoxArea::Content);
        const auto& computed=GetComputedValues();const auto colour=computed.image_color().ToPremultiplied(computed.opacity());
        if(!geometry_||size!=geometry_size_||colour!=geometry_colour_){
            Rml::Mesh mesh;Rml::MeshUtilities::GenerateQuad(mesh,{},size,colour,{0,0},{1,1});
            geometry_=manager->MakeGeometry(std::move(mesh));geometry_size_=size;geometry_colour_=colour;
        }
        geometry_.Render(GetAbsoluteOffset(Rml::BoxArea::Content),texture_);
    }
};
}
std::unique_ptr<Rml::ElementInstancer> CreateStateImageInstancer(){return std::make_unique<Rml::ElementInstancerGeneric<StateImage>>();}
}
