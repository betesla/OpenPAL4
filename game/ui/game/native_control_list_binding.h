#pragma once
#include "ui/game/native_control_page_binding.h"
#include <algorithm>
#include <memory>
namespace pal4 {
// Page-owned cell values for the original list algorithms. Tokens remain
// host identities; no value token or its field offset reaches a DLL API.
class NativeControlListBinding {
    struct Item {std::uint32_t list{};portable::ControlListCell cell;std::unique_ptr<portable::QuantitySpinner> quantity;};
    struct List {std::vector<portable::ControlListColumn> columns;std::vector<std::vector<std::uint32_t>> rows;bool dirty{},rebuild{true};};
    std::map<std::uint32_t,Item> items_;
    std::map<std::uint32_t,List> lists_;
    std::uint32_t next_,token_step_;unsigned quantity_depth_{};
    std::function<void(std::uint32_t)> quantity_changed_;
    std::map<std::uint32_t,portable::UiImage> images_;
    portable::DialogAssets assets_;
public:
    NativeControlPageBinding controls;
    const std::shared_ptr<portable::ControlPageView> view;
    NativeControlListBinding(std::string prefix,std::shared_ptr<portable::ControlPageView> v,portable::UiReader reader,std::uint32_t token_step=0x1000u)
        :next_(token_step),token_step_(token_step),assets_(reader),controls(std::move(prefix),v,std::move(reader)),view(std::move(v)){if(!token_step)throw std::invalid_argument("nonzero control list token step required");}
    NativeControlListBinding(const NativeControlListBinding&)=delete;
    NativeControlListBinding& operator=(const NativeControlListBinding&)=delete;
    void RegisterImage(std::uint32_t,std::string_view set,std::string_view name);
    void Image(std::uint32_t w,std::uint32_t image){view->SetImage(controls.Name(w),image?std::optional(images_.at(image)):std::nullopt);}
    void BindQuantityChanged(std::function<void(std::uint32_t)> callback){if(quantity_depth_)throw std::logic_error("cannot replace active quantity callback");quantity_changed_=std::move(callback);}
    bool QuantityBusy()const noexcept{return quantity_depth_!=0;}
    void CheckQuantityIdle()const{if(quantity_depth_)throw std::logic_error("cannot retire active quantity owner");}
    bool Has(std::uint32_t token)const{return items_.contains(token);}
    void Reset(std::uint32_t w){CheckQuantityIdle();auto& l=lists_[w];l.rows.clear();l.dirty=l.rebuild=true;
        for(auto i=items_.begin();i!=items_.end();)if(i->second.list==w)i=items_.erase(i);else ++i;
        view->SetListRows(controls.Name(w),{});
    }
    unsigned ColumnCount(std::uint32_t w){return unsigned(lists_[w].columns.size());}
    void RemoveColumn(std::uint32_t w,unsigned column){auto& l=lists_.at(w);if(!l.rows.empty())throw std::logic_error("reset control list rows before columns");l.columns.erase(l.columns.begin()+CheckedColumn(w,column));l.dirty=l.rebuild=true;}
    unsigned CheckedColumn(std::uint32_t w,unsigned column){if(column>=lists_.at(w).columns.size())throw std::out_of_range("control list value column");return column;}
    void Column(std::uint32_t w,unsigned column,float fraction){auto& l=lists_[w];if(column!=l.columns.size())throw std::invalid_argument("control list value column order");l.columns.push_back({"",fraction,{}});l.dirty=l.rebuild=true;}
    void Label(std::uint32_t w,unsigned column,std::string_view set,std::string_view image);
    void Title(std::uint32_t w,unsigned column,std::string_view title){auto& l=lists_.at(w);l.columns.at(column).title=title;l.dirty=l.rebuild=true;}
    void ItemImage(std::uint32_t token,std::uint32_t image){auto& item=items_.at(token);item.cell.image=image?std::optional{images_.at(image)}:std::nullopt;lists_.at(item.list).dirty=true;}
    void AddRow(std::uint32_t w){auto& l=lists_.at(w);l.rows.emplace_back(l.columns.size(),0);l.dirty=l.rebuild=true;}
    unsigned RowCount(std::uint32_t w){return unsigned(lists_[w].rows.size());}
    std::uint32_t Create(std::uint32_t w,std::string_view text,bool equipped=false){
        if(next_>0xffffffffu-token_step_)throw std::overflow_error("control list value tokens exhausted");
        const auto token=next_;next_+=token_step_;items_.emplace(token,Item{w,{0,std::string(text),false,equipped},{}});return token;}
    std::uint32_t CreateQuantity(std::uint32_t w){const auto token=Create(w,"");auto& item=items_.at(token);
        item.quantity=std::make_unique<portable::QuantitySpinner>(portable::QuantitySpinner::Callbacks{
            [this,token]{if(quantity_changed_)quantity_changed_(token);},
            [this,token]{const auto list=items_.at(token).list;view->SetListSelected(controls.Name(list),int(ItemRow(list,token)));}});
        item.cell.quantity=item.quantity->State();return token;}
    bool IsQuantity(std::uint32_t token)const{return bool(items_.at(token).quantity);}
    std::int32_t QuantityValue(std::uint32_t token)const{const auto& q=items_.at(token).quantity;if(!q)throw std::invalid_argument("quantity value token required");return q->State().value;}
    template<class F> void ChangeQuantity(std::uint32_t token,F operation){auto& i=items_.at(token);if(!i.quantity)throw std::invalid_argument("quantity value token required");++quantity_depth_;
        try{operation(*i.quantity);i.cell.quantity=i.quantity->State();lists_.at(i.list).dirty=true;--quantity_depth_;}
        catch(...){i.cell.quantity=i.quantity->State();lists_.at(i.list).dirty=true;--quantity_depth_;throw;}}
    void QuantityValue(std::uint32_t token,std::int32_t value){ChangeQuantity(token,[&](auto& q){q.SetValue(value);});}
    void QuantityRange(std::uint32_t token,std::int32_t minimum,std::int32_t maximum){ChangeQuantity(token,[&](auto& q){q.SetRange(minimum,maximum);});}
    void QuantityClick(std::uint32_t token,SpinnerDirection direction){ChangeQuantity(token,[&](auto& q){q.Click(direction);});}
    std::uint32_t Id(std::uint32_t token)const{return items_.at(token).cell.key;}
    void Id(std::uint32_t token,std::uint32_t id){auto& i=items_.at(token);i.cell.key=id;lists_.at(i.list).dirty=true;}
    void Dimmed(std::uint32_t token,bool dimmed){auto& i=items_.at(token);i.cell.dimmed=dimmed;lists_.at(i.list).dirty=true;}
    void Set(std::uint32_t w,std::uint32_t token,unsigned column,unsigned row){if(items_.at(token).list!=w)throw std::invalid_argument("control list value cell owner");auto& l=lists_.at(w);l.rows.at(row).at(column)=token;l.dirty=true;}
    std::uint32_t Grid(std::uint32_t w,unsigned row,unsigned column){return lists_.at(w).rows.at(row).at(column);}
    unsigned ItemRow(std::uint32_t w,std::uint32_t token){const auto& rows=lists_.at(w).rows;for(unsigned row=0;row<rows.size();++row)if(std::find(rows[row].begin(),rows[row].end(),token)!=rows[row].end())return row;throw std::out_of_range("control list value cell row");}
    void Flush(std::uint32_t w){auto& l=lists_[w];if(!l.dirty)return;
        std::vector<portable::ControlListRow> rows;
        for(const auto& source:l.rows){portable::ControlListRow row;
            for(const auto token:source){if(!token)throw std::logic_error("unpublished control list cell");row.cells.push_back(items_.at(token).cell);}
            if(!row.cells.empty()){row.key=row.cells[0].key;row.text=row.cells[0].text;row.dimmed=row.cells[0].dimmed;}rows.push_back(std::move(row));
        }
        // Reconfigure only after clearing the previous mode's differently sized
        // rows. Controller callers restore their hover after each population.
        if(l.rebuild){view->SetListRows(controls.Name(w),{});if(!l.columns.empty())view->SetListColumns(controls.Name(w),l.columns,true);}
        view->SetListRows(controls.Name(w),rows,!l.rebuild);l.dirty=l.rebuild=false;
    }
    portable::ControlListSnapshot Snapshot(std::uint32_t w){Flush(w);return view->ListSnapshot(controls.Name(w));}
    void Hover(std::uint32_t w,int row,bool ensure=false){Flush(w);view->SetListHover(controls.Name(w),row,ensure);}
    std::uint32_t HoverItem(std::uint32_t w){const auto s=Snapshot(w);return s.hover<0?0:Grid(w,unsigned(s.hover),0);}
    std::size_t OwnedItems()const noexcept{return items_.size();}
};
}
