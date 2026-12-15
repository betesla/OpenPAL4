#pragma once
#include "native_smoke_observation.h"
#include "native_smith_legacy_boundary.h"
#include "core/inventory/native_smith_window.h"
#include "core/inventory/native_inventory_session.h"
#include "core/characters/player_manager_object.h"
#include <cstring>
#include "core/inventory/native_inventory_prescriptions.h"
#include "core/inventory/native_prescription_record_catalog.h"
#include "core/inventory/native_crafting_requirements.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "core/base/game_text_conversion.h"
#include "ui/game/control_page_view.h"
#include "ui/rmlui/views/viewport.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <cmath>
namespace pal4::rmlui::test {
inline void ObserveSmithInventory(NativeSmokeObservation& o,NativeInventorySession& inventory,const PlayerManagerObjectState& players){
    for(std::size_t i=0;i<inventory.PropertyRecordCount();++i){const auto key=inventory.ReadDword(inventory.PropertyRecordAt(i));const auto count=inventory.ItemCount(key);if(count)o.smith_items[key]=count;}
    for(unsigned type=0;type<7;++type)for(unsigned i=0;i<inventory.EquipmentCount(type);++i){const auto a=inventory.EquipmentAt(type,i),seq=inventory.ReadDword(a+0x190);o.smith_equipment[seq]=inventory.ReadDword(a+0x90);
        auto& e=o.smith_equipment_values[seq];e.definition=inventory.ReadDword(a+0x90);e.type=type;e.potential=inventory.ReadDword(a+0x184);e.lingyun=inventory.ReadDword(a+0x17c);e.enchantment=inventory.ReadDword(a+0x180);std::memcpy(e.attributes.data(),reinterpret_cast<const void*>(a),sizeof(e.attributes));
        unsigned n{};for(const unsigned offset:{0x98u,0xb8u,0x108u,0xf8u}){const auto ptr=inventory.ReadDword(a+offset+4);e.texts[n++]=ConvertGameTextToUtf8(ptr?std::string_view(reinterpret_cast<const char*>(ptr)):std::string_view{}).value();}
        for(const auto& player:players.slots){const auto p=reinterpret_cast<unsigned>(&player);for(unsigned slot=0;slot<6;++slot)e.worn|=inventory.ReadDword(p+0x920+slot*4)==seq;}
}
    o.inventory_money=int(inventory.ReadDword(inventory.Address()+0x134));
}
inline void ObserveSmith(NativeSmokeObservation& o,NativeSmithWindow& page,NativeInventorySession& inventory,const NativePrescriptionRecordCatalog& recipes,unsigned activity,bool system,NativeCeguiUiSession& ui){
    o.smith_system=system;
    const auto view=page.Presentation();o.smith_visible=view&&view->Presented();o.smith_preview=page.FrameWord(0x9c);o.smith_effect=page.FrameWord(0xa8);if(!o.smith_visible)return;
    const auto owner=page.FrameAddress();o.smith_activity=activity>=owner&&activity<owner+0xfc?activity-owner:0;o.smith_mode=page.FrameWord(0xb4);o.smith_navigation=page.FrameWord(0x3c);o.smith_selection=(page.FrameWord(0x80)>>8&255)!=0;o.smith_preview=page.FrameWord(0x9c);o.smith_effect=page.FrameWord(0xa8);
    o.smith_legacy_absent=!page.RootAddress()&&SmithLegacyLayoutAbsent(ui);
    o.smith_geometry=true;
    // Independent original XML rectangles accumulated through source parents.
    // Source controls use absolute offsets in both 800x600 and 800x540 roots.
    const std::map<std::string,std::array<float,4>> source{
        {"ListEquipment",{47,35,306,189}},{"ListPrescription",{377,35,306,189}},
        {"EditEquipmentInfo",{57,249,292,99}},{"EditEquipmentAttr",{57,379,292,127}},
        {"EditPrescriptionInfo",{387,249,292,99}},{"EditPrescriptionAttr",{387,379,292,127}},
        {"ButtonLeft",{48,2,28,34}},{"ButtonRight",{322,2,28,34}}};
    for(const auto& [name,prior]:source){const auto rect=view->Rectangle(name);
        for(unsigned i=0;i<4;++i)if(std::abs(rect[i]-prior[i])>.02f){o.smith_geometry=false;o.smith_error+=name+" geometry;";}
    }
    // The mode tabs retain the source dimensions and vertical offsets, with
    // their original 11dp inset measured from the responsive viewport edge.
    RECT client{};
    if (!GetClientRect(o.window, &client)) throw std::runtime_error("Smith client geometry unavailable");
    const UiViewport viewport(client.right, client.bottom);
    const float tab_left = viewport.ToSource(float(client.right), 0.f)[0] - 11.f - 65.f;
    for (const auto& [name, top] : {std::pair{"ButtonFound", 165.f},
                                    std::pair{"ButtonSmithery", 221.f},
                                    std::pair{"ButtonAddMagic", 273.f}}) {
        const auto rect = view->Rectangle(name);
        if (std::abs(rect[0] - tab_left) > .51f / viewport.Scale() ||
            std::abs(rect[1] - top) > .02f ||
            std::abs(rect[2] - 65.f) > .02f || std::abs(rect[3] - 65.f) > .02f) {
            o.smith_geometry = false;
            o.smith_error += std::string(name) + " right-anchored geometry;";
        }
    }
    NativeInventoryPrescriptions learned(inventory,recipes);NativeCraftingRequirements requirements(recipes,inventory);const auto list=view->ListSnapshot("ListPrescription");o.smith_values_valid=list.rows.size()==unsigned(learned.Count(o.smith_mode));
    for(unsigned row=0;row<list.rows.size();++row){const auto key=learned.At(o.smith_mode,row),record=recipes.Address(key);const auto& r=list.rows[row];
        ObservedSmithRecipe value;value.key=key;value.row=row;value.product=requirements.Product(key);value.usable=requirements.AreMet(key);value.element=requirements.HasEquipmentMaterial(key);value.limit=requirements.ProductAtLimit(value.product);
        for(unsigned i=0;i<4;++i){const auto id=inventory.ReadDword(record+0x98+i*4),amount=inventory.ReadDword(record+0xa8+i*4);if(int(amount)>0)value.materials.emplace(id,amount);}
        std::memcpy(value.words.data(),reinterpret_cast<const void*>(record),sizeof(value.words));
        value.texts[0]=ConvertGameTextToUtf8(recipes.Text(inventory.ReadDword(record+0x28))).value();value.texts[1]=ConvertGameTextToUtf8(recipes.Text(inventory.ReadDword(record+8))).value();
        for(unsigned type=0;type<3;++type){const auto data=inventory.ReadDword(record+0x38+type*0x10);const auto length=inventory.ReadDword(record+0x3c+type*0x10);value.texts[2+type]=ConvertGameTextToUtf8(data?std::string_view(reinterpret_cast<const char*>(data),length):std::string_view{}).value();}
        for(const auto& [seq,e]:o.smith_equipment_values)if(!e.worn&&value.words[(0x7c+e.type*4)/4]>0&&value.usable){
            if(o.smith_mode==1&&int(e.potential)>0&&!requirements.BelowRecipePotential(key,seq))value.eligible_targets.push_back(seq);
            if(o.smith_mode==2&&requirements.MeetsRecipeProperty(key,seq)&&!requirements.HasEnchantment(seq))value.eligible_targets.push_back(seq);
        }
        o.smith_recipes.push_back(value);o.smith_values_valid&=r.key==key&&r.text==ConvertGameTextToUtf8(recipes.Text(inventory.ReadDword(record+8))).value();
        for(const auto& cell:r.cells)o.smith_values_valid&=cell.dimmed==!value.usable;
    }
    o.smith_details_valid=true;if(list.hover>=0&&unsigned(list.hover)<list.rows.size()){
        const auto record=recipes.Address(list.rows[list.hover].key);const auto state=view->Snapshot();const auto p=state.controls.find("EditPrescriptionInfo");
        o.smith_details_valid=p!=state.controls.end()&&p->second.text==ConvertGameTextToUtf8(recipes.Text(inventory.ReadDword(record+0x18)));
    }
}
}
