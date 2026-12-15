#pragma once
#include "native_smoke_observation.h"
#include "core/inventory/native_equipment_window.h"
#include "core/inventory/native_inventory_session.h"
#include "core/base/game_text_conversion.h"
#include "core/characters/native_player_hud_stats_data.h"
#include "native_equipment_legacy_boundary.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <cstring>
#include <cmath>
namespace pal4::rmlui::test {
inline void ObserveEquipment(NativeSmokeObservation& o,NativeEquipmentWindow& page,NativeInventorySession& inventory,PlayerManagerObjectState& players,NativeCeguiUiSession& ui){
    NativePlayerHudStatsData stats(players);
    for(unsigned c=0;c<4;++c){const auto p=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(c));
        if(p){std::memcpy(o.equipment_slots[c].data(),reinterpret_cast<const void*>(p+0x920),24);std::memcpy(o.equipment_stats[c].data(),reinterpret_cast<const void*>(p+0x7a8),84*4);}}
    for(unsigned type=0;type<7;++type)for(unsigned i=0,n=inventory.EquipmentCount(type);i<n;++i){const auto r=inventory.EquipmentAt(type,i);o.equipment_inventory[inventory.ReadDword(r+0x190)]=inventory.ReadDword(r+0x90);}
    const auto view=page.Presentation();o.equipment_visible=view&&view->Presented();if(!o.equipment_visible)return;
    const auto& state=page.State();o.equipment_category=state.Read(0xf0);o.equipment_character=state.Read(0xf4);
    o.equipment_legacy_hidden=!page.LegacyRootAddress();o.equipment_legacy_absent=o.equipment_legacy_hidden&&EquipmentLegacyLayoutAbsent(ui);o.equipment_navigation=state.Read(0x3cu);o.equipment_slot_navigation=state.Read(0x12cu);
    o.equipment_geometry=true;for(const auto& [name,source]:EquipmentSourceRectangles()){const auto r=view->Rectangle(name);for(unsigned i=0;i<4;++i)if(std::abs(r[i]-source[i])>=.02f){o.equipment_geometry=false;o.equipment_geometry_error+=name+"["+std::to_string(i)+"]="+std::to_string(r[i])+"/"+std::to_string(source[i])+";";}}
    const auto snapshot=view->Snapshot();o.equipment_rows_valid=true;const auto c=o.equipment_character;
    for(const auto& row:snapshot.rows){const auto record=inventory.FindInventoryEntry(inventory.Address()+0x7c,row.sequence,7);if(!record||c>=4){o.equipment_rows_valid=false;continue;}
        const auto name=inventory.ReadDword(record+0x9c);const auto required=inventory.ReadDword(record+0x168+c*4);const auto p=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(c));
        const auto level=stats.PlayerStat(p+0x654,4);bool equipped{};
        for(unsigned role=0;role<4;++role){const auto player=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(role));if(!player||!*reinterpret_cast<const unsigned*>(player+0xb08))continue;for(auto value:o.equipment_slots[role])equipped|=value==row.sequence;}
        o.equipment_rows_valid&=name&&ConvertGameTextToUtf8(reinterpret_cast<const char*>(name))==std::optional(row.name)&&row.right_text==(required?std::to_string(required):"--")&&row.disabled==(!required||unsigned(level)<required)&&row.equipped==equipped;
        InventoryItemSlotsState slots;slots.ids=o.equipment_slots[c];o.equipment_row_slots[row.sequence]=InventoryItemSlots::FindSlotOrClassify(slots,record,inventory);
    }
    if(c<4){o.equipment_details=true;for(unsigned i=1;i<=10;++i){const auto f=snapshot.controls.find("StaticAttr"+std::to_string(i));o.equipment_details&=f!=snapshot.controls.end()&&f->second.text&&!f->second.text->empty();}
        // Compare displayed slot names with the real equipped instance owner,
        // independently of the new layout key table.
        constexpr unsigned source_slots[]{0,2,3,1,4,5};
        for(unsigned i=0;i<6;++i){const auto sequence=o.equipment_slots[c][source_slots[i]];const auto record=inventory.FindInventoryEntry(inventory.Address()+0x7c,sequence,7);const auto name=record?inventory.ReadDword(record+0x9c):0u;
            const auto expected=name?ConvertGameTextToUtf8(reinterpret_cast<const char*>(name)):std::optional(std::string{});const auto field=snapshot.controls.find("ImageRoleEquip"+std::to_string(i+1));
            if(!expected||field==snapshot.controls.end()||field->second.text!=expected){o.equipment_details=false;o.equipment_geometry_error+="slot name mismatch "+std::to_string(i+1)+";";}}
    }
    if(const auto sequence=view->HoveredSequence()){
        const auto record=inventory.FindInventoryEntry(inventory.Address()+0x7c,*sequence,7);if(record){const auto text=inventory.ReadDword(record+0xac);o.equipment_details&=(text?ConvertGameTextToUtf8(reinterpret_cast<const char*>(text)):std::optional(std::string{}))==std::optional(snapshot.description);}}
}
}
