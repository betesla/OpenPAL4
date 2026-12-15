#pragma once
#include "native_smoke_observation.h"
#include "native_save_failure_fixture.h"
#include "ui/game/slot_list_view.h"
#include "core/saves/native_game_save_summary.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>
namespace pal4::rmlui::test {
// Used only by the opt-in hidden --play smoke. The existing Load driver reaches
// the scene; all state transitions below are ordinary window keyboard input.
class NativeSaveSmoke final {
    std::filesystem::path output_;
    unsigned stage_{},due_{},scene_frames_{},last_reported_stage_=~0u;
    bool open_failure_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SAVE_OPEN_FAILURE",nullptr,0)>0;
    bool open_failure_verified_{};
    std::vector<unsigned char> original_dat_,original_png_;
    static std::vector<unsigned char> Bytes(const std::filesystem::path& path){
        std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("save smoke missing private archive");
        return {(std::istreambuf_iterator<char>(file)),{}};
    }
    void Unchanged()const{
        if(Bytes(output_.parent_path()/"save/0.dat")!=original_dat_||Bytes(output_.parent_path()/"save/0.png")!=original_png_)
            throw std::runtime_error("cancelled save changed private files");
    }
public:
    explicit NativeSaveSmoke(std::filesystem::path output):output_(std::move(output)),
        original_dat_(Bytes(output_.parent_path()/"save/0.dat")),original_png_(Bytes(output_.parent_path()/"save/0.png")){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        if(!o.presentation)throw std::runtime_error("save smoke needs native presentation");
        if(stage_!=last_reported_stage_||frame%60==0){std::ofstream progress(output_/"save-progress.json");
            progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"game_state\":"<<o.game_state<<",\"save_visible\":"<<o.presentation->SaveListVisible()<<",\"save_count\":"<<o.successful_saves<<",\"story\":"<<o.story<<"}";last_reported_stage_=stage_;}
        if(frame<due_)return false;
        const auto& presentation=*o.presentation;
        const auto view=presentation.SaveList();
        const auto key=[&](unsigned value,unsigned scan){QueueSmokeKey(o.window,value,scan);due_=frame+2;};
        if(stage_==0 && o.scene&&o.game_state==1&&o.player_scene_ready){
            capture(output_/"before-save.rgba");
            if(!PostMessageW(o.window,WM_KEYDOWN,VK_SPACE,1u|(57u<<16)))throw std::runtime_error("save smoke Space down");due_=frame+5;stage_=101;
        }else if(stage_==101){
            if(!PostMessageW(o.window,WM_KEYUP,VK_SPACE,0xc0000001u|(57u<<16)))throw std::runtime_error("save smoke Space up");due_=frame+2;stage_=1;
        }else if(stage_==1&&presentation.SaveListVisible()){
            if(o.game_state!=9||!view||view->Snapshot().rows!=10||o.successful_saves)throw std::runtime_error("actual saver did not own Save state");
            capture(output_/"save-list.rgba");
            for(unsigned i=0;i<9;++i){QueueSmokeKey(o.window,VK_LEFT,203);QueueSmokeKey(o.window,VK_UP,200);}due_=frame+2;stage_=2;
        }else if(stage_==2&&presentation.SaveListVisible()){
            if(view->Snapshot().page!=0||view->Snapshot().hover!=0)throw std::runtime_error("save smoke did not select occupied slot0");
            key(VK_RETURN,28);stage_=3;
        }else if(stage_==3&&presentation.ActivePromptOrder()){
            capture(output_/"save-confirm.rgba");key(VK_ESCAPE,1);stage_=4;
        }else if(stage_==4&&presentation.SaveListVisible()&&!presentation.ActivePromptOrder()){
            if(o.successful_saves)throw std::runtime_error("cancelled save called real backend");Unchanged();
            key(VK_ESCAPE,1);stage_=5;
        }else if(stage_==5&&o.scene&&o.game_state==1&&!presentation.SaveListVisible()){
            if(view&&view->Snapshot().document_open)throw std::runtime_error("save close retained document");Unchanged();
            if(!PostMessageW(o.window,WM_KEYDOWN,VK_SPACE,1u|(57u<<16)))throw std::runtime_error("save smoke reopen down");due_=frame+5;stage_=102;
        }else if(stage_==102){
            if(!PostMessageW(o.window,WM_KEYUP,VK_SPACE,0xc0000001u|(57u<<16)))throw std::runtime_error("save smoke reopen up");due_=frame+2;stage_=6;
        }else if(stage_==6&&presentation.SaveListVisible()&&o.game_state==9){
            key(VK_RETURN,28);stage_=7;
        }else if(stage_==7&&presentation.ActivePromptOrder()){
            key(VK_RETURN,28);stage_=8;
        }else if(stage_==8&&presentation.SaveListVisible()&&!presentation.ActivePromptOrder()){
            if(open_failure_mode_&&!open_failure_verified_){
                if(o.successful_saves||o.rejected_saves!=1u||o.thumbnail_written||o.selected_save_slot!=0||
                   o.game_state!=9u||view->Snapshot().rows!=10||view->Snapshot().hover!=0)
                    throw std::runtime_error("rejected real save did not retain original page/selection and zero writes");
                Unchanged();capture(output_/"save-open-rejected.rgba");
                // Test-only filesystem fixture: lift only this private slot's
                // read-only bit, then use the same ordinary UI path to retry.
                RestorePrivateSaveSlotForRetry(output_);
                open_failure_verified_=true;key(VK_RETURN,28);stage_=7;return false;
            }
            if(o.successful_saves!=1||!o.thumbnail_written||o.selected_save_slot!=0||view->Snapshot().rows!=10||view->Snapshot().hover!=0)
                throw std::runtime_error("actual save did not write thumbnail/archive exactly once and refresh selected row");
            NativeGameSaveSummaryReader reader;const auto saved=reader.ReadSlot(output_.parent_path(),0);
            if(!saved||saved->header.game_global!=o.story||!std::filesystem::file_size(output_.parent_path()/"save/0.png"))
                throw std::runtime_error("written private archive summary or PNG missing");
            capture(output_/"save-refreshed.rgba");key(VK_ESCAPE,1);stage_=9;
        }else if(stage_==9&&o.scene&&o.game_state==1&&!presentation.SaveListVisible()&&!presentation.ActivePromptOrder()){
            if(o.successful_saves!=1||(view&&view->Snapshot().document_open))throw std::runtime_error("saved page retirement or save count changed");
            if(open_failure_mode_&&(!open_failure_verified_||o.rejected_saves!=1u))throw std::runtime_error("save retry lost actual rejected-write evidence");
            if(++scene_frames_<30)return false;
            capture(output_/"after-save.rgba");std::ofstream report(output_/"gameplay.json");
            report<<"{\"status\":\"passed\",\"scope\":\"actual native save-point write\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"save_backend\":\"rmlui\","
                "\"ordinary_keyboard_input\":true,\"cancel_close_reopen_confirm\":true,\"cancel_preserves_files\":true,\"actual_archive_restore\":true,\"actual_game_save\":true,\"actual_thumbnail_write\":true,\"save_count\":"<<o.successful_saves
                <<",\"file_open_failure_verified\":"<<(open_failure_verified_?"true":"false")<<",\"same_page_retry\":"<<(open_failure_verified_?"true":"false")<<",\"rejected_saves\":"<<o.rejected_saves
                <<",\"saved_slot\":0,\"post_save_scene_frames\":"<<scene_frames_<<",\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"loading_frames\":"<<o.loading_frames<<",\"frames\":"<<frame
                <<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";
            report.close();if(!report)throw std::runtime_error("save smoke receipt write failed");return true;
        }
        return false;
    }
};
}
