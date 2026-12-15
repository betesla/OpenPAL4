#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
#include <bit>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
namespace pal4::rmlui::test {
class NativeHudHelpSmoke final {
    unsigned stage_{},due_{},topic_row_{},content_row_{},frame_id_{},saves_{},seeds_{},first_record_{},frames_{},scene_frames_{};
    std::array<unsigned,8> seen_{};std::vector<unsigned> actors_;std::set<unsigned> read_;
    std::string world_,area_;unsigned story_{};int money_{};bool done_{};
    unsigned archive_stage_{};
public:
    bool AfterArchive(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,const std::function<void(const std::filesystem::path&)>& capture){
        if(archive_stage_==3)return true;if(frame<due_)return false;
        auto expected=seen_;for(auto id:read_)expected[id/32]|=1u<<(id%32);
        if(o.help_seen!=expected)throw std::runtime_error("Help seen flags lost across actual archive loading");
        const auto click=[&](const std::shared_ptr<portable::ControlPageView>& page,const char* name){
            const auto point=SmokeControlPoint(o.window,*page,name);
            for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point))throw std::runtime_error("Help archive-reopen ordinary input");due_=frame+2;};
        if(archive_stage_==0){if(!o.scene||o.game_state!=1)return false;actors_.clear();click(o.presentation->SceneHud(),"BtnHelp");archive_stage_=1;}
        else if(archive_stage_==1&&o.help_visible){if(!o.help_modal||o.game_state!=10||o.help_frame!=frame_id_||o.help_seeds!=seeds_+1||o.help_documents||o.help_content)throw std::runtime_error("Help original frame cache/constructor changed across archive load");
            capture(output/"hud-help-after-load.rgba");click(o.presentation->Help(),"BtnClose");archive_stage_=2;}
        else if(archive_stage_==2&&o.scene&&o.game_state==1){if(o.help_visible||o.help_modal||o.presentation->Help()->Snapshot().document_open||!o.presentation->SceneHud()->Presented())throw std::runtime_error("Help after-load release/Scene return");
            std::ofstream report(output/"hud-help-after-load.json");report<<"{\"status\":\"passed\",\"actual_archive_load\":true,\"same_help_owner\":true,\"no_reseed\":true,\"seen_flags_preserved\":true,\"real_modal_frame\":true,\"temporary_xml_released\":true,\"document_released\":true,\"hud_restored\":true}";if(!report)throw std::runtime_error("Help archive-reopen receipt");archive_stage_=3;return true;}
        return false;
    }
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,const std::function<void(const std::filesystem::path&)>& capture){
        if(done_)return true;++frames_;
        {std::ofstream progress(output/"hud-help-progress.json");progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"visible\":"<<o.help_visible<<",\"content\":"<<o.help_content<<",\"topics\":"<<o.help_topics<<",\"contents\":"<<o.help_contents<<",\"saves\":"<<o.help_saves<<"}";}
        if(stage_&& (o.world!=world_||o.area!=area_||o.story!=story_||o.inventory_money!=money_))throw std::runtime_error("Help changed unrelated game state");
        if(o.help_visible){if(!o.help_modal||o.game_state!=10||o.help_documents)throw std::runtime_error("Help requires real ModalFrame and released temporary XML");
            if(actors_.empty())actors_=o.help_actor_words;else if(actors_!=o.help_actor_words)throw std::runtime_error("Help advanced frozen ActorControl");
            if(o.presentation->SceneHud()->Presented()||o.hud_pressed)throw std::runtime_error("Help did not hide/release HUD");}
        if(frame<due_)return false;
        const auto key=[&](unsigned vk,unsigned scan){QueueSmokeKey(o.window,vk,scan);due_=frame+2;};
        const auto click=[&](const std::shared_ptr<portable::ControlPageView>& view,const char* name,bool cancel=false){
            const auto point=SmokeControlPoint(o.window,*view,name);
            for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP&&!PostMessageW(o.window,WM_CANCELMODE,0,0))throw std::runtime_error("Help cancel queue");if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point))throw std::runtime_error("Help pointer queue");}due_=frame+2;};
        const auto help=o.presentation->Help();
        const auto check_seen=[&]{auto expected=seen_;unsigned changes{};for(auto id:read_){if(id>=256)throw std::runtime_error("Help selected out-of-range record");expected[id/32]|=1u<<(id%32);}for(unsigned i=0;i<8;++i)changes+=std::popcount(expected[i]^seen_[i]);if(o.help_seen!=expected||o.help_saves!=saves_+changes)throw std::runtime_error("Help original seen-bit/save boundary mismatch");};
        if(stage_==0){if(!o.hud_ready||o.game_state!=1)return false;world_=o.world;area_=o.area;story_=o.story;money_=o.inventory_money;seen_=o.help_seen;saves_=o.help_saves;seeds_=o.help_seeds;
            click(o.presentation->SceneHud(),"BtnHelp",true);stage_=1;}
        else if(stage_==1){if(o.help_visible||o.game_state!=1||o.hud_pressed||o.help_saves!=saves_)throw std::runtime_error("HUD Help cancel invariant: state="+std::to_string(o.game_state)+", help_visible="+std::to_string(o.help_visible)+", pressed="+std::to_string(o.hud_pressed)+", saves="+std::to_string(o.help_saves)+", expected_saves="+std::to_string(saves_));click(o.presentation->SceneHud(),"BtnHelp");stage_=2;}
        else if(stage_==2&&o.help_visible){if(!help||o.help_content||!o.help_topics||o.help_seeds!=seeds_+1)throw std::runtime_error("Help source constructor/topic list");frame_id_=o.help_frame;
            capture(output/"hud-help-topics.rgba");const auto list=help->ListSnapshot("List1");topic_row_=0;for(unsigned i=0;i<list.rows.size();++i)if(list.rows[i].marker){topic_row_=i;break;}
            for(unsigned i=0;i<list.rows.size()+1;++i)key(VK_UP,200);for(unsigned i=0;i<topic_row_;++i)key(VK_DOWN,208);stage_=3;}
        else if(stage_==3&&o.help_visible){if(help->ListSnapshot("List1").hover!=int(topic_row_))throw std::runtime_error("Help original topic navigation");key(VK_RETURN,28);stage_=4;}
        else if(stage_==4&&o.help_content){if(!o.help_contents||help->Snapshot().controls.at("EditInfo").text.value_or("").empty())throw std::runtime_error("Help content/description missing");first_record_=o.help_record;read_.insert(first_record_);check_seen();
            capture(output/"hud-help-content.rgba");const auto list=help->ListSnapshot("List2");content_row_=0;for(unsigned i=0;i<list.rows.size();++i)if(list.rows[i].marker){content_row_=i;break;}
            for(unsigned i=0;i<content_row_;++i)key(VK_DOWN,208);stage_=5;}
        else if(stage_==5&&o.help_content){read_.insert(o.help_record);check_seen();if(help->ListSnapshot("List2").hover!=int(content_row_))throw std::runtime_error("Help original content navigation");key(VK_ESCAPE,1);stage_=6;}
        else if(stage_==6&&o.help_visible&&!o.help_content){if(o.help_contents||!help->Snapshot().controls.at("EditInfo").text.value_or("").empty())throw std::runtime_error("Help layered return did not clear content");check_seen();key(VK_RETURN,28);stage_=7;}
        else if(stage_==7&&o.help_content){if(o.help_record!=first_record_)throw std::runtime_error("Help reread default content");check_seen();click(help,"BtnClose",true);stage_=8;}
        else if(stage_==8&&o.help_visible){if(!o.help_content)throw std::runtime_error("Cancelled Help close changed pane");check_seen();click(help,"BtnClose");stage_=9;}
        else if(stage_==9&&o.scene&&o.game_state==1){if(o.help_visible||o.help_modal||help->Snapshot().document_open||!o.presentation->SceneHud()->Presented())throw std::runtime_error("Help close did not return Scene/release document");check_seen();capture(output/"hud-help-return.rgba");actors_.clear();click(o.presentation->SceneHud(),"BtnHelp");stage_=10;}
        else if(stage_==10&&o.help_visible){if(o.help_frame!=frame_id_||o.help_seeds!=seeds_+1||o.help_content)throw std::runtime_error("Help cached owner/reopen reseeded or retained pane");check_seen();capture(output/"hud-help-reopened.rgba");key(VK_ESCAPE,1);stage_=11;}
        else if(stage_==11&&o.scene&&o.game_state==1){if(o.help_visible||o.help_modal||help->Snapshot().document_open||!o.presentation->SceneHud()->Presented())throw std::runtime_error("Help topic Escape did not release modal page");check_seen();if(++scene_frames_<30)return false;
            std::ofstream report(output/"hud-help.json");report<<"{\"status\":\"passed\",\"ordinary_window_input\":true,\"original_help_rules\":true,\"real_database\":true,\"real_settings_save\":true,\"read_records\":"<<read_.size()<<",\"new_seen_saves\":"<<o.help_saves-saves_<<",\"real_modal_frame\":true,\"temporary_xml_released\":true,\"actor_control_frozen\":true,\"layered_escape\":true,\"pointer_cancel\":true,\"close_reopen\":true,\"cached_owner_no_reseed\":true,\"source_game_state_preserved\":true,\"post_help_scene_frames\":"<<scene_frames_<<",\"observations\":"<<frames_<<",\"full_game_teardown\":false}";if(!report)throw std::runtime_error("Help game receipt");done_=true;return true;}
        return false;
    }
};
}
