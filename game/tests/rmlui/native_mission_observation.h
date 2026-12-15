#pragma once
#include "native_smoke_observation.h"
#include "ui/game/native_mission_window.h"
#include "core/scripting/native_mission_record_catalog.h"
#include "ports/windows_rw/ui/native_numbered_list_data.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/resources/native_game_database.h"
#include "native_mission_legacy_boundary.h"
#include "core/base/game_text_conversion.h"
#include "ui/game/mission_window_quest_list.h"
#include "ui/game/control_page_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <cmath>
namespace pal4::rmlui::test {
inline void ObserveMissionGame(NativeSmokeObservation& o,NativePalGameIVTextureStorage& game){
    for(const auto pointer:game.StoryObjects())o.mission_story_words.push_back(pointer?*reinterpret_cast<const int*>(pointer):0);
}
inline void ObserveMission(NativeSmokeObservation& o,NativeMissionWindow& page,NativePalGameIVTextureStorage& game,const NativeGameDatabase& db,unsigned active,NativeCeguiUiSession& ui){
    const auto view=page.Presentation();o.mission_visible=view&&view->Presented();if(!o.mission_visible)return;
    const auto base=GetModuleHandleA("CEGUIBase.dll");const auto& state=page.State();const auto owner=page.FrameAddress();o.mission_activity_offset=active>=owner&&active<owner+0x90?active-owner:0;o.mission_mode=state.bytes[0x88]!=0;
    o.mission_legacy_hidden=!page.LegacyRootAddress();o.mission_legacy_absent=o.mission_legacy_hidden&&MissionLegacyLayoutAbsent(ui);
    o.mission_navigation=state.Read(0x3cu);
    o.mission_geometry=true;for(const auto& [name,source]:MissionSourceRectangles()){const auto r=view->Rectangle(name);for(unsigned i=0;i<4;++i)if(std::abs(r[i]-source[i])>=.02f){o.mission_geometry=false;o.mission_geometry_error+=name+"["+std::to_string(i)+"]="+std::to_string(r[i])+"/"+std::to_string(source[i])+";";}}
    const auto left=view->ListSnapshot("List"),right=view->ListSnapshot("ListStory");o.mission_rows_valid=o.mission_details_valid=true;
    const auto utf8=[](std::string_view text){const auto value=ConvertGameTextToUtf8(text);if(!value)throw std::runtime_error("Mission observation encoding");return *value;};
    if(o.mission_mode){NativeMissionRecordCatalog records(db);std::vector<MissionRecord> expected;for(const auto& slot:records.Assigned(game))if(slot)expected.push_back(*slot);
        o.mission_rows_valid=left.rows.size()==expected.size();for(unsigned i=0;i<std::min(left.rows.size(),expected.size());++i)o.mission_rows_valid&=left.rows[i].key==expected[i].id&&left.rows[i].text==utf8(expected[i].title)&&left.rows[i].dimmed==(expected[i].availability>0)&&!left.rows[i].rich;
        if(left.hover>=0&&unsigned(left.hover)<left.rows.size()){const auto id=left.rows[left.hover].key;const NativeMissionRecord* selected{};for(const auto& r:records.Records())if(r.id==id)selected=&r;if(!selected)o.mission_details_valid=false;else{const auto snapshot=view->Snapshot();const auto detail=snapshot.controls.find("EditDescription");o.mission_details_valid=detail!=snapshot.controls.end()&&detail->second.text==std::optional(utf8(selected->description));const auto image=snapshot.controls.find("ImgMission");if(!selected->picture.empty())o.mission_details_valid&=image!=snapshot.controls.end()&&image->second.image&&image->second.image->starts_with("pal4-ui:quest/"+utf8(selected->picture)+".png?");}}
    }else{o.mission_chapter_limit=*reinterpret_cast<const int*>(game.GlobalAddress(0x90dec0));std::vector<NumberedGameRecord> expected;for(auto& row:NativeNumberedListData(base,db).GetGameRecords())if(MissionWindowQuestList::IsVisible(row.threshold,o.mission_chapter_limit))expected.push_back(std::move(row));o.mission_rows_valid=left.rows.size()==expected.size()&&right.rows.size()==expected.size();
        for(unsigned i=0;i<std::min({left.rows.size(),right.rows.size(),expected.size()});++i)o.mission_rows_valid&=left.rows[i].key==unsigned(expected[i].threshold)&&left.rows[i].text==utf8(expected[i].first_text)&&right.rows[i].key==left.rows[i].key&&right.rows[i].text==utf8(expected[i].second_text)&&right.rows[i].rich;
    }
}
}
