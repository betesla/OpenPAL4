#pragma once
#include "native_smoke_observation.h"
#include "ui/game/native_system_magic_page.h"
#include "core/combat/native_magic_window_layout.h"
#include "core/combat/native_magic_window_records.h"
#include "core/characters/native_role_selector.h"
#include "core/combat/native_magic_window_stunt_action.h"
#include "core/inventory/native_inventory_session.h"
#include "core/characters/native_player_hud_stats_data.h"
#include "core/base/game_text_conversion.h"
#include "native_magic_legacy_boundary.h"
#include "ui/game/control_page_view.h"
#include "core/base/indexed_key_value_collection.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <cstring>
#include <bit>
#include <cmath>
namespace pal4::rmlui::test {
inline void ObserveStuntInventory(NativeSmokeObservation& o,NativeInventorySession& inventory){
    for(std::size_t i=0;i<inventory.PropertyRecordCount();++i){const auto record=inventory.PropertyRecordAt(i);const auto key=inventory.ReadDword(record);const auto count=inventory.ItemCount(key);if(count)o.stunt_inventory[key]=count;}
}
inline void ObserveMagicParty(NativeSmokeObservation& o,PlayerManagerObjectState& players){
    NativePlayerHudStatsData stats(players);
    for(unsigned c=0;c<4;++c){const auto p=PlayerManagerObject::GetPlayerByIndex(reinterpret_cast<unsigned>(&players),int(c));if(!p)continue;
        o.magic_stats[c]={stats.PlayerStat(p+0x654,7),stats.PlayerStat(p+0x654,9),stats.PlayerStat(p+0x654,8)};
        IndexedKeyValueCollectionState collection;std::memcpy(&collection,reinterpret_cast<const void*>(p+0x938),sizeof(collection));
        // Five Magic maps contain key/value pairs. The final slot at +0xa0
        // belongs to FixedSortedValueArray and contains four-byte Stunt keys.
        for(unsigned category=0;category<5;++category){const auto& slot=collection.slots[category];for(auto a=slot.begin;a<slot.end;a+=8){unsigned key{},value{};std::memcpy(&key,reinterpret_cast<const void*>(a),4);std::memcpy(&value,reinterpret_cast<const void*>(a+4),4);o.magic_collections[c][key]=std::bit_cast<int>(value);}}
        const auto& stunts=collection.slots[5];for(auto a=stunts.begin;a<stunts.end;a+=4){unsigned key{};std::memcpy(&key,reinterpret_cast<const void*>(a),4);o.magic_party_stunts[c].push_back(key);}
    }
}
inline void ObserveMagic(NativeSmokeObservation& o,NativeSystemMagicPage& page,NativeCeguiUiSession& ui){
    const auto& records=page.Records();
    const auto view=page.Presentation();o.magic_visible=view&&view->Presented();if(!o.magic_visible)return;
    auto& layout=page.Layout();o.magic_character=layout.State().selected_character_index;o.magic_category=layout.State().category_position;
    o.magic_legacy_hidden=!layout.RootAddress();o.magic_legacy_absent=layout.IsLive()&&o.magic_legacy_hidden&&MagicLegacyLayoutAbsent(ui);o.magic_navigation=layout.Word(0x3cu);
    const auto snapshot=view->Snapshot();const auto text=[&](const std::string& name){auto i=snapshot.controls.find(name);return i!=snapshot.controls.end()?i->second.text.value_or(""):std::string{};};
    o.magic_geometry=o.magic_values_valid=true;
    for(const auto& [name,source]:MagicSourceRectangles()){const auto r=view->Rectangle(name);for(unsigned j=0;j<4;++j)if(std::abs(r[j]-source[j])>=.02f){o.magic_geometry=false;o.magic_geometry_error+=name+"["+std::to_string(j)+"]="+std::to_string(r[j])+"/"+std::to_string(source[j])+";";}}
    for(unsigned i=0;i<7;++i){const auto name="BtnStunt"+std::to_string(i);const auto size=view->RelativeSize(name),source=MagicSourceStuntSizes()[i];if(std::abs(size[0]-source[0])>.00001f||std::abs(size[1]-source[1])>.00001f){o.magic_geometry=false;o.magic_geometry_error+=name+" relative source mismatch;";}}
    const auto key=[&](unsigned w){return layout.ControlKey(w);};
    if(o.magic_category){for(unsigned i=0;i<6;++i){const auto suffix=std::to_string(i);if(!view->IsVisible("BtnMagicPoint"+suffix,true))continue;const auto id=key(layout.Panel().At(0xf0+4*i));const auto* record=records.FindMagic(id);if(!record){o.magic_values_valid=false;continue;}
            o.magic_values_valid&=ConvertGameTextToUtf8(records.Text(record->name_address))==std::optional(text("StaticMagicName"+suffix));
            o.magic_rows.push_back({id,i,record->threshold_3c,(o.magic_collections[o.magic_character].contains(id)?o.magic_collections[o.magic_character].at(id):0),record->cast_cost,view->IsEnabled("BtnMagicPoint"+suffix)});
            if(view->IsSelected("StaticMagicName"+suffix)){const auto d=records.MagicDetails(id);o.magic_values_valid&=d&&ConvertGameTextToUtf8(d->title)==std::optional(text("EditInfo"))&&ConvertGameTextToUtf8(d->description)==std::optional(text("EditProp"));}
        }}else{for(unsigned i=0;i<7;++i){const auto suffix=std::to_string(i);if(!view->IsVisible("BtnStunt"+suffix,true))continue;const auto id=key(layout.Panel().At(0x108+4*i));const auto r=records.FindStunt(id);o.magic_values_valid&=r&&ConvertGameTextToUtf8(records.Text(r->name_address))==std::optional(text("BtnStunt"+suffix));o.magic_stunts.push_back(id);
            if(r){unsigned target{};std::memcpy(&target,reinterpret_cast<const void*>(records.StuntAddress(id)+0x88),4);o.stunt_rows.push_back({id,i,r->kind,r->effect_id,target,r->required_stat,r->counter_cost,page.Stunts().CanUse(id),r->item_ids,r->item_counts});}
        }}
    auto& selector=page.Selector();o.selector_visible=selector.Visible();o.selector_cards=selector.VisibleCardCount();for(unsigned i=0;i<o.selector_cards;++i)o.selector_roles[i]=selector.CardRole(i);
}
}
