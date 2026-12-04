#pragma once
#include "ui/game/native_control_page_binding.h"
#include <map>
namespace pal4 {
// Page-owned value items. Tokens are scoped host identities used by the shared
// controller interfaces; they are never passed to a DLL item/window API.
class NativeMissionViewBinding final {
    struct Item{std::uint32_t list{};portable::ControlListRow row;};
    struct List{std::vector<std::uint32_t> items;unsigned columns{};bool dirty{};std::string title;float width{.9f};bool header{};};
    std::map<std::uint32_t,Item> items_;std::map<std::uint32_t,List> lists_;std::uint32_t next_{1};
public:
    NativeControlPageBinding controls;
    const std::shared_ptr<portable::ControlPageView> view;
    NativeMissionViewBinding(std::shared_ptr<portable::ControlPageView> v,portable::UiReader reader):controls("MissionWindow/",v,std::move(reader)),view(std::move(v)){}
    void Reset(std::uint32_t w){auto& l=lists_[w];for(auto it=items_.begin();it!=items_.end();)if(it->second.list==w)it=items_.erase(it);else ++it;l.items.clear();l.dirty=true;view->SetListRows(controls.Name(w),{});}
    unsigned ColumnCount(std::uint32_t w){return lists_[w].columns;}
    void RemoveColumn(std::uint32_t w,unsigned index){if(index||!lists_[w].columns)throw std::out_of_range("Mission value column");lists_[w].columns=0;}
    void Column(std::uint32_t w,std::string_view title,float width){auto& l=lists_[w];if(l.columns)throw std::logic_error("Mission one-column list");l.columns=1;l.title=title;l.width=width;view->SetListColumn(controls.Name(w),title,width,l.header);}
    void Header(std::uint32_t w,bool header){auto& l=lists_[w];l.header=header;view->SetListColumn(controls.Name(w),l.title,l.width,header);}
    void AddRow(std::uint32_t w){lists_[w].items.push_back(0);lists_[w].dirty=true;}
    std::uint32_t Create(std::uint32_t w,std::string_view text,bool rich){const auto token=next_++;items_.emplace(token,Item{w,{0,std::string(text),false,rich}});return token;}
    void Id(std::uint32_t token,std::uint32_t id){items_.at(token).row.key=id;}
    void Dimmed(std::uint32_t token,bool value){items_.at(token).row.dimmed=value;}
    void Set(std::uint32_t w,std::uint32_t token,unsigned row){if(items_.at(token).list!=w)throw std::invalid_argument("Mission value item owner");lists_.at(w).items.at(row)=token;lists_.at(w).dirty=true;}
    unsigned RowCount(std::uint32_t w){return unsigned(lists_[w].items.size());}
    void Flush(std::uint32_t w){auto& l=lists_[w];if(!l.dirty)return;std::vector<portable::ControlListRow> rows;for(auto token:l.items){if(!token)throw std::logic_error("unpublished Mission row");rows.push_back(items_.at(token).row);}l.dirty=false;view->SetListRows(controls.Name(w),rows);}
    portable::ControlListSnapshot Snapshot(std::uint32_t w){Flush(w);return view->ListSnapshot(controls.Name(w));}
    void Hover(std::uint32_t w,int row,bool ensure=false){Flush(w);view->SetListHover(controls.Name(w),row,ensure);}
    std::uint32_t Grid(std::uint32_t w,unsigned row){return lists_.at(w).items.at(row);}
    std::uint32_t HoverItem(std::uint32_t w){const auto s=Snapshot(w);return s.hover>=0?Grid(w,unsigned(s.hover)):0;}
    std::uint32_t SelectedItem(std::uint32_t w){const auto s=Snapshot(w);return s.selected>=0?Grid(w,unsigned(s.selected)):0;}
    std::uint32_t ItemId(std::uint32_t token){return items_.at(token).row.key;}
    std::size_t OwnedItems()const noexcept{return items_.size();}
};
}
