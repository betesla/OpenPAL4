#pragma once

#include "ui/game/native_common_dialog_layout.h"
#include "ui/game/native_shop_selector_layout.h"
#include "ui/game/native_trade_ui_session.h"
#include "ui/game/control_page_view.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <limits>
#include <locale>

namespace pal4::rmlui::test {
namespace trade_comparison {
using Rect=std::array<float,4>;

inline void Text(std::ostream& out,std::string_view text) {
    constexpr char hex[]="0123456789abcdef";
    out << '"';
    for(const auto ch:text){
        const auto byte=static_cast<unsigned char>(ch);
        if(ch=='"' || ch=='\\')out << '\\' << ch;
        else if(byte<32)out << "\\u00" << hex[byte>>4] << hex[byte&15];
        else out << ch;
    }
    out << '"';
}

inline const char* Boolean(bool value){return value?"true":"false";}

inline void Box(std::ostream& out,const Rect& rect) {
    out << '[' << rect[0] << ',' << rect[1] << ',' << rect[2] << ',' << rect[3] << ']';
}

inline Rect Clip(Rect rect,const Rect& limits) {
    const auto right=std::min(rect[0]+rect[2],limits[0]+limits[2]);
    const auto bottom=std::min(rect[1]+rect[3],limits[1]+limits[3]);
    rect[0]=std::max(rect[0],limits[0]);
    rect[1]=std::max(rect[1],limits[1]);
    rect[2]=std::max(0.f,right-rect[0]);
    rect[3]=std::max(0.f,bottom-rect[1]);
    return rect;
}

inline void Controls(std::ostream& out,portable::ControlPageView& page,
                     std::initializer_list<std::string_view> names) {
    const auto snapshot=page.Snapshot();
    bool first=true;
    out << '{';
    for(const auto name:names){
        if(!first)out << ',';
        first=false;
        Text(out,name);
        const auto visible=page.IsVisible(name,true);
        out << ":{\"visible\":" << Boolean(visible) << ",\"enabled\":" << Boolean(page.IsEnabled(name));
        if(visible){
            out << ",\"rect\":";Box(out,page.Rectangle(name));
            out << ",\"client_rect\":";Box(out,page.PhysicalRectangle(name));
        }
        if(const auto item=snapshot.controls.find(std::string(name));item!=snapshot.controls.end() && item->second.text){
            out << ",\"text\":";Text(out,*item->second.text);
        }
        out << '}';
    }
    out << '}';
}

inline void Rows(std::ostream& out,portable::ControlPageView& page) {
    const auto list=page.ListSnapshot("List");
    const auto design=page.Rectangle("List"),client=page.PhysicalRectangle("List");
    const Rect viewport{list.area[2],list.area[0],list.area[3]-list.area[2],list.area[1]-list.area[0]};
    const auto rect=[&](Rect box){
        box=Clip(box,viewport);
        if(box[2]<=0 || box[3]<=0){out << "null";return;}
        const auto sx=client[2]/design[2],sy=client[3]/design[3];
        out << "{\"rect\":";Box(out,{design[0]+box[0],design[1]+box[1],box[2],box[3]});
        out << ",\"client_rect\":";Box(out,{client[0]+box[0]*sx,client[1]+box[1]*sy,box[2]*sx,box[3]*sy});
        out << '}';
    };
    out << "{\"scroll\":" << list.scroll << ",\"max_scroll\":" << list.maximum
        << ",\"hover\":" << list.hover << ",\"selected\":" << list.selected << ",\"rows\":[";
    for(std::size_t i=0;i<list.rows.size();++i){
        if(i)out << ',';
        const auto& row=list.rows[i];
        out << "{\"index\":" << i << ",\"key\":" << row.key << ",\"dimmed\":" << Boolean(row.dimmed)
            << ",\"text\":"; Text(out,row.text);
        out << ",\"hit\":";
        rect({viewport[0],viewport[1]+list.tops.at(i)-list.scroll,viewport[2],list.heights.at(i)});
        out << ",\"cells\":[";
        for(std::size_t column=0;column<row.cells.size();++column){
            if(column)out << ',';
            const auto& cell=row.cells[column];
            out << "{\"key\":" << cell.key << ",\"text\":";Text(out,cell.text);
            if(cell.quantity){
                const auto& q=*cell.quantity;
                out << ",\"quantity\":{\"value\":" << q.value << ",\"minimum\":" << q.minimum
                    << ",\"maximum\":" << q.maximum << ",\"increase_enabled\":" << Boolean(q.increase_enabled)
                    << ",\"decrease_enabled\":" << Boolean(q.decrease_enabled);
                for(const auto& geometry:list.quantities)if(geometry.row==i && geometry.column==column){
                    auto increase=geometry.increase,decrease=geometry.decrease;
                    increase[1]-=list.scroll;decrease[1]-=list.scroll;
                    out << ",\"increase\":";rect(increase);
                    out << ",\"decrease\":";rect(decrease);
                    break;
                }
                out << '}';
            }
            out << '}';
        }
        out << "]}";
    }
    out << "]}";
}
}

inline void WriteNativeTradeComparisonSnapshot(const std::filesystem::path& directory,
    std::uint32_t request,NativeTradeUiSession& trade,bool active,std::uint32_t state,
    std::int32_t money,const NativeCommonDialogLayout* confirmation) {
    using namespace trade_comparison;
    const auto path=directory/(L"compare-trade-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(request)+L".json");
    auto temporary=path;temporary+=L".tmp";
    std::ofstream out(temporary,std::ios::trunc);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10)
        << "{\"request\":" << request << ",\"active\":" << Boolean(active)
        << ",\"state\":" << state << ",\"money\":" << money << ",\"selector\":";
    auto& selector=trade.Selector();
    const auto* layout=selector.Layout();
    const auto selectorPage=layout?layout->ControlView():nullptr;
    if(active && selector.Visible() && selectorPage && selectorPage->Presented() && selectorPage->Snapshot().document_open){
        out << "{\"shop\":";Text(out,layout->ShopId());
        out << ",\"controls\":";
        Controls(out,*selectorPage,{"BtnBuyEquip","BtnSellEquip","BtnBuyProp","BtnSellProp",
            "BtnBuyDescription","BtnSmith","BtnTask","BtnExit"});
        out << '}';
    }else out << "null";
    out << ",\"page\":";
    auto* window=trade.Window();
    const auto page=window?window->Presentation():nullptr;
    if(active && page && page->Presented() && page->Snapshot().document_open){
        out << "{\"controls\":";
        Controls(out,*page,{"List","BtnOk","BtnCancel","BtnLeftArrow","BtnRightArrow","StaticMoney","StaticNeedMoney"});
        out << ",\"list\":";
        if(page->IsVisible("List",true))Rows(out,*page);else out << "null";
        out << '}';
    }else out << "null";
    out << ",\"confirmation\":";
    if(active && confirmation && confirmation->Visible()){
        const auto root=confirmation->Geometry("Root");
        out << "{\"last_selection\":" << confirmation->LastSelection() << ",\"rects\":{";
        bool first=true;
        for(const auto control:{"BtYes","BtNo","BtOk"}){
            auto box=confirmation->Geometry(control);
            box[0]+=root[0];box[1]+=root[1];
            if(!first)out << ',';
            first=false;
            Text(out,control);out << ':';Box(out,box);
        }
        out << "}}";
    }else out << "null";
    out << '}';out.close();
    if(!out || !MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("publish Trade comparison snapshot");
}
}
