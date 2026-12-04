#pragma once
#include "ui/game/inventory_view.h"
#include <stdexcept>
#include <cmath>

namespace pal4 {
// Owned by the Equipment page. Modern handles are local source identities;
// source names/images and geometry/input use an ordinary replacement view.
// The other native adapters borrow this explicit binding, never a global table.
class NativeEquipmentViewBinding final {
    std::map<std::uint32_t,std::string> windows_,sets_;
    std::map<std::uint32_t,portable::UiImage> images_;
    std::map<std::uint32_t,bool> selected_;
    std::map<std::uint32_t,std::uint32_t> keys_;
    std::map<std::pair<std::string,std::string>,std::uint32_t> image_keys_;
    std::map<std::uint32_t,std::vector<float>> columns_;
    portable::DialogAssets assets_;
public:
    const std::shared_ptr<portable::InventoryPageView> view;
    NativeEquipmentViewBinding(std::shared_ptr<portable::InventoryPageView> v,portable::UiReader reader)
        :assets_(std::move(reader)),view(std::move(v)){if(!view)throw std::invalid_argument("Equipment view required");}
    void RegisterWindow(std::uint32_t w,std::string_view name){
        if(name.starts_with("EquipmentWindow/"))name.remove_prefix(16);
        if(!w||name.empty())throw std::invalid_argument("Equipment source control");windows_[w]=name;
    }
    const std::string& Name(std::uint32_t w)const{return windows_.at(w);}
    std::uint32_t Window(std::string_view name)const{for(const auto& [w,n]:windows_)if(n==name)return w;throw std::out_of_range("Equipment source control identity");}
    void ControlKey(std::uint32_t w,std::uint32_t key){(void)Name(w);keys_[w]=key;}
    std::uint32_t ControlKey(std::uint32_t w)const{(void)Name(w);const auto i=keys_.find(w);return i==keys_.end()?0u:i->second;}
    std::uint32_t ImagesetKey(std::string_view name){for(const auto& [key,n]:sets_)if(n==name)return key;const auto key=0x1000000u+static_cast<std::uint32_t>(sets_.size());sets_[key]=name;return key;}
    std::uint32_t ImageKey(std::string_view set,std::string_view name){const auto key=std::pair{std::string(set),std::string(name)};if(const auto i=image_keys_.find(key);i!=image_keys_.end())return i->second;const auto id=0x2000000u+static_cast<std::uint32_t>(image_keys_.size());RegisterImage(id,set,name);image_keys_[key]=id;return id;}
    std::uint32_t ImageKey(std::uint32_t set,std::string_view name){return ImageKey(sets_.at(set),name);}
    unsigned ColumnCount(std::uint32_t w){(void)Name(w);return static_cast<unsigned>(columns_[w].size());}
    void RemoveColumn(std::uint32_t w,unsigned i){auto& c=columns_.at(w);if(i>=c.size())throw std::out_of_range("Equipment source column");c.erase(c.begin()+i);}
    void AddColumn(std::uint32_t w,unsigned i,float width){auto& c=columns_[w];if(i!=c.size()||i>=2||std::abs(width-(i?.34999999f:.60000002f))>.000001f)throw std::invalid_argument("Equipment fixed source columns");c.push_back(width);}
    void RegisterSet(std::uint32_t set,std::string_view name){sets_[set]=name;}
    void RegisterImage(std::uint32_t image,std::string_view set,std::string_view name);
    void RegisterImage(std::uint32_t image,std::uint32_t set,std::string_view name){RegisterImage(image,sets_.at(set),name);}
    void Image(std::uint32_t w,std::uint32_t image){view->SetImage(Name(w),image?std::optional(images_.at(image)):std::nullopt);}
    void Image(std::uint32_t w,std::string_view set,std::string_view name);
    void Text(std::uint32_t w,std::string_view text){view->SetText(Name(w),text);}
    void Variant(std::uint32_t w,unsigned value){view->SetVariant(Name(w),value);}
    void Visible(std::uint32_t w,bool v){view->SetVisible(Name(w),v);}
    bool Visible(std::uint32_t w){return view->IsVisible(Name(w),false);}
    void Enabled(std::uint32_t w,bool v){view->SetEnabled(Name(w),v);}
    bool Disabled(std::uint32_t w){return !view->IsEnabled(Name(w));}
    void Selected(std::uint32_t w,bool v){selected_[w]=v;view->SetSelected(Name(w),v);}
    void Hover(std::uint32_t w,bool v){view->SetHighlighted(Name(w),v);}
    bool Selected(std::uint32_t w)const{const auto i=selected_.find(w);return i!=selected_.end()&&i->second;}
};
}
