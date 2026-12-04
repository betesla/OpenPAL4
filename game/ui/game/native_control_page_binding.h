#pragma once
#include "ui/game/control_page_view.h"
#include <stdexcept>
#include <atomic>
namespace pal4 {
// Page-owned adapter. Handles are controller identities, never layout/input
// providers. Explicit source-name mapping is shared by the page's consumers.
class NativeControlPageBinding final {
    std::string prefix_;std::map<std::uint32_t,std::string> names_;portable::DialogAssets assets_;
    std::map<std::uint32_t,std::string> image_sets_;
    std::map<std::uint32_t,portable::UiImage> images_;
    std::map<std::uint32_t,std::uint32_t> current_images_;
    std::map<std::pair<std::uint32_t,unsigned>,std::uint32_t> button_images_;
    static std::atomic_uint32_t next_source_resource_;
    std::map<std::string,std::uint32_t> source_sets_;
    std::map<std::pair<std::uint32_t,std::string>,std::uint32_t> source_images_;
    static std::uint32_t AllocateSourceResource();
public:
    // Resource IDs describe original assets, never DLL Image/Imageset objects.
    std::uint32_t SourceImageset(std::string_view name);
    std::uint32_t SourceImage(std::uint32_t set,std::string_view name);
    const std::shared_ptr<portable::ControlPageView> view;
    NativeControlPageBinding(std::string prefix,std::shared_ptr<portable::ControlPageView> v,portable::UiReader reader):prefix_(std::move(prefix)),assets_(std::move(reader)),view(std::move(v)){if(!view)throw std::invalid_argument("control page view required");}
    void RegisterWindow(std::uint32_t w,std::string_view name){if(name.starts_with(prefix_))name.remove_prefix(prefix_.size());if(!w||name.empty())throw std::invalid_argument("source control identity");names_[w]=name;}
    const std::string& Name(std::uint32_t w)const{return names_.at(w);}
    bool Owns(std::uint32_t w)const noexcept{return names_.contains(w);}
    void RememberImageset(std::uint32_t h,std::string_view name){image_sets_[h]=name;}
    void RememberImage(std::uint32_t h,std::uint32_t set,std::string_view name);
    std::optional<portable::UiImage> ResolvedImage(std::uint32_t h)const{return h?std::optional{images_.at(h)}:std::nullopt;}
    void ImageHandle(std::uint32_t w,std::uint32_t h){view->SetImage(Name(w),ResolvedImage(h));current_images_[w]=h;}
    std::uint32_t CurrentImageHandle(std::uint32_t w)const{const auto i=current_images_.find(w);return i==current_images_.end()?0u:i->second;}
    void ButtonImageHandle(std::uint32_t w,unsigned state,std::uint32_t h){view->SetButtonImage(Name(w),state,images_.at(h));button_images_[{w,state}]=h;}
    std::optional<std::uint32_t> FindButtonImageHandle(std::uint32_t w,unsigned state)const{const auto i=button_images_.find({w,state});return i==button_images_.end()?std::nullopt:std::optional{i->second};}
    std::uint32_t Window(std::string_view name)const{for(const auto& [w,n]:names_)if(n==name)return w;throw std::out_of_range("source control name");}
    void Image(std::uint32_t,std::string_view set,std::string_view name);
    void ButtonImages(std::uint32_t,std::string_view set,const std::array<std::string,4>&);
    void Text(std::uint32_t w,std::string_view t){view->SetText(Name(w),t);}
    void Visible(std::uint32_t w,bool v){view->SetVisible(Name(w),v);}
    bool Visible(std::uint32_t w){return view->IsVisible(Name(w),false);}
    void Enabled(std::uint32_t w,bool v){view->SetEnabled(Name(w),v);}
    bool Disabled(std::uint32_t w){return !view->IsEnabled(Name(w));}
    void Selected(std::uint32_t w,bool v){view->SetSelected(Name(w),v);}
    void Variant(std::uint32_t w,unsigned value){view->SetVariant(Name(w),value);}
    bool Selected(std::uint32_t w){return view->IsSelected(Name(w));}
    std::array<float,2> Size(std::uint32_t w){const auto relative=view->RelativeSize(Name(w)),parent=view->ParentSize(Name(w));return {relative[0]*parent[0],relative[1]*parent[1]};}
    std::array<float,2> Position(std::uint32_t w){const auto relative=view->RelativePosition(Name(w)),parent=view->ParentSize(Name(w));return {relative[0]*parent[0],relative[1]*parent[1]};}
    float RelativeY(std::uint32_t w){return view->RelativePosition(Name(w))[1];}
    float RelativeWidth(std::uint32_t w){return view->RelativeSize(Name(w))[0];}
    float Height(std::uint32_t w,unsigned metric=0){return metric==0?view->RelativeSize(Name(w))[1]:Size(w)[1];}
    void RelativeY(std::uint32_t w,float y){auto p=Position(w);p[1]=y*view->ParentSize(Name(w))[1];view->SetPosition(Name(w),p);}
    void RelativeWidth(std::uint32_t w,float width){auto size=Size(w);size[0]=width*view->ParentSize(Name(w))[0];view->SetSize(Name(w),size);}
    void Height(std::uint32_t w,unsigned metric,float height){auto size=Size(w);size[1]=metric==0?height*view->ParentSize(Name(w))[1]:height;view->SetSize(Name(w),size);}
    void Hover(std::uint32_t w,bool v){view->SetHighlighted(Name(w),v);}
};
}
