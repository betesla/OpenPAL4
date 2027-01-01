#pragma once
#include "layout_sprite.h"
#include "original_image.h"
#include <map>

namespace pal4::rmlui::detail {
// A list regenerates its row markup on scroll. Resolve the replacement
// textures once per document, keeping the source image metrics for hit tests.
class ListSprites {
    std::map<std::string,std::string> sources_;
public:
    void Bind(const Rml::Element& list,const std::map<std::string,portable::UiImage>& skin,
              const portable::UiImage* equipped,const portable::UiImage* chapter_line=nullptr){
        sources_.clear();
        auto bind=[&](const std::string& name,const portable::UiImage& image){
            auto path=LayoutSprite(list,"data-skin-"+name);
            if(!path.empty())sources_[OriginalImageUri(image)]=std::move(path);
        };
        for(const auto& [name,image]:skin)bind(name,image);
        if(equipped)bind("equipped",*equipped);
        if(chapter_line)bind("chapter-line",*chapter_line);
    }
    std::string Source(const portable::UiImage& image)const{
        auto uri=OriginalImageUri(image);
        if(const auto found=sources_.find(uri);found!=sources_.end())return found->second;
        return uri;
    }
};
}
