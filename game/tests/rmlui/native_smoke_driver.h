#pragma once
#include "native_combat_action_smoke.h"
#include "native_combat_quick_smoke.h"
#include "native_combat_victory_smoke.h"
#include "native_combat_defeat_smoke.h"
#include "native_scene_jump_smoke.h"
#include "native_puzzle_story_smoke.h"
#include "native_picture_menu_smoke.h"
#include "native_movie_menu_smoke.h"
#include "native_cast_menu_smoke.h"
#include "native_quiz_menu_smoke.h"
#include <windows.h>
#include "native_smoke_observation.h"
#include "native_save_smoke.h"
#include "native_system_main_smoke.h"
#include "native_settings_persistence_smoke.h"
#include "native_poetry_story_smoke.h"
#include "native_status_smoke.h"
#include "native_status_story_smoke.h"
#include "native_role_state_smoke.h"
#include "native_property_popup_smoke.h"
#include "native_equipment_smoke.h"
#include "native_magic_smoke.h"
#include "native_stunt_smoke.h"
#include "native_mission_smoke.h"
#include "native_smith_smoke.h"
#include "native_trade_smoke.h"
#include "native_inn_smoke.h"
#include <memory>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include "ui/game/dialog.h"
#include "ui/game/dialog_layout.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/text_window_view.h"
#include "ui/game/slot_list_view.h"
#include "core/saves/native_game_save_summary.h"

namespace pal4::rmlui::test {
// Observes the actual --play owners after complete game frames. Drives only
// ordinary queued window input; never starts scripts or changes game state.
class NativeSmokeDriver final {
    std::filesystem::path output_;
    std::uint32_t frames_{}, skips_{};
    std::uint32_t dialogue_frames_{};
    bool requested_{}, done_{};
    bool rmlui_{};bool select_script_mode_{},worldmap_script_mode_{};
    std::uint64_t first_dialogue_id_{};
    std::uint32_t first_shown_{},first_characters_{},confirm_inputs_{};
    bool first_captured_{};
    bool about_mode_{};
    bool exit_menu_mode_{};
    bool tutorial_mode_{},tutorial_seen_{},tutorial_next_captured_{};
    unsigned tutorial_shown_frame_{},tutorial_closed_frame_{};
    unsigned about_stage_{},about_record_{},about_due_{};
    std::unique_ptr<NativeSaveSmoke> save_smoke_;
    std::unique_ptr<NativeSystemMainSmoke> system_smoke_;
    std::unique_ptr<NativeSettingsPersistenceSmoke> settings_smoke_;
    bool poetry_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_POETRY",nullptr,0)>0;
    bool temperature_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_TEMPERATURE",nullptr,0)>0;
    bool quick_view_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_QUICK_VIEW",nullptr,0)>0;
    std::unique_ptr<NativeStatusSmoke> status_smoke_;
    std::unique_ptr<NativeStatusStorySmoke> status_story_smoke_;
    std::unique_ptr<NativePoetryStorySmoke> poetry_story_;
    std::unique_ptr<NativeCombatActionSmoke> combat_action_smoke_;
    std::unique_ptr<NativeCombatQuickSmoke> combat_quick_smoke_;
    std::unique_ptr<NativeCombatVictorySmoke> combat_victory_smoke_;
    std::unique_ptr<NativeCombatDefeatSmoke> combat_defeat_smoke_;
    std::unique_ptr<NativeSceneJumpSmoke> scene_jump_smoke_;
    std::unique_ptr<NativePuzzleStorySmoke> puzzle_story_smoke_;
    std::unique_ptr<NativePictureMenuSmoke> picture_menu_smoke_;
    std::unique_ptr<NativeMovieMenuSmoke> movie_menu_smoke_;
    std::unique_ptr<NativeQuizMenuSmoke> quiz_menu_smoke_;
    std::unique_ptr<NativeCastMenuSmoke> cast_menu_smoke_;
    std::unique_ptr<NativeRoleStateSmoke> role_smoke_;
    std::unique_ptr<NativePropertyPopupSmoke> popup_smoke_;
    std::unique_ptr<NativeEquipmentSmoke> equipment_smoke_;
    std::unique_ptr<NativeMagicSmoke> magic_smoke_;
    std::unique_ptr<NativeStuntSmoke> stunt_smoke_;
    std::unique_ptr<NativeMissionSmoke> mission_smoke_;
    std::unique_ptr<NativeSmithSmoke> smith_smoke_;
    std::unique_ptr<NativeTradeSmoke> trade_smoke_;
    std::unique_ptr<NativeInnSmoke> inn_smoke_;
    bool load_mode_{};unsigned load_stage_{},load_due_{},loaded_frames_{};std::uint32_t expected_load_story_{};
    static void Key(HWND window,unsigned key,unsigned scan){QueueSmokeKey(window,key,scan);}
public:
    using Observation=NativeSmokeObservation;
    bool ReadyForLoadedWorkflow()const noexcept{return load_mode_&&load_stage_==7;}
    bool Completed()const noexcept{return done_;}
    bool ReadyForLoadSnapshot()const noexcept{return load_mode_&&load_stage_==6&&loaded_frames_>=29;}
    explicit NativeSmokeDriver(std::filesystem::path output,bool rmlui):output_(std::move(output)),rmlui_(rmlui) {
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_POETRY_STORY",nullptr,0)>0)poetry_story_=std::make_unique<NativePoetryStorySmoke>();
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STATUS",nullptr,0)>0)status_smoke_=std::make_unique<NativeStatusSmoke>();
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STATUS_STORY",nullptr,0)>0){if(status_smoke_)throw std::invalid_argument("source status flow cannot use synthetic SDK fixture");status_story_smoke_=std::make_unique<NativeStatusStorySmoke>();}
        std::filesystem::create_directories(output_);
        if (std::filesystem::exists(output_/"gameplay.json"))
            throw std::runtime_error("use a new native RmlUi smoke output directory");
        about_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_ABOUT",nullptr,0)>0;
        if(about_mode_ && !rmlui_)throw std::invalid_argument("native About smoke requires RmlUi");
        tutorial_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_TUTORIAL",nullptr,0)>0;
        if(tutorial_mode_ && (!rmlui_ || about_mode_))throw std::invalid_argument("native tutorial smoke requires the RmlUi game flow");
        load_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_LOAD",nullptr,0)>0;
        std::array<char,16> settings_mode{};
        const auto settings_length=GetEnvironmentVariableA("PAL4_RMLUI_SMOKE_SETTINGS",settings_mode.data(),DWORD(settings_mode.size()));
        if(settings_length){
            if(settings_length>=settings_mode.size()||!load_mode_||!rmlui_)throw std::invalid_argument("settings persistence requires modern private Load");
            const std::string mode=settings_mode.data();if(mode!="read"&&mode!="write"&&mode!="audio-read"&&mode!="audio-write")throw std::invalid_argument("unknown settings persistence mode");
            settings_smoke_=std::make_unique<NativeSettingsPersistenceSmoke>(mode=="read"||mode=="audio-read",mode.starts_with("audio-"));
        }
        exit_menu_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_EXIT_MENU",nullptr,0)>0;
        if(exit_menu_mode_&&(!rmlui_||load_mode_||about_mode_||tutorial_mode_))throw std::invalid_argument("title Exit requires an independent modern menu workflow");
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_QUIZ",nullptr,0)>0){if(!rmlui_||load_mode_||about_mode_||tutorial_mode_)throw std::invalid_argument("quiz requires independent modern title workflow");quiz_menu_smoke_=std::make_unique<NativeQuizMenuSmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_CAST",nullptr,0)>0){if(!rmlui_||load_mode_||about_mode_||tutorial_mode_)throw std::invalid_argument("Cast requires independent modern title workflow");cast_menu_smoke_=std::make_unique<NativeCastMenuSmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_MOVIES",nullptr,0)>0){if(!rmlui_||load_mode_||about_mode_||tutorial_mode_)throw std::invalid_argument("movies require independent modern title workflow");movie_menu_smoke_=std::make_unique<NativeMovieMenuSmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_PICTURES",nullptr,0)>0){if(!rmlui_||load_mode_||about_mode_||tutorial_mode_)throw std::invalid_argument("pictures require an independent modern title workflow");picture_menu_smoke_=std::make_unique<NativePictureMenuSmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_PUZZLE_STORY",nullptr,0)>0){if(!load_mode_||!rmlui_)throw std::invalid_argument("puzzle story requires modern archive mode");puzzle_story_smoke_=std::make_unique<NativePuzzleStorySmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SCENE_JUMP",nullptr,0)>0){if(!load_mode_||!rmlui_)throw std::invalid_argument("jump requires modern archive mode");scene_jump_smoke_=std::make_unique<NativeSceneJumpSmoke>();}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_ACTION",nullptr,0)>0){if(!load_mode_||!rmlui_)throw std::invalid_argument("combat action requires RmlUi archive mode");if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_QUICK",nullptr,0)>0)combat_quick_smoke_=std::make_unique<NativeCombatQuickSmoke>();else if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_DEFEAT",nullptr,0)>0)combat_defeat_smoke_=std::make_unique<NativeCombatDefeatSmoke>();else if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_COMBAT_VICTORY",nullptr,0)>0)combat_victory_smoke_=std::make_unique<NativeCombatVictorySmoke>();else combat_action_smoke_=std::make_unique<NativeCombatActionSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SAVE",nullptr,0)>0){
            if(!load_mode_)throw std::invalid_argument("save smoke requires private archive Load mode");
            save_smoke_=std::make_unique<NativeSaveSmoke>(output_);
        }
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SYSTEM",nullptr,0)>0){
            if(!load_mode_||save_smoke_)throw std::invalid_argument("system smoke requires its own private archive flow");
            system_smoke_=std::make_unique<NativeSystemMainSmoke>(output_);
        }
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_ROLE",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_)throw std::invalid_argument("Role requires private archive flow");role_smoke_=std::make_unique<NativeRoleStateSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_POPUP",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_||role_smoke_)throw std::invalid_argument("popup requires private archive flow");popup_smoke_=std::make_unique<NativePropertyPopupSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_EQUIPMENT",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_||role_smoke_||popup_smoke_)throw std::invalid_argument("Equipment requires private archive flow");equipment_smoke_=std::make_unique<NativeEquipmentSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_MAGIC",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_||role_smoke_||popup_smoke_||equipment_smoke_)throw std::invalid_argument("Magic requires private archive flow");magic_smoke_=std::make_unique<NativeMagicSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STUNT",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_||role_smoke_||popup_smoke_||equipment_smoke_||magic_smoke_)throw std::invalid_argument("Stunt requires private archive flow");stunt_smoke_=std::make_unique<NativeStuntSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_MISSION",nullptr,0)>0){if(!load_mode_||save_smoke_||system_smoke_||role_smoke_||popup_smoke_||equipment_smoke_||magic_smoke_||stunt_smoke_)throw std::invalid_argument("Mission requires private archive flow");mission_smoke_=std::make_unique<NativeMissionSmoke>(output_);}
        worldmap_script_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_WORLDMAP_SCRIPT",nullptr,0)>0;
        if(worldmap_script_mode_&&!load_mode_)throw std::invalid_argument("WorldMap probe requires private archive flow");
        select_script_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SELECT_SCRIPT",nullptr,0)>0;
        if(select_script_mode_&&!load_mode_)throw std::invalid_argument("Select SDK probe requires private archive flow");
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_INN",nullptr,0)>0){if(!load_mode_)throw std::invalid_argument("Inn requires private archive flow");inn_smoke_=std::make_unique<NativeInnSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_TRADE",nullptr,0)>0){if(!load_mode_)throw std::invalid_argument("Trade requires private archive flow");trade_smoke_=std::make_unique<NativeTradeSmoke>(output_);}
        if(GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SMITH",nullptr,0)>0){if(!load_mode_)throw std::invalid_argument("Smith requires private archive flow");smith_smoke_=std::make_unique<NativeSmithSmoke>(output_);}
        if(load_mode_){
            if(puzzle_story_smoke_&&(scene_jump_smoke_||combat_defeat_smoke_||combat_victory_smoke_||combat_action_smoke_||save_smoke_||system_smoke_||role_smoke_||popup_smoke_||equipment_smoke_||magic_smoke_||stunt_smoke_||mission_smoke_||smith_smoke_||trade_smoke_||inn_smoke_||select_script_mode_||worldmap_script_mode_))throw std::invalid_argument("puzzle story requires its own archive workflow");
            if(!rmlui_||about_mode_||tutorial_mode_)throw std::invalid_argument("native Load smoke requires its own RmlUi flow");
            NativeGameSaveSummaryReader reader;const auto save=reader.ReadSlot(output_.parent_path(),0);
            if(!save)throw std::runtime_error("private Load smoke save0 is missing");expected_load_story_=save->header.game_global;
        }
    }
    void ObserveLoadingPresentation(const std::function<void(const std::filesystem::path&)>& capture){
        if(system_smoke_&&load_stage_==7&&!std::filesystem::exists(output_/"system-actual-loading.rgba"))capture(output_/"system-actual-loading.rgba");
    }
    void ObserveLoad(const Observation& o,const std::function<void(const std::filesystem::path&)>& capture){
        if(status_smoke_&&load_stage_==7){if(status_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(status_story_smoke_&&load_stage_==7){if(status_story_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(temperature_mode_&&load_stage_==7){if(o.temperature_probe_complete){done_=true;PostQuitMessage(0);}return;}
        if(quick_view_mode_&&load_stage_==7){if(o.quick_view_probe_complete){done_=true;PostQuitMessage(0);}return;}
        if(poetry_story_&&load_stage_==7){if(poetry_story_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(poetry_mode_&&load_stage_==7){if(o.poetry_probe_complete){done_=true;PostQuitMessage(0);}return;}
        if(!o.presentation)throw std::runtime_error("native Load smoke presentation missing");const auto& view=*o.presentation;
        if(settings_smoke_&&load_stage_==7){if(settings_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(puzzle_story_smoke_&&load_stage_==7){if(puzzle_story_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(scene_jump_smoke_&&load_stage_==7){if(scene_jump_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(combat_defeat_smoke_&&load_stage_==7){if(combat_defeat_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(combat_victory_smoke_&&load_stage_==7){if(combat_victory_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(combat_quick_smoke_&&load_stage_==7){if(combat_quick_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(combat_action_smoke_&&load_stage_==7){if(combat_action_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(worldmap_script_mode_&&load_stage_==7){if(o.worldmap_probe_complete){done_=true;PostQuitMessage(0);}return;}
        if(select_script_mode_&&load_stage_==7){if(o.select_probe_complete){done_=true;PostQuitMessage(0);}return;}
        if(inn_smoke_&&load_stage_==7){if(inn_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(trade_smoke_&&load_stage_==7){if(trade_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(smith_smoke_&&load_stage_==7){if(smith_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(mission_smoke_&&load_stage_==7){if(mission_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(stunt_smoke_&&load_stage_==7){if(stunt_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(magic_smoke_&&load_stage_==7){if(magic_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(equipment_smoke_&&load_stage_==7){if(equipment_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(popup_smoke_&&load_stage_==7){if(popup_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(role_smoke_&&load_stage_==7){if(role_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(system_smoke_&&load_stage_==7){if(system_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(save_smoke_&&load_stage_==7){if(save_smoke_->Observe(o,frames_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(o.bink)throw std::runtime_error("archive selection incorrectly started NewGame movies");
        if(frames_<load_due_)return;
        const auto list=view.LoadList();
        if(load_stage_==0&&o.menu&&!o.loading){Key(o.window,VK_DOWN,208);Key(o.window,VK_RETURN,28);load_stage_=1;load_due_=frames_+2;}
        else if(load_stage_==1&&view.LoadListVisible()){
            capture(output_/"load-list.rgba");for(unsigned i=0;i<9;++i){Key(o.window,VK_LEFT,203);Key(o.window,VK_UP,200);}load_stage_=2;load_due_=frames_+2;
        }else if(load_stage_==2&&view.LoadListVisible()){
            if(!list||list->Snapshot().page!=0||list->Snapshot().hover!=0)throw std::runtime_error("native Load smoke did not select original slot0");
            Key(o.window,VK_RETURN,28);load_stage_=3;load_due_=frames_+2;
        }else if(load_stage_==3&&view.ActivePromptOrder()){
            Key(o.window,VK_ESCAPE,1);load_stage_=4;load_due_=frames_+2;
        }else if(load_stage_==4&&view.LoadListVisible()&&!view.ActivePromptOrder()){
            if(o.loaded_slot>=0)throw std::runtime_error("cancelled archive prompt queued a restore");
            Key(o.window,VK_RETURN,28);load_stage_=5;load_due_=frames_+2;
        }else if(load_stage_==5&&view.ActivePromptOrder()){
            capture(output_/"load-confirm.rgba");Key(o.window,VK_RETURN,28);load_stage_=6;
        }else if(load_stage_==6&&o.scene&&o.archive_ready&&o.player_scene_ready&&!o.loading){
            if(o.loaded_slot!=0||view.LoadListVisible()||view.ActivePromptOrder()||o.world.empty()||o.area.empty()||!o.loading_frames||o.story!=expected_load_story_)
                throw std::runtime_error("actual archive owners/header or chooser retirement differ");
            if(++loaded_frames_<30)return;capture(output_/"loaded-scene.rgba");
            if(status_story_smoke_||quick_view_mode_||status_smoke_||temperature_mode_||poetry_story_||poetry_mode_||puzzle_story_smoke_||scene_jump_smoke_||combat_defeat_smoke_||combat_victory_smoke_||combat_quick_smoke_||combat_action_smoke_||save_smoke_||settings_smoke_||system_smoke_||role_smoke_||popup_smoke_||equipment_smoke_||magic_smoke_||stunt_smoke_||mission_smoke_||smith_smoke_||trade_smoke_||inn_smoke_||select_script_mode_||worldmap_script_mode_){load_stage_=7;return;}
            std::ofstream receipt(output_/"gameplay.json");
            receipt<<"{\"status\":\"passed\",\"scope\":\"actual native title Load slot0\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\","
                "\"ordinary_keyboard_input\":true,\"cancel_reopen_confirm\":true,\"actual_archive_restore\":true,\"player_scene_and_animation_bound\":true,\"loaded_slot\":0,\"loaded_scene_frames\":"<<loaded_frames_
                <<",\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"expected_header_story\":"<<expected_load_story_<<",\"loading_frames\":"<<o.loading_frames
                <<",\"frames\":"<<frames_<<",\"movie_escape_inputs\":0,\"full_game_teardown\":false,\"all_ui_migrated\":false}";
            receipt.close();if(!receipt)throw std::runtime_error("cannot save archive flow receipt");done_=true;PostQuitMessage(0);
        }
    }
    void ObserveAbout(const Observation& o,const std::function<void(const std::filesystem::path&)>& capture) {
        if(!o.presentation)throw std::runtime_error("native About smoke presentation missing");
        const auto& view=*o.presentation;
        if(frames_<about_due_)return;
        if(about_stage_==0 && o.menu && !o.loading) {
            for(unsigned i=0;i<5;++i)Key(o.window,VK_DOWN,208);
            Key(o.window,VK_RETURN,28);about_stage_=1;about_due_=frames_+2;
        }else if(about_stage_==1 && view.IntroductionVisible()) {
            constexpr unsigned ids[]{1,2,8,9,10,11,3,4,5,6,7,12,13,14,15,16};
            if(about_record_>=16 || view.IntroductionRecordId()!=ids[about_record_] ||
               !view.IntroductionPanelVisible() || view.IntroductionSnapshot().lines.empty())
                throw std::runtime_error("actual native menu About selected wrong original record");
            if(about_record_==0)capture(output_/"about.rgba");
            ++about_record_;about_due_=frames_+2;
            if(about_record_==16) {
                Key(o.window,VK_ESCAPE,1);Key(o.window,VK_ESCAPE,1);about_stage_=2;
            }else if(about_record_==2 || about_record_==6 || about_record_==11) {
                Key(o.window,VK_ESCAPE,1);Key(o.window,VK_RIGHT,205);Key(o.window,VK_RETURN,28);
            }else Key(o.window,VK_RIGHT,205);
        }else if(about_stage_==2 && o.menu && !view.IntroductionVisible()) {
            capture(output_/"about-menu-return.rgba");Key(o.window,VK_RETURN,28);about_stage_=3;about_due_=frames_+2;
        }else if(about_stage_==3 && view.IntroductionVisible()) {
            if(view.IntroductionRecordId()!=1)throw std::runtime_error("actual About reopen retained stale record");
            Key(o.window,VK_ESCAPE,1);Key(o.window,VK_ESCAPE,1);about_stage_=4;about_due_=frames_+2;
        }else if(about_stage_==4 && o.menu && !view.IntroductionVisible()) {
            std::ofstream receipt(output_/"gameplay.json");
            receipt<<"{\"status\":\"passed\",\"scope\":\"actual native menu About\",\"hidden_window\":true,"
                "\"menu_backend\":\"rmlui\",\"about_backend\":\"rmlui\",\"original_records\":"<<about_record_
                <<",\"ordinary_keyboard_input\":true,\"menu_return_and_reopen\":true,\"frames\":"<<frames_
                <<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";
            receipt.close();if(!receipt)throw std::runtime_error("cannot save actual About receipt");
            done_=true;PostQuitMessage(0);
        }
    }
    void Observe(const Observation& o,const std::function<void(const std::filesystem::path&)>& capture) {
        if (done_) return;
        if (!o.window || IsWindowVisible(o.window))
            throw std::runtime_error("native RmlUi smoke must remain hidden");
        if (++frames_>(status_smoke_?10000u:poetry_story_?12000u:movie_menu_smoke_?200000u:combat_defeat_smoke_?20000u:tutorial_mode_?8000u:3600u)) throw std::runtime_error("native RmlUi smoke did not reach its original game boundary");
        if(exit_menu_mode_){
            if(!requested_&&o.menu&&!o.loading){
                // The source Main menu orders NewGame, LoadGame, Exit. Do not
                // post Quit: require the real Exit action to close the loop.
                Key(o.window,VK_DOWN,208);Key(o.window,VK_DOWN,208);Key(o.window,VK_RETURN,28);
                requested_=true;
                std::ofstream report(output_/"menu-exit-request.json");report<<"{\"status\":\"input_requested\",\"down_inputs\":2,\"enter_inputs\":1}";
                if(!report)throw std::runtime_error("title Exit request receipt");
            }
            return;
        }
        if(quiz_menu_smoke_){if(quiz_menu_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(cast_menu_smoke_){if(cast_menu_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(movie_menu_smoke_){if(movie_menu_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(picture_menu_smoke_){if(picture_menu_smoke_->Observe(o,frames_,output_,capture)){done_=true;PostQuitMessage(0);}return;}
        if(about_mode_){ObserveAbout(o,capture);return;}
        if(load_mode_){ObserveLoad(o,capture);return;}
        if (!requested_ && o.menu && !o.loading) {
            Key(o.window,VK_RETURN,28);requested_=true;
        }
        if (requested_ && o.bink && frames_%15==0) {
            Key(o.window,VK_ESCAPE,1);++skips_;
        }
        if (requested_ && o.scene && o.dialogue && !o.loading) ++dialogue_frames_;
        bool ready=dialogue_frames_>=30;
        if(rmlui_ && o.dialogue && o.dialog) {
            const auto view=o.dialog->View();
            if(!first_dialogue_id_)first_dialogue_id_=view.id;
            if(!first_captured_ && ready && view.configured && view.typing && view.typing->finished) {
                // The original speaker delimiter is a full-width colon. Require
                // visible body text too, then save the actual model and raster.
                const auto text=portable::DecodeDialogUtf8(view.display_text);
                const auto delimiter=text.find(U'：');
                if(delimiter==std::u32string::npos || view.shown<=delimiter+1)
                    throw std::runtime_error("native dialogue body was not revealed");
                first_shown_=view.shown;first_characters_=view.characters;
                capture(output_/"first-dialogue.rgba");
                std::ofstream report(output_/"first-dialogue-model.json");o.dialog->WriteReport(report);
                if(!report)throw std::runtime_error("cannot save first dialogue model");
                first_captured_=true;
            }
            if(!tutorial_mode_ && first_captured_ && view.id==first_dialogue_id_ && frames_%12==0) {
                Key(o.window,VK_RETURN,28);++confirm_inputs_;
            }
            ready=first_captured_ && view.id>first_dialogue_id_ && view.shown>0;
        } else if(rmlui_)ready=false;
        if(tutorial_mode_) {
            if(ready && !tutorial_next_captured_) {
                if(o.world!="Q01" || o.area!="N01" || o.story!=10100)throw std::runtime_error("tutorial flow did not start at original first dialogue");
                capture(output_/"next-dialogue.rgba");
                std::ofstream model(output_/"next-dialogue-model.json");o.dialog->WriteReport(model);
                if(!model)throw std::runtime_error("cannot save tutorial flow next dialogue");
                tutorial_next_captured_=true;
            }
            if(o.tutorial && !tutorial_seen_) {
                if(!tutorial_next_captured_ || !o.tutorial_wait || o.tutorial_key!=10u || !o.presentation ||
                   o.presentation->TutorialSnapshot().lines.size()!=17)throw std::runtime_error("actual original tutorial owner/layout differs");
                tutorial_seen_=true;tutorial_shown_frame_=frames_;
                capture(output_/"tutorial.rgba");Key(o.window,VK_RETURN,28);
            }else if(tutorial_seen_ && !o.tutorial && !o.tutorial_wait) {
                if(!tutorial_closed_frame_)tutorial_closed_frame_=frames_;
                if(frames_>=tutorial_closed_frame_+30) {
                    if(o.world!="Q01" || o.story<10201u)throw std::runtime_error("original tutorial continuation did not reach the next story boundary");
                    capture(output_/"after-tutorial.rgba");
                    std::ofstream receipt(output_/"gameplay.json");
                    receipt<<"{\"status\":\"passed\",\"hidden_window\":true,\"menu_input\":true,\"menu_backend\":\"rmlui\","
                        "\"loading_backend\":\"rmlui\",\"dialogue_backend\":\"rmlui\",\"tutorial_backend\":\"rmlui\",\"original_tutorial_key\":10,"
                        "\"tutorial_wait_retired\":true,\"ordinary_tutorial_confirm\":true,\"world\":\""<<o.world<<"\",\"area\":\""<<o.area
                        <<"\",\"story\":"<<o.story<<",\"frames\":"<<frames_<<",\"loading_frames\":"<<o.loading_frames<<",\"fade_draws\":"<<o.fade_draws
                        <<",\"dialogue_frames\":"<<dialogue_frames_<<",\"first_dialogue_shown\":"<<first_shown_<<",\"first_dialogue_characters\":"<<first_characters_
                        <<",\"original_script_next_dialogue\":true,\"confirm_inputs\":"<<confirm_inputs_<<",\"movie_escape_inputs\":"<<skips_
                        <<",\"tutorial_shown_frame\":"<<tutorial_shown_frame_<<",\"tutorial_closed_frame\":"<<tutorial_closed_frame_
                        <<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";
                    receipt.close();if(!receipt)throw std::runtime_error("cannot save original tutorial gameplay receipt");
                    done_=true;PostQuitMessage(0);
                }
            }else if(first_captured_ && o.dialogue && !o.loading && !o.tutorial && frames_%12==0) {
                Key(o.window,VK_RETURN,28);++confirm_inputs_;
            }
            return;
        }
        if (ready) {
            if (o.world!="Q01" || o.area!="N01" || o.story!=10100 || !o.loading_frames || !o.fade_draws)
                throw std::runtime_error("native RmlUi first-dialogue owners or Loading/fade evidence differ");
            if(!rmlui_)capture(output_/"first-dialogue.rgba");
            else {
                capture(output_/"next-dialogue.rgba");
                std::ofstream report(output_/"next-dialogue-model.json");o.dialog->WriteReport(report);
                if(!report)throw std::runtime_error("cannot save next dialogue model");
            }
            std::ofstream receipt(output_/"gameplay.json");
            receipt << "{\"status\":\"passed\",\"hidden_window\":true,\"menu_input\":true,"
                "\"menu_backend\":\""<<(rmlui_?"rmlui":"cegui")<<"\",\"loading_backend\":\""<<(rmlui_?"rmlui":"cegui")<<"\","
                "\"dialogue_backend\":\""<<(rmlui_?"rmlui":"cegui")<<"\","
                "\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story
                <<",\"original_dialogue_visible\":true,\"loading_frames\":"<<o.loading_frames
                <<",\"fade_draws\":"<<o.fade_draws<<",\"dialogue_frames\":"<<dialogue_frames_
                <<",\"frames\":"<<frames_<<",\"movie_escape_inputs\":"<<skips_
                <<",\"first_dialogue_shown\":"<<first_shown_<<",\"first_dialogue_characters\":"<<first_characters_
                <<",\"confirm_inputs\":"<<confirm_inputs_<<",\"original_script_next_dialogue\":"<<(rmlui_?"true":"false")
                <<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";
            receipt.close();if(!receipt)throw std::runtime_error("native RmlUi gameplay receipt could not be saved");
            done_=true;PostQuitMessage(0);
        }
    }
};
}
