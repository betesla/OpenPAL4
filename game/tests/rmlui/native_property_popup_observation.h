#pragma once
#include "native_smoke_observation.h"
#include "native_property_legacy_boundary.h"
#include "native_popup_legacy_boundary.h"
#include "native_selector_legacy_boundary.h"
#include "ui/game/property_view.h"
#include "ui/game/role_selector_view.h"
#include "core/characters/native_role_selector.h"
#include "core/characters/native_player_hud_stats_data.h"
#include "core/base/game_text_conversion.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include "ui/game/native_system_property_page.h"
#include "ui/game/native_menu_window.h"
#include "ports/windows_rw/renderware/native_property_window_hover.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
namespace pal4::rmlui::test {
inline void ObservePropertyPopup(NativeSmokeObservation& o,NativeSystemPropertyPage& page,NativeInventorySession& inventory,PlayerManagerObjectState& players,NativeCeguiUiSession& ui){
    const auto module=GetModuleHandleA("CEGUIBase.dll");const auto& state=page.Page().State();
    const auto view=page.Page().Presentation();
    o.property_visible=view?view->Presented():detail::Export<bool (__thiscall*)(const void*,bool)>(module,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(reinterpret_cast<const void*>(state.Read(36)),false);
    if(!o.property_visible)return;o.property_category=state.Read(108);
    o.property_rows=view?unsigned(view->Snapshot().rows.size()):detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(reinterpret_cast<const void*>(state.Read(88)));
    NativeInventoryPropertyReader reader(inventory);const auto hover=ResolveNativePropertyHover(module,state,reader,view.get());
    if(hover){o.property_hover_sequence=hover->sequence;o.property_hover_id=hover->id;o.property_hover_count=hover->count;}
    for(int category=0;category<5;++category)for(int i=0,n=reader.Count(category);i<n;++i)if(const auto item=reader.AtReverse(category,unsigned(i)))o.property_inventory_counts[item->sequence]=item->count;
    const auto box=[&](unsigned control){NativeCeguiWindowPointerEvents pointer(module);const auto p=pointer.AbsolutePosition(control);return std::array<float,4>{p.x,p.y,*reinterpret_cast<const float*>(control+268),*reinterpret_cast<const float*>(control+272)};};
    if(view){
        o.property_legacy_layout_absent=PropertyLegacyLayoutAbsent(ui)&&page.Page().LegacyRootAddress()==0;
        o.property_legacy_hidden=o.property_legacy_layout_absent;o.property_navigation_index=state.Read(0x3cu);
        const auto snapshot=view->Snapshot();
        o.property_source_geometry=snapshot.area==std::array<float,4>{28,191,2,274}&&snapshot.columns==std::array<float,2>{153,122}&&snapshot.row_height==27&&snapshot.page_size==163;
        constexpr unsigned offsets[]{64,68,72,76,80,84,88,92,96,100,104,140,144,148};
        constexpr const char* names[]{"PropCure","Attack","Auxiliary","PropMaterial","PropScenario","NewProp","PropertyList","PropertyText","PropertyDescription","PropertyProp","PropertyClassImage","PropertyWindow","PropertyWindow2","PropertyWindow3"};
        RECT client{};if(!GetClientRect(o.window,&client))throw std::runtime_error("Property observation client bounds");
        const float scale=std::min(client.right/800.f,client.bottom/600.f);
        const float padding=(client.right/scale-800)/2;
        for(unsigned i=0;i<std::size(offsets);++i)if(view->IsVisible(names[i],true)){
            auto old=PropertySourceRectangles().at(names[i]);const auto modern=view->Rectangle(names[i]);
            // Categories follow the right edge; the caption follows the left.
            // Content panels stay in the centered source canvas.
            if(i<6)old[0]+=padding;
            else if(i==10)old[0]-=padding;
            for(unsigned j=0;j<4;++j)o.property_source_geometry&=std::abs(old[j]-modern[j])<.02f;
        }
        o.property_actual_rows=true;
        for(const auto& row:snapshot.rows){const auto item=reader.FindSequence(row.sequence);o.property_actual_rows&=item&&row.right_text==std::to_string(item->count)&&ConvertGameTextToUtf8(item->name)==std::optional(row.name);}
        if(hover){const auto text=[&](unsigned offset){const auto address=*reinterpret_cast<const unsigned*>(hover->definition+offset);return address?ConvertGameTextToUtf8(reinterpret_cast<const char*>(address)):std::optional(std::string{});};
            o.property_actual_details=text(0x24u)==std::optional(snapshot.description)&&text(0x34u)==std::optional(snapshot.effect);}
    }
    NativePlayerHudStatsData stats(players);
    for(unsigned i=0;i<4;++i){const auto player=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(i));if(!player)continue;const auto script=player+0x654;
        o.selector_player_stats[i]={stats.PlayerStat(script,7),stats.PlayerStat(script,9),stats.PlayerStat(script,8)};o.selector_player_maximum[i]={stats.PlayerMaxStat(script,0),stats.PlayerMaxStat(script,2)};}
    auto& selector=page.Selector();o.selector_visible=selector.Visible();o.selector_cards=selector.VisibleCardCount();
    if(const auto modern=selector.Presentation();modern&&modern->Presented()){
        const auto owner=selector.FrameAddress();const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
        o.selector_legacy_layout_absent=selector.LegacyRootAddress()==0&&SelectorLegacyLayoutAbsent(ui);o.selector_legacy_hidden=o.selector_legacy_layout_absent;o.selector_navigation_index=word(owner+60);
        const auto snapshot=modern->Snapshot();o.selector_geometry=o.selector_actual_stats=true;
        const auto text=[&](const std::string& name){const auto it=snapshot.controls.find(name);return it==snapshot.controls.end()?std::string{}:it->second.text.value_or("");};
        const auto compare=[&](unsigned,const std::string& name){if(!modern->IsVisible(name))return;float ratio=1.f;if(!name.empty()&&name.back()>='0'&&name.back()<='3'){const auto card=unsigned(name.back()-'0');const auto role=selector.CardRole(card);if(role<4){const auto& values=o.selector_player_stats[role];const auto& max=o.selector_player_maximum[role];if(name.starts_with("ImgHp"))ratio=float(values[0])/max[0];if(name.starts_with("ImgMp"))ratio=float(values[1])/max[1];if(name.starts_with("ImgRage"))ratio=float(values[2])/100;}}const auto original=SelectorSourceBox(name,o.selector_cards,ratio),rect=modern->Rectangle(name);for(unsigned j=0;j<4;++j)o.selector_geometry&=std::abs(original[j]-rect[j])<.02f;};
        compare(word(owner+344),"PanelClose");compare(word(owner+348),"BtnClose");
        for(unsigned card=0;card<4;++card){o.selector_roles[card]=selector.CardRole(card);const auto suffix=std::to_string(card);const auto child=owner+72+card*52;
            constexpr unsigned offsets[]{0,4,8,12,16,20,24,28,32};constexpr const char* names[]{"PanelRole","StaticHp","StaticMp","StaticRage","ImgHp","ImgMp","ImgRage","BtnRole","ImgRole"};
            for(unsigned k=0;k<9;++k)compare(word(child+offsets[k]),names[k]+suffix);
            if(card>=o.selector_cards)continue;const auto role=o.selector_roles[card];if(role>=4){o.selector_actual_stats=false;continue;}
            const auto& values=o.selector_player_stats[role];const auto& maximum=o.selector_player_maximum[role];
            o.selector_actual_stats&=text("StaticHp"+suffix)==std::to_string(values[0])+"/"+std::to_string(maximum[0])&&text("StaticMp"+suffix)==std::to_string(values[1])+"/"+std::to_string(maximum[1])&&text("StaticRage"+suffix)==std::to_string(values[2])+"/100";
        }
    }
    o.property_category0=view?view->Rectangle("PropCure"):box(state.Read(64));auto& menu=page.Menu();if(menu.Visible()){
        o.popup_legacy_layout_absent=menu.LegacyRootAddress()==0&&PopupLegacyLayoutAbsent(ui,menu.ButtonCount());o.popup_legacy_visible=!o.popup_legacy_layout_absent;
        const auto popup=ui.UiPresentation()->PopupMenu()->Snapshot();
        for(unsigned i=0;i<menu.ButtonCount();++i)o.popup_original_buttons.push_back(PopupSourceButton(popup.x,popup.y,i));}
}

inline void WriteNativePropertyComparisonSnapshot(const std::filesystem::path& directory,
    std::uint32_t request,HWND window,NativeSystemPropertyPage& page,NativeInventorySession& inventory,
    PlayerManagerObjectState& players,NativeCeguiUiSession& ui) {
    const auto view=page.Page().Presentation();
    if(!view || !view->Presented())return;
    NativeSmokeObservation observed;
    observed.window=window;
    ObservePropertyPopup(observed,page,inventory,players,ui);
    const auto list=view->Snapshot();
    RECT client{};
    if(!GetClientRect(window,&client))throw std::runtime_error("Property comparison client bounds");
    auto path=directory/(L"compare-property-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(request)+L".json");
    auto temporary=path;temporary+=L".tmp";
    std::ofstream out(temporary,std::ios::trunc);
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    const auto box=[&](const std::array<float,4>& r){out << '[' << r[0] << ',' << r[1] << ',' << r[2] << ',' << r[3] << ']';};
    out << "{\"request\":" << request << ",\"client\":[" << client.right << ',' << client.bottom
        << "],\"category\":" << observed.property_category << ",\"hover\":" << list.hover
        << ",\"hover_id\":" << observed.property_hover_id << ",\"hover_sequence\":" << observed.property_hover_sequence
        << ",\"hover_count\":" << observed.property_hover_count << ",\"scroll\":" << list.scroll
        << ",\"max_scroll\":" << list.maximum << ",\"cure\":";
    box(observed.property_category0);
    out << ",\"rows\":[";
    if(view->IsVisible("PropertyList",true)){
        NativeInventoryPropertyReader reader(inventory);
        const auto bounds=view->Rectangle("PropertyList");
        for(std::size_t i=0;i<list.rows.size();++i){
            if(i)out << ',';
            const auto& row=list.rows[i];
            const auto item=reader.FindSequence(row.sequence);
            const float top=list.area[0]+static_cast<float>(i)*list.row_height-list.scroll;
            const float visibleTop=std::max(top,list.area[0]);
            const float visibleBottom=std::min(top+list.row_height,list.area[1]);
            out << "{\"index\":" << i << ",\"sequence\":" << row.sequence << ",\"id\":" << (item?item->id:0)
                << ",\"count\":" << (item?item->count:0) << ",\"rect\":";
            if(visibleBottom>visibleTop)
                box({bounds[0]+list.area[2],bounds[1]+visibleTop,list.area[3]-list.area[2],visibleBottom-visibleTop});
            else out << "null";
            out << '}';
        }
    }
    out << "],\"popup\":[";
    if(page.Menu().Visible()){
        const auto popup=ui.UiPresentation()->PopupMenu();
        if(popup && popup->Presented()){
            const auto snapshot=popup->Snapshot();
            for(unsigned index=0;index<snapshot.entries.size();++index){
                if(index)out << ',';
                out << "{\"enabled\":" << (snapshot.entries[index].enabled?"true":"false") << ",\"rect\":";
                box(popup->Rectangle(index));
                out << '}';
            }
        }
    }
    out << "],\"targets\":[";
    const auto selector=page.Selector().Presentation();
    if(observed.selector_visible && selector && selector->Presented()){
        for(unsigned card=0;card<observed.selector_cards;++card){
            if(card)out << ',';
            const auto role=observed.selector_roles.at(card);
            out << "{\"card\":" << card << ",\"role\":" << role << ",\"hp\":"
                << observed.selector_player_stats.at(role)[0] << ",\"max_hp\":"
                << observed.selector_player_maximum.at(role)[0] << ",\"rect\":";
            box(selector->Rectangle("BtnRole"+std::to_string(card)));
            out << '}';
        }
    }
    out << "]}";out.close();
    if(!out || !MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("publish Property comparison snapshot");
}
}
