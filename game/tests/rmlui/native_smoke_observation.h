#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <array>
#include <vector>
#include <stdexcept>
#include "ui/game/native_ui_presentation.h"
#include "core/base/system_overlay_view.h"
#include "ui/game/role_state_view.h"
#include "ui/game/popup_menu_view.h"
namespace pal4::rmlui::test {
struct ObservedSceneSkill {unsigned identity{},action{},actor{},effect_id{},effect_system{};float duration{},elapsed{};};
struct ObservedSceneTeamPlayer {unsigned address{},action{};int priority{};std::array<unsigned,3> position{};};
struct ObservedMagicRow {unsigned key{},row{},threshold{};int value{},cost{};bool enabled{};};
struct ObservedStuntRow {
    unsigned key{},row{},kind{},effect{},target_type{};
    int rage_cost{},counter_cost{};bool usable{};
    std::array<unsigned,5> item_ids{};std::array<int,5> item_counts{};
};
struct ObservedSmithEquipment {
    unsigned definition{},type{},potential{},lingyun{},enchantment{};
    std::array<unsigned,36> attributes{};std::array<std::string,4> texts{};
    bool worn{};bool operator==(const ObservedSmithEquipment&)const=default;
};
struct ObservedSmithRecipe {unsigned key{},row{},product{};bool usable{},element{},limit{};
    std::map<unsigned,unsigned> materials;std::array<unsigned,82> words{};
    std::array<std::string,5> texts{};std::vector<unsigned> eligible_targets;
};
struct ObservedMinimapHover {std::array<float,2> point{};std::string object,text;unsigned map_info{},game_string{};};
struct ObservedCombatPlayerAction {
    enum class Domain {other,defend,flee,attack,magic,property,stunt};
    unsigned actor{},task{};Domain domain{};
    int mp{},hp{},max_hp{},sp{},level{},experience{};unsigned magic_casts{},stunt_casts{},slot{};
};
struct ObservedCombatProperty {unsigned id{},skill{},function{},target_type{},category{};bool restores_hp{};};
struct ObservedCombatStunt {unsigned id{},skill{},function{},target_type{},sp_cost{},money_cost{};bool item_cost{};};
struct NativeSmokeObservation {
    struct QuizQuestion {unsigned id{},answer{},category{};std::array<std::string,4> texts;};
    std::vector<QuizQuestion> quiz_questions;
    std::filesystem::path quiz_settings_path;
    std::array<unsigned,3> quiz_flags{};
    unsigned quiz_saves{},quiz_sounds{},quiz_results{},quiz_tutorials{};
    bool quiz_result_visible{};
    std::string quiz_result_text;
    std::map<unsigned,std::string> quiz_result_sources;
    std::map<unsigned,std::string> cast_source_texts;
    unsigned cast_activity_count{};
    bool title_movie_active{},title_movie_ready{},title_movie_paused{};
    unsigned title_movie_frame{},title_movie_count{},title_movie_unlock{};
    std::string title_movie_name;
    std::map<unsigned,std::string> title_movie_records;
    std::array<float,3> puzzle_story_position{};
    struct PuzzleTile {unsigned property{};std::array<int,2> origin{},extent{};bool operator==(const PuzzleTile&)const=default;};
    std::vector<PuzzleTile> puzzle_story_tiles;
    std::vector<unsigned> puzzle_story_frozen;
    std::array<float,2> puzzle_story_cell{};
    std::array<std::array<float,3>,2> puzzle_story_machines{};
    unsigned puzzle_story_context{},puzzle_story_result{},puzzle_story_counter{};
    int puzzle_story_mechanism{};
    std::array<int,48> puzzle_story_globals{};
    std::string puzzle_story_function;
    bool puzzle_story_positioned{},puzzle_story_wait{},puzzle_story_event_suspended{},puzzle_story_event_finished{},puzzle_story_unlocked{},puzzle_story_hud{},puzzle_story_wall{},puzzle_story_selected{},puzzle_story_legacy_absent{};
    unsigned jump_actor{},jump_display{},jump_always{},jump_preview{},jump_flight{},jump_busy{},jump_done{};
    bool jump_progress_visible{},jump_dummy{};float jump_progress{};std::array<float,3> jump_position{};
    unsigned combat_player_roster_size{},combat_monster_roster_size{},game_over_draws{},game_over_texture{};
    bool game_over_entered{},game_over_caption_pending{};std::array<std::uint64_t,3> game_over_energy{};
    std::uint64_t game_over_caption_draws{},game_over_image_draws{};
    bool combat_entry_waiting{};
    unsigned combat_state{},combat_defend_tasks{},combat_flee_tasks{},combat_scene_returns{},combat_action_actor{},combat_target_actor{};
    unsigned combat_mode{},combat_setting{},combat_player_models{},combat_monster_models{};
    bool combat_world_loaded{};
    std::shared_ptr<portable::ControlPageView> combat_quick_view;
    std::vector<ObservedCombatPlayerAction> combat_player_actions;
    std::map<unsigned,int> combat_monster_hp;bool combat_action_legacy_hidden{},combat_main_legacy_hidden{};
    bool combat_role_visible{},combat_role_legacy_hidden{};std::map<unsigned,std::array<int,3>> combat_role_stats;std::optional<std::array<float,2>> combat_hover_point;
    std::string combat_hover_text;
    bool combat_selectors_legacy_hidden{true};
    std::map<unsigned,unsigned> combat_inventory;
    std::vector<unsigned> combat_learned_magic,combat_learned_stunts;
    std::map<unsigned,int> combat_magic_costs;
    std::vector<ObservedCombatProperty> combat_properties;
    std::vector<ObservedCombatStunt> combat_stunts;
    unsigned combat_pickup_failures{},combat_picked_money{};int combat_money{};
    std::map<unsigned,unsigned> combat_picked_properties;
    bool combat_hints_legacy_absent{},combat_overlay_view_selected{};
    bool combat_ending_visible{},combat_ending_legacy_hidden{},combat_ending_input{};
    unsigned combat_ending_score{},combat_ending_step{},combat_ending_result{},combat_ending_tasks{},combat_reward_money{},combat_rewards_processed{};
    std::map<unsigned,unsigned> combat_reward_items;
    std::map<std::string,std::string> combat_ending_texts;
    std::map<unsigned,std::array<int,2>> combat_persistent_progress;
    bool help_visible{},help_content{},help_modal{};unsigned help_frame{},help_topic{},help_record{},help_topics{},help_contents{},help_saves{},help_seeds{},help_documents{};
    std::array<unsigned,8> help_seen{};std::vector<unsigned> help_actor_words;
    bool hud_pressed{},hud_legacy_hidden{},hud_ready{},hud_legacy_layouts_absent{};unsigned hud_mode{};
    std::vector<unsigned> hud_pointer_trace;
    bool minimap_legacy_hidden{},minimap_enabled{};unsigned minimap_flag{},hud_signposts{},minimap_hint_clocks{};
    std::optional<std::array<unsigned,4>> minimap_draw_region;
    bool minimap_hover_positioned{};
    std::vector<ObservedMinimapHover> minimap_hover_targets;
    std::optional<std::array<float,2>> minimap_blank;
    bool worldmap_probe_complete{},worldmap_active{},worldmap_legacy_absent{},worldmap_timed_scripts{};
    unsigned worldmap_live_documents{},worldmap_timer_count{};std::vector<unsigned> worldmap_actor_words;
    bool select_probe_complete{},select_modal_active{},select_legacy_absent{};
    unsigned select_modal_frame{},select_live_documents{};
    std::vector<unsigned> select_actor_words;
    bool inn_entry_prepared{},inn_npc_prepared{},inn_visible{},inn_legacy_absent{},inn_wait{},inn_event_suspended{},inn_event_finished{},inn_player_unlocked{},inn_hud_visible{};
    unsigned inn_mode{};int inn_result{};
    std::array<float,3> inn_actor_position{};
    struct TradeProperty {unsigned id{},count{};int unit_proceeds{};bool operator==(const TradeProperty&)const=default;};
    std::map<unsigned,TradeProperty> trade_items;
    bool trade_active{},trade_selector_visible{},trade_selector_legacy_absent{},trade_legacy_absent{},trade_geometry{};
    unsigned trade_state{};
    bool trade_npc_prepared{},trade_event_suspended{},trade_event_finished{},trade_script_wait{},trade_npc_restored{},trade_player_unlocked{},trade_hud_visible{};
    bool trade_task_active{},trade_quest_visible{},trade_quest_modern{};
    std::uint64_t trade_tasks_started{},trade_tasks_finished{};
    int trade_task_global{};unsigned trade_quest_result{};
    std::array<std::array<float,4>,2> trade_quest_buttons{};
    bool smith_visible{},smith_legacy_absent{},smith_geometry{},smith_values_valid{},smith_details_valid{};
    unsigned smith_navigation{},smith_mode{},smith_activity{},smith_preview{},smith_effect{};
    bool smith_selection{},smith_system{};std::string smith_error;
    std::vector<ObservedSmithRecipe> smith_recipes;
    std::map<unsigned,unsigned> smith_items,smith_equipment;
    std::map<unsigned,ObservedSmithEquipment> smith_equipment_values;

    bool mission_visible{},mission_mode{},mission_legacy_hidden{},mission_legacy_absent{},mission_geometry{},mission_rows_valid{},mission_details_valid{};
    unsigned mission_activity_offset{},mission_navigation{};int mission_chapter_limit{};
    std::vector<int> mission_story_words;
    std::string mission_geometry_error;
    std::vector<ObservedStuntRow> stunt_rows;
    std::map<unsigned,unsigned> stunt_inventory;
    bool magic_visible{},magic_legacy_hidden{},magic_legacy_absent{},magic_geometry{},magic_values_valid{};
    unsigned magic_character{},magic_category{},magic_navigation{};std::vector<ObservedMagicRow> magic_rows;
    std::array<std::map<unsigned,int>,4> magic_collections;
    std::array<std::vector<unsigned>,4> magic_party_stunts;
    std::array<std::array<int,3>,4> magic_stats{};
    std::vector<unsigned> magic_stunts;
    std::string magic_geometry_error;
    bool equipment_visible{},equipment_legacy_hidden{},equipment_legacy_absent{},equipment_geometry{},equipment_rows_valid{},equipment_details{};
    std::string equipment_geometry_error;
    unsigned equipment_character{},equipment_category{},equipment_navigation{},equipment_slot_navigation{};
    std::array<std::array<unsigned,6>,4> equipment_slots{};
    std::array<std::array<unsigned,84>,4> equipment_stats{};
    std::map<unsigned,unsigned> equipment_inventory,equipment_row_slots;
    bool role_observed{},role_legacy_visible{},role_legacy_absent{},role_actual_stats{};
    unsigned role_active{},role_scene_policy{};
    std::array<unsigned,4> role_players{},role_selections{};
    std::map<std::string,std::array<float,4>> role_original_rectangles;
    unsigned selector_navigation_index{};bool selector_legacy_layout_absent{};
    bool selector_visible{},selector_legacy_hidden{},selector_geometry{},selector_actual_stats{};
    unsigned selector_cards{};std::array<unsigned,4> selector_roles{};
    std::array<std::array<int,3>,4> selector_player_stats{};
    std::array<std::array<int,2>,4> selector_player_maximum{};
    std::function<void()> retire_property_page;
    unsigned property_navigation_index{};bool property_legacy_layout_absent{};
    bool property_legacy_hidden{},property_source_geometry{},property_actual_rows{},property_actual_details{};
    bool property_visible{},popup_legacy_visible{},popup_legacy_layout_absent{};unsigned property_category{},property_rows{},property_hover_sequence{},property_hover_id{},property_hover_count{};
    std::map<unsigned,unsigned> property_inventory_counts;
    std::array<float,4> property_category0{};std::vector<std::array<float,4>> popup_original_buttons;
    bool scene_skill_visible{},scene_skill_enabled{};
    unsigned scene_team_selected{},scene_team_actor{};
    std::vector<ObservedSceneTeamPlayer> scene_team;
    unsigned scene_skill_action{},scene_skill_snares{};
    int scene_skill_resource{};
    std::string scene_skill_warning;
    std::vector<ObservedSceneSkill> scene_skills;
    std::array<unsigned,2> scene_skill_icons{};
    HWND window{};
    bool menu{}, loading{}, bink{}, scene{}, dialogue{};
    std::string world,area;
    std::uint32_t story{};
    std::uint64_t loading_frames{},fade_draws{};
    const portable::DialogServices* dialog{};
    const INativeUiPresentation* presentation{};
    bool tutorial{},tutorial_wait{};
    unsigned tutorial_key{};
    int loaded_slot{-1};bool archive_ready{},player_scene_ready{};
    unsigned game_state{},successful_saves{},system_archive_loads{};
    unsigned rejected_saves{};
    std::function<void()> prepare_status_story;
    std::function<std::array<float,3>()> prepare_status_story_crossing;
    bool status_story_unlocked{};
    std::uint64_t status_story_queued{};
    std::string status_story_function,status_story_last_function;unsigned status_story_expected_mode{};
    unsigned status_story_fade_retirements{},status_story_pending_fades{};
    bool poetry_probe_complete{};
    bool temperature_probe_complete{};
    bool quick_view_probe_complete{};
    unsigned status_mode{};std::array<bool,2> status_visible{};std::array<float,2> status_progress{};
    bool status_periodic{},status_movement{},hud_visible{};float status_pointer_x{};int status_hp{};
    std::array<float,3> status_player_position{};std::function<void(unsigned)> status_invoke;
    std::array<float,3> poetry_story_position{},poetry_story_goal{};
    bool poetry_story_unlocked{},poetry_story_visible{},poetry_story_paused{};
    unsigned poetry_story_index{},poetry_story_letter{},poetry_story_context{},poetry_story_movie_frames{};
    std::string poetry_story_function;
    std::function<void()> prepare_poetry_story_crossing;
    bool thumbnail_written{};
    int selected_save_slot{-1};
    bool system_legacy_root_visible{},system_legacy_layout_absent{};
    std::array<unsigned,4> system_option_words{};
    std::array<float,3> system_audio_levels{};
    float system_music_volume{},system_sample_volume{},system_master_volume{};
    std::vector<std::array<float,2>> system_music_stream_volumes;
    std::array<std::array<float,4>,10> system_original_options{};
    std::array<std::array<float,4>,2> system_original_sliders{};
    std::array<float,4> system_list_box{};
    std::array<std::array<float,4>,10> system_original_pages{};
    bool system_geometry_valid{};
    std::array<std::array<float,4>,4> system_original_buttons{};
    portable::SystemOverlaySnapshot system_overlay;
    std::array<bool,4> system_overlay_legacy_visible{};
    std::array<std::array<float,4>,9> system_original_overlay_buttons{},system_overlay_buttons{};
    bool system_toolbar_legacy_absent{},system_decorations_legacy_absent{},system_overlay_geometry{};
    std::int32_t inventory_money{};
    unsigned system_toolbar_navigation{},system_help_requests{},system_help_id{};
};
inline void QueueSmokeKey(HWND window,unsigned key,unsigned scan) {
    if(!PostMessageW(window,WM_KEYDOWN,key,1u|(scan<<16)) ||
       !PostMessageW(window,WM_KEYUP,key,0xc0000001u|(scan<<16)))
        throw std::runtime_error("native smoke could not queue ordinary input");
}
}
