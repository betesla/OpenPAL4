#pragma once
#include "native_smoke_observation.h"
#include "native_trade_legacy_boundary.h"
#include "ui/game/native_trade_window.h"
#include "core/inventory/native_inventory_session.h"
#include "core/inventory/native_inventory_property_reader.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "ui/game/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <bit>
#include <cmath>
namespace pal4::rmlui::test {
inline void ObserveTradeInventory(NativeSmokeObservation& o,NativeInventorySession& inventory){
    NativeInventoryPropertyReader reader(inventory);
    for(int category=0;category<5;++category)for(int i=0;i<reader.Count(category);++i){
        const auto item=reader.AtReverse(category,unsigned(i));
        if(!item)throw std::runtime_error("Trade inventory category has missing entry");
        // Expected proceeds come from the live definition, independently of UI text.
        o.trade_items[item->sequence]={item->id,item->count,std::bit_cast<int>(inventory.ReadDword(item->definition+0x90u))/4};
    }
    o.inventory_money=std::bit_cast<int>(inventory.ReadDword(inventory.Address()+0x134u));
}
inline void ObserveTradePage(NativeSmokeObservation& o,NativeTradeWindow& page,NativeCeguiUiSession& ui){
    const auto view=page.Presentation();if(!view||!view->Presented())return;
    o.trade_legacy_absent=page.RootAddress()==0&&TradeLegacyLayoutAbsent(ui);
    o.trade_geometry=true;
    // Independent 800x600 reference: original TradeWindow.xml UnifiedAreaRect,
    // accumulated through its source parents (ui.cpk hash checked by wrapper).
    const std::map<std::string,std::array<float,4>> source{
        {"List",{379,38,304,404}},{"EditDescription",{39,329,292,98}},
        {"EditProp",{39,460,292,76}},{"StaticMoney",{572,514,68,20}},
        {"StaticNeedMoney",{572,472,68,20}},{"BtnOk",{161,558,151,33}},
        {"BtnCancel",{452,558,151,33}},{"BtnLeftArrow",{378,5,28,34}},
        {"BtnRightArrow",{652,5,28,34}}};
    for(const auto& [name,prior]:source){const auto rect=view->Rectangle(name);
        for(unsigned i=0;i<4;++i)if(std::abs(rect[i]-prior[i])>.02f)o.trade_geometry=false;
    }
}
}
