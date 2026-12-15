#pragma once
#include "native_smoke_observation.h"
#include "native_save_failure_fixture.h"
#include "core/saves/native_game_save_summary.h"
#include "ui/game/system_menu_view.h"
#include "ui/game/slot_list_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>
namespace pal4::rmlui::test {
// Opt-in game-loop observer. Only ordinary input requests mutations; archive and
// owner access below are read-only checks, never replacement save services.
class NativeSystemSaveSmoke final {
    unsigned stage_{},due_{},last_stage_=~0u,stage_frame_{},scene_frames_{};
    std::vector<unsigned char> original_dat_,original_png_;
    std::string world_,area_;unsigned story_{};
    bool open_failure_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SAVE_OPEN_FAILURE",nullptr,0)>0;
    bool open_failure_verified_{};
    static std::vector<unsigned char> Bytes(const std::filesystem::path& p){
        std::ifstream file(p,std::ios::binary);if(!file)throw std::runtime_error("system save private archive missing");
        return {(std::istreambuf_iterator<char>(file)),{}};
    }
    void Unchanged(const std::filesystem::path& root)const{
        if(Bytes(root/"save/0.dat")!=original_dat_||Bytes(root/"save/0.png")!=original_png_)
            throw std::runtime_error("cancelled embedded Save changed private archive/thumbnail");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        if(stage_==100)return true;
        if(stage_!=last_stage_){last_stage_=stage_;stage_frame_=frame;
            std::ofstream progress(output/"system-save-progress.json");progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"save_count\":"<<o.successful_saves<<"}";}

        if(frame>stage_frame_+120)throw std::runtime_error("embedded Save stalled at stage "+std::to_string(stage_));
        if(frame<due_)return false;
        if(!o.presentation)throw std::runtime_error("embedded Save presentation missing");
        const auto& ui=*o.presentation;const auto view=ui.SystemMenu();const auto root=output.parent_path();
        const auto key=[&](unsigned value,unsigned scan){QueueSmokeKey(o.window,value,scan);due_=frame+2;};
        if(stage_==0&&o.scene&&o.game_state==1&&o.player_scene_ready){
            if(o.successful_saves)throw std::runtime_error("embedded Save unexpected previous writer");
            original_dat_=Bytes(root/"save/0.dat");original_png_=Bytes(root/"save/0.png");world_=o.world;area_=o.area;story_=o.story;
            capture(output/"system-save-before.rgba");key(VK_F7,65);stage_=1;
        }else if(stage_==1&&ui.SystemMenuVisible()&&view){
            if(!o.system_legacy_layout_absent||!view->Snapshot().enabled[0])throw std::runtime_error("source scene forbids embedded Save or creates old controls");
            if(view->Snapshot().storage!=1)throw std::runtime_error("original System visibility did not select Save");
            const auto list=view->StorageList()->Snapshot();
            if(list.page!=0||list.hover!=0||list.rows!=10)throw std::runtime_error("embedded Save occupied row selection");
            key(VK_RETURN,28);stage_=2;
        }else if(stage_==2&&ui.ActivePromptOrder()){
            capture(output/"system-save-confirm.rgba");key(VK_ESCAPE,1);stage_=3;
        }else if(stage_==3&&ui.SystemMenuVisible()&&!ui.ActivePromptOrder()){
            if(o.successful_saves||view->Snapshot().storage!=1)throw std::runtime_error("cancelled embedded Save committed or lost page");
            Unchanged(root);capture(output/"system-save-cancelled.rgba");key(VK_ESCAPE,1);stage_=4;
        }else if(stage_==4&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            Unchanged(root);key(VK_ESCAPE,1);stage_=5;
        }else if(stage_==5&&o.game_state==2&&!ui.SystemMenuVisible()){
            Unchanged(root);key(VK_ESCAPE,1);
        }else if(stage_==5&&o.scene&&o.game_state==1&&!ui.SystemMenuVisible()){
            if(view->Snapshot().document_open)throw std::runtime_error("cancelled embedded Save retained document");
            Unchanged(root);key(VK_F7,65);stage_=6;
        }else if(stage_==6&&ui.SystemMenuVisible()&&view->Snapshot().storage==1){
            Unchanged(root);key(VK_RETURN,28);stage_=7;
        }else if(stage_==7&&ui.ActivePromptOrder()){
            key(VK_RETURN,28);stage_=8;
        }else if(stage_==8&&ui.SystemMenuVisible()&&!ui.ActivePromptOrder()){
            const auto list=view->StorageList()->Snapshot();
            if(open_failure_mode_&&!open_failure_verified_){
                if(o.successful_saves||o.rejected_saves!=1u||o.thumbnail_written||o.selected_save_slot!=0||
                   o.game_state!=2u||view->Snapshot().storage!=1||list.rows!=10||list.page!=0||list.hover!=0)
                    throw std::runtime_error("rejected embedded Save lost original page/selection or wrote files");
                Unchanged(root);capture(output/"system-save-open-rejected.rgba");
                RestorePrivateSaveSlotForRetry(output);open_failure_verified_=true;
                key(VK_RETURN,28);stage_=7;return false;
            }
            if(o.successful_saves!=1||!o.thumbnail_written||o.selected_save_slot!=0||view->Snapshot().storage!=1||list.rows!=10||list.page!=0||list.hover!=0)
                throw std::runtime_error("embedded Save did not write once and refresh selected row");
            NativeGameSaveSummaryReader reader;const auto saved=reader.ReadSlot(root,0);
            if(!saved||saved->header.game_global!=story_||!std::filesystem::file_size(root/"save/0.png")||Bytes(root/"save/0.dat")==original_dat_)
                throw std::runtime_error("embedded Save archive summary/thumbnail/write evidence missing");
            capture(output/"system-save-refreshed.rgba");key(VK_ESCAPE,1);stage_=9;
        }else if(stage_==9&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            key(VK_ESCAPE,1);stage_=10;
        }else if(stage_==10&&o.game_state==2&&!ui.SystemMenuVisible()){
            key(VK_ESCAPE,1);
        }else if(stage_==10&&o.scene&&o.game_state==1&&!ui.SystemMenuVisible()){
            if(open_failure_mode_&&(!open_failure_verified_||o.rejected_saves!=1u))throw std::runtime_error("embedded Save retry lost rejected-write evidence");
            if(o.successful_saves!=1||view->Snapshot().document_open||o.world!=world_||o.area!=area_||o.story!=story_)
                throw std::runtime_error("embedded Save changed scene/count or retained document");
            if(++scene_frames_<30)return false;
            capture(output/"system-save-after.rgba");std::ofstream report(output/"system-save.json");
            report<<"{\"status\":\"passed\",\"ordinary_keyboard_input\":true,\"source_save_permitted\":true,\"legacy_layout_absent\":true,"
                "\"cancel_preserves_files\":true,\"cancel_close_reopen_confirm\":true,\"actual_embedded_save\":true,\"actual_thumbnail_write\":true,"
                "\"selected_row_refreshed\":true,\"documents_released\":true,\"save_count\":1,\"saved_slot\":0,"
                "\"file_open_failure_verified\":"<<(open_failure_verified_?"true":"false")<<",\"same_page_retry\":"<<(open_failure_verified_?"true":"false")
                <<",\"rejected_saves\":"<<o.rejected_saves<<",\"post_save_scene_frames\":"<<scene_frames_<<"}";
            report.close();if(!report)throw std::runtime_error("embedded Save receipt write");stage_=100;return true;
        }
        return false;
    }
};
}
