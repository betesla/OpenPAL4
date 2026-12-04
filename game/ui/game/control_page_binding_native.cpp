#include "ui/game/native_control_page_binding.h"
#include "ui/game/tutorial_assets.h"
namespace pal4 {
std::atomic_uint32_t NativeControlPageBinding::next_source_resource_{0x40000000u};
std::uint32_t NativeControlPageBinding::AllocateSourceResource(){
    const auto id=next_source_resource_.fetch_add(1,std::memory_order_relaxed);
    if(id<0x40000000u||id>=0x80000000u)throw std::overflow_error("source image identity exhausted");
    return id;
}
std::uint32_t NativeControlPageBinding::SourceImageset(std::string_view name){
    const std::string key(name);if(key.empty())throw std::invalid_argument("source imageset name");
    if(const auto i=source_sets_.find(key);i!=source_sets_.end())return i->second;
    const auto id=AllocateSourceResource();RememberImageset(id,key);source_sets_.emplace(key,id);return id;
}
std::uint32_t NativeControlPageBinding::SourceImage(std::uint32_t set,std::string_view name){
    const auto key=std::pair{set,std::string(name)};
    if(const auto i=source_images_.find(key);i!=source_images_.end())return i->second;
    const auto id=AllocateSourceResource();RememberImage(id,set,name);source_images_.emplace(key,id);return id;
}

void NativeControlPageBinding::RememberImage(std::uint32_t h,std::uint32_t set,std::string_view name){if(!h)throw std::invalid_argument("source image identity");if(!images_.contains(h))images_.emplace(h,portable::ResolveTutorialImage(assets_,image_sets_.at(set),std::string(name)));}
void NativeControlPageBinding::Image(std::uint32_t w,std::string_view set,std::string_view name){view->SetImage(Name(w),portable::ResolveTutorialImage(assets_,set,name));}
void NativeControlPageBinding::ButtonImages(std::uint32_t w,std::string_view set,const std::array<std::string,4>& names){std::array<portable::UiImage,4> images;for(unsigned i=0;i<4;++i)images[i]=portable::ResolveTutorialImage(assets_,set,names[i]);view->SetButtonImages(Name(w),images);}
}
