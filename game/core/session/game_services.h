#pragma once
#include "core/session/vulkan_sliding_puzzle.h"
#include "core/scripting/script_stack.h"
#include "core/scripting/story_choice.h"
#include "core/scripting/script_ui_countdown.h"
#include "core/combat/scripts.h"
#include "core/scene/world.h"
#include <bit>
#include <memory>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
// Original 0x5D57C0 compares the loaded area name as a case-insensitive C string.
inline bool BgmAreaMatches(std::string_view requested,std::string_view actual) noexcept {
    requested=requested.substr(0,requested.find('\0'));
    actual=actual.substr(0,actual.find('\0'));
    if(requested.size()!=actual.size())return false;
    const auto fold=[](unsigned char c){return c>='A' && c<='Z' ? static_cast<unsigned char>(c+('a'-'A')) : c;};
    for(std::size_t i=0;i<actual.size();++i)
        if(fold(static_cast<unsigned char>(requested[i]))!=fold(static_cast<unsigned char>(actual[i])))return false;
    return true;
}

// 公共脚本服务路由；平台只连接已验证的游戏模块与音画输入接口。
struct VitalProjection;
struct GameServices final:IScriptContextServices {
    std::ostream& trace;
    unsigned calls{},last_service{};
    std::function<void()> prepare_players;
    std::function<void(ScriptToken)> go_to_logo;
    std::function<bool(std::string_view)> bgm_is_in_area;
    std::function<void(bool)> set_monster_pursuit_stopped;
    std::function<void(std::int32_t)> play_cg;
    std::function<void()> stop_cg;
    std::function<void(std::uint32_t,std::int32_t,bool)> add_property,remove_property;
    std::function<void(std::uint32_t,bool)> add_prescription;
    std::function<void(bool)> set_camera_collision;
    std::function<void(std::array<float,3>,bool)> adjust_camera_angles;
    std::function<float(unsigned)> read_camera_parameter;
    std::function<void(ScriptToken)> clear_other_script_contexts;
    std::function<void(std::int32_t)> set_minimap_level;
    std::function<void(bool)> set_pet_visible;
    std::function<void(std::uint32_t,bool)> set_camera_mode;
    std::function<void()> seek_camera_player,flush_camera_tail_yaw;
    std::function<void(bool)> set_camera_distance;
    std::function<void(std::int32_t)> open_weather;
    std::function<void()> close_weather;
    std::function<void(std::int32_t)> set_leader;
    std::function<std::int32_t()> get_leader;
    std::function<void(std::int32_t,bool,bool)> change_party_membership;
    std::function<void(std::int32_t,std::int32_t,std::int32_t)> add_player_favor;
    std::function<void()> reset_player_to_jump_start;
    std::function<void(bool)> set_always_jump;
    std::function<void(bool)> set_auto_seek;
    std::function<void()> lock_player,unlock_player;
    std::function<void(std::int32_t,bool)> player_visible;
    std::function<void(std::int32_t,std::string_view)> player_emotion;
    std::function<void(std::int32_t)> reset_player_emotion;
    std::function<void(std::string_view,std::string_view)> npc_emotion;
    std::function<void(std::string_view)> reset_npc_emotion;
    std::function<void(std::string_view)> injure_lingsha_legs;
    std::function<void()> heal_lingsha_legs;
    std::function<void(std::int32_t,bool)> player_collision;
    std::function<void(bool)> current_player_visible;
    std::function<void(std::uint32_t,std::int32_t)> player_garb;
    std::function<void(std::string_view,bool)> monster_hide,set_monster_visible;
    std::function<bool(std::string_view)> get_monster_visible;
    std::function<ScriptResponse(const ScriptRequest&)> monster_blend;
    std::function<void(std::string_view,bool)> npc_behavior;
    std::function<void(Point3)> set_position;
    std::function<Point3()> get_current_player_position;
    std::function<void(std::int32_t,Point3)> set_player_position;
    std::function<void(std::optional<std::int32_t>,float,float)> random_player_position;
    std::function<void(std::int32_t,Point3,float)> set_player_immediate_transform;
    std::function<void(std::string_view,Point3)> set_npc_position;
    std::function<void(float)> set_angle;
    std::function<void(std::string_view,float)> set_npc_angle;
    std::function<void(std::int32_t,float)> set_player_angle;
    std::function<void(bool)> ready_arena;
    std::function<bool(std::string_view)> get_object_visible;
    std::function<void(std::string_view)> touch_object;
    std::function<ScriptResponse(const ScriptRequest&)> object_action;
    std::function<ScriptResponse(const ScriptRequest&)> object_movement,object_scale,object_blend,player_timed_move;
    std::function<void(std::string_view,Point3)> set_object_position;
    std::function<void(std::string_view)> reset_object;
    std::function<void(std::string_view,bool)> object_visible,npc_visible,event_visible,object_research;
    std::function<void(std::string_view,std::string_view,float,float,float)> npc_create;
    std::function<void(std::string_view)> npc_delete;
    std::function<void(bool,bool)> grant_magic;
    std::function<void(bool,bool,bool,bool)> grant_smith;
    std::function<bool()> check_magic_mastered;
    std::function<void(std::int32_t,bool)> grant_system_ui;
    std::function<void(bool)> set_arena_skill_enabled;
    std::function<void(bool)> set_party_shadows;
    std::function<std::int32_t(std::int32_t,std::int32_t)> script_random_integer;
    std::function<void(std::int32_t)> open_system_ui;
    std::function<ScriptResponse(const ScriptRequest&)> player_action,player_turn,player_walk,player_blend,npc_action,npc_walk,npc_turn,npc_blend,npc_fly;
    std::function<void(float,std::string_view)> start_time_script;
    std::function<void()> terminate_time_script;
    std::function<void()> hide_skill_object,show_signpost;
    std::function<void(std::int32_t)> enable_status;
    std::function<bool(std::int32_t,std::int32_t)> has_pack_property;
    std::function<std::int32_t(std::int32_t)> count_pack_property;
    std::function<void(std::uint32_t,bool)> acquire_equipment;
    std::function<bool(std::uint32_t)> check_equipment_in_inventory;
    std::function<void(std::uint32_t,bool)> remove_inventory_equipment;
    std::function<void(std::int32_t,std::uint32_t)> add_equipment;
    std::function<void(std::int32_t,std::int32_t)> set_player_level;
    std::function<void(std::int32_t,std::uint32_t,bool)> add_player_stunt;
    std::function<void(std::int32_t,std::int32_t,bool)> set_skill_forbidden;
    std::function<void(bool)> restore_party_vital;
    std::function<void()> fill_party_rage;
    std::function<void()> take_party_rest;
    std::function<void(std::int32_t,std::int32_t,std::int32_t)> set_player_attributes;
    std::function<std::int32_t()> get_money;
    std::function<void(std::int32_t,bool)> add_money;
    std::function<void(std::int32_t,bool)> pay_money;
    std::function<void(std::string_view,float,float)> show_script_hint;
    std::function<void(std::string_view,std::int32_t,Point3)> effect_at;
    std::function<void(std::string_view,std::int32_t,std::int32_t)> effect_on_player;
    std::function<void(std::string_view,std::int32_t)> effect_on_current_player;
    std::function<void(std::string_view,std::int32_t,std::string_view)> effect_on_npc;
    std::function<void(std::string_view,std::string_view,std::int32_t,bool)> attach_player_gob;
    std::function<void(std::int32_t)> detach_player_gob;
    std::function<void(std::string_view,std::string_view,std::string_view,bool)> attach_npc_gob;
    std::function<void(std::string_view)> detach_npc_gob;
    std::function<void(std::int32_t,std::string_view,bool)> attach_player_effect;
    std::function<void(std::int32_t)> detach_player_effects;
    std::function<void(std::string_view,std::string_view,bool)> attach_npc_effect;
    std::function<void(std::string_view)> detach_npc_effects;
    IScriptUiCountdown* ui_countdown{};
    std::function<std::int32_t()> saved_ui_countdown;
    std::function<ScriptResponse(const ScriptRequest&)> prepare_camera,run_camera,run_camera_circle,wait_camera;
    std::function<ScriptResponse(const ScriptRequest&)> combat_script,poetry;
    StoryChoice* story_choice{};
    VulkanSlidingPuzzle* sliding_puzzle{};
    std::function<ScriptResponse(const ScriptRequest&)> jigsaw;
    bool last_puzzle_jigsaw{};
    std::function<ScriptResponse(const ScriptRequest&)> world_map,trade,quest_dialog;
    explicit GameServices(std::ostream& output):trace(output) {}
    void OnCall(const ScriptRequest& request) override {
        ++calls;last_service=static_cast<unsigned>(request.call.system_id);
        trace<<"game "<<EncodeScriptCall(request.call)<<std::flush;
    }
    ScriptResponse Invoke(const ScriptRequest& request) override {
        if(request.call.system_id==301 || (request.call.system_id==131 && last_puzzle_jigsaw)){
            if(!jigsaw)throw std::logic_error("Jigsaw puzzle owner is not bound");
            auto response=jigsaw(request);
            if(request.call.system_id==301)last_puzzle_jigsaw=true;
            return response;
        }
        if(request.call.system_id==300 || request.call.system_id==131){
            if(!sliding_puzzle)throw std::logic_error("sliding puzzle owner is not bound");
            auto response=sliding_puzzle->Invoke(request);
            if(request.call.system_id==300)last_puzzle_jigsaw=false;
            return response;
        }
        if(request.call.system_id==261 || request.call.system_id==262){if(!player_blend || request.call.arguments.size()!=3)throw std::runtime_error("invalid player blend binding");return player_blend(request);}
        if(request.call.system_id==205){if(!get_money || !request.call.arguments.empty())throw std::runtime_error("invalid money query binding");return {get_money(),false};}
        if(request.call.system_id==178){if(!add_money || request.call.arguments.size()!=2)throw std::runtime_error("invalid add money binding");add_money(std::get<std::int32_t>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==179){if(!pay_money || request.call.arguments.size()!=2)throw std::runtime_error("invalid pay money binding");pay_money(std::get<std::int32_t>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==106){const auto& a=request.call.arguments;if(!set_player_attributes || a.size()!=3)throw std::runtime_error("invalid player attribute binding");
            set_player_attributes(std::get<std::int32_t>(a[0]),std::get<std::int32_t>(a[1]),std::get<std::int32_t>(a[2]));return {};}
        if(request.call.system_id==107){
            if(!get_leader || !request.call.arguments.empty())throw std::runtime_error("invalid player leader binding");
            return {get_leader(),false};
        }
        if(request.call.system_id==86){if(!open_weather || request.call.arguments.size()!=1)throw std::runtime_error("invalid weather binding");open_weather(std::get<std::int32_t>(request.call.arguments[0]));return {};}
        if(request.call.system_id==87){if(!close_weather || !request.call.arguments.empty())throw std::runtime_error("invalid weather binding");close_weather();return {};}
        if(request.call.system_id==196){
            if(!set_arena_skill_enabled || request.call.arguments.size()!=1)
                throw std::runtime_error("invalid arena skill permission binding");
            set_arena_skill_enabled(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==214){
            if(!set_party_shadows || request.call.arguments.size()!=1)throw std::runtime_error("invalid party shadow binding");
            set_party_shadows(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==89){
            if(!script_random_integer || request.call.arguments.size()!=2)throw std::runtime_error("invalid game random interval binding");
            return {script_random_integer(std::get<std::int32_t>(request.call.arguments[0]),
                                          std::get<std::int32_t>(request.call.arguments[1])),false};
        }
        if(request.call.system_id==199){
            if(!take_party_rest || !request.call.arguments.empty())
                throw std::runtime_error("invalid party rest binding");
            take_party_rest();return {};
        }
        if(request.call.system_id==144){
            const auto& arguments=request.call.arguments;
            if(!show_script_hint || arguments.size()!=3)
                throw std::runtime_error("invalid script hint binding");
            show_script_hint(std::get<std::string>(arguments[0]),std::get<float>(arguments[1]),std::get<float>(arguments[2]));
            return {};
        }
        if(request.call.system_id>=191 && request.call.system_id<=193){
            if(!get_current_player_position || !request.call.arguments.empty())
                throw std::runtime_error("invalid current player position binding");
            const auto position=get_current_player_position();
            return {position[request.call.system_id-191],false};
        }
        if(request.call.system_id==132){
            if(!set_always_jump || request.call.arguments.size()!=1)throw std::runtime_error("AlwaysJump owner is not bound");
            set_always_jump(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==209){
            if(!reset_player_to_jump_start || !request.call.arguments.empty())throw std::runtime_error("jump reset owner is not bound");
            reset_player_to_jump_start();return {};
        }
        if(request.call.system_id==219){
            const auto& arguments=request.call.arguments;
            if(!add_player_favor || arguments.size()!=3)throw std::runtime_error("player favor owner is not bound");
            add_player_favor(std::get<std::int32_t>(arguments[0]),std::get<std::int32_t>(arguments[1]),
                             std::get<std::int32_t>(arguments[2]));
            return {};
        }
        if(request.call.system_id==207 || request.call.system_id==208){
            if(!quest_dialog)throw std::logic_error("QuestDialog owner is not bound");
            return quest_dialog(request);
        }
        if(request.call.system_id==156){
            if(!has_pack_property || request.call.arguments.size()!=2)
                throw std::runtime_error("pack property query owner is not bound");
            return {has_pack_property(std::get<std::int32_t>(request.call.arguments[0]),
                std::get<std::int32_t>(request.call.arguments[1])),false};
        }
        if(request.call.system_id==190){
            if(!count_pack_property || request.call.arguments.size()!=1)
                throw std::runtime_error("invalid inventory property count binding");
            return {count_pack_property(std::get<std::int32_t>(request.call.arguments[0]))};
        }
        if(request.call.system_id==299){
            if(!trade)throw std::logic_error("Trade owner is not bound");
            return trade(request);
        }
        if(request.call.system_id==130 || request.call.system_id==310){
            if(!world_map)throw std::logic_error("WorldMap owner is not bound");
            return world_map(request);
        }
        if(StoryChoice::Handles(request.call.system_id)){
            if(!story_choice)throw std::logic_error("SelectDialog owner is not bound");
            return story_choice->Invoke(request);
        }
        if(request.call.system_id==150 || request.call.system_id==153){
            const auto id=request.call.system_id;
            if(!player_garb || request.call.arguments.size()!=(id==150?0u:1u))
                throw std::runtime_error("invalid player costume binding");
            player_garb(id,id==150?0:std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==113){
            if(request.call.arguments.size()!=1 || !current_player_visible)throw std::runtime_error("invalid current player visibility binding");
            current_player_visible(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==136){
            if(!play_cg||request.call.arguments.size()!=1)throw std::runtime_error("Scene CG play owner is not bound");
            play_cg(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==137){
            if(!stop_cg||!request.call.arguments.empty())throw std::runtime_error("Scene CG stop owner is not bound");
            stop_cg();return {};
        }
        if(request.call.system_id==314){
            if(!poetry)throw std::runtime_error("poetry UI owner is not bound");
            return poetry(request);
        }
        if(request.call.system_id==138){
            const auto& args=request.call.arguments;
            if(!effect_at||args.size()!=5)throw std::runtime_error("coordinate script effect creation is not bound");
            effect_at(std::get<std::string>(args[0]),std::get<std::int32_t>(args[1]),
                {std::get<float>(args[2]),std::get<float>(args[3]),std::get<float>(args[4])});return {};
        }
        if(request.call.system_id==139){
            if(!effect_on_player||request.call.arguments.size()!=3)throw std::runtime_error("player script effect creation is not bound");
            effect_on_player(std::get<std::string>(request.call.arguments[0]),std::get<std::int32_t>(request.call.arguments[1]),std::get<std::int32_t>(request.call.arguments[2]));return {};
        }
        if(request.call.system_id==140){
            if(!effect_on_current_player||request.call.arguments.size()!=2)throw std::runtime_error("current player script effect creation is not bound");
            effect_on_current_player(std::get<std::string>(request.call.arguments[0]),std::get<std::int32_t>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==141){
            if(!effect_on_npc||request.call.arguments.size()!=3)throw std::runtime_error("NPC script effect creation is not bound");
            effect_on_npc(std::get<std::string>(request.call.arguments[0]),std::get<std::int32_t>(request.call.arguments[1]),std::get<std::string>(request.call.arguments[2]));return {};
        }
        if(request.call.system_id==164){
            if(!attach_player_gob || request.call.arguments.size()!=4)throw std::runtime_error("invalid player GOB attachment binding");
            attach_player_gob(std::get<std::string>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]),std::get<std::int32_t>(request.call.arguments[2]),std::get<bool>(request.call.arguments[3]));return {};
        }
        if(request.call.system_id==166){
            if(!detach_player_gob || request.call.arguments.size()!=1)throw std::runtime_error("invalid player GOB detachment binding");
            detach_player_gob(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==174){
            const auto& args=request.call.arguments;
            if(!attach_npc_gob || args.size()!=4)throw std::runtime_error("invalid NPC GOB attachment binding");
            attach_npc_gob(std::get<std::string>(args[0]),std::get<std::string>(args[1]),std::get<std::string>(args[2]),std::get<bool>(args[3]));return {};
        }
        if(request.call.system_id==175){
            if(!detach_npc_gob || request.call.arguments.size()!=1)throw std::runtime_error("invalid NPC GOB detachment binding");
            detach_npc_gob(std::get<std::string>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==168){if(!attach_player_effect || request.call.arguments.size()!=3)throw std::runtime_error("invalid player effect attachment binding");attach_player_effect(std::get<std::int32_t>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]),std::get<bool>(request.call.arguments[2]));return {};}
        if(request.call.system_id==170){if(!detach_player_effects || request.call.arguments.size()!=1)throw std::runtime_error("invalid player effect detachment binding");detach_player_effects(std::get<std::int32_t>(request.call.arguments[0]));return {};}
        if(request.call.system_id==172){
            if(!attach_npc_effect || request.call.arguments.size()!=3)throw std::runtime_error("invalid NPC effect attachment binding");
            attach_npc_effect(std::get<std::string>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]),std::get<bool>(request.call.arguments[2]));
            return {};
        }
        if(request.call.system_id==173){
            if(!detach_npc_effects || request.call.arguments.size()!=1)throw std::runtime_error("invalid NPC effect detachment binding");
            detach_npc_effects(std::get<std::string>(request.call.arguments[0]));
            return {};
        }
        if(ChapterCombatScripts::Handles(request.call.system_id)){
            if(!combat_script)throw std::runtime_error("Combat script owner is not bound");
            return combat_script(request);
        }
        if(request.call.system_id==231){
            if(request.call.arguments.size()!=1 || !enable_status)throw std::runtime_error("invalid status mode binding");
            enable_status(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==203){
            if(!ui_countdown || request.call.arguments.size()!=2)throw std::runtime_error("invalid portrait countdown start");
            ui_countdown->Start(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(request.call.arguments[0])),
                                std::get<std::string>(request.call.arguments[1]));
            return {};
        }
        if(request.call.system_id>=232 && request.call.system_id<=234){
            if(!ui_countdown || !request.call.arguments.empty())throw std::runtime_error("invalid portrait countdown control");
            if(request.call.system_id==232)ui_countdown->Clear();
            else if(request.call.system_id==233)(void)ui_countdown->Pause();
            else ui_countdown->Resume();
            return {};
        }
        if(request.call.system_id==236){
            if(!saved_ui_countdown || !request.call.arguments.empty())throw std::runtime_error("portrait countdown save data unavailable");
            return {saved_ui_countdown()};
        }
        if(request.call.system_id==98 || request.call.system_id==99){
            if(request.call.arguments.size()!=3)throw std::runtime_error("invalid inventory change arguments");
            const auto& callback=request.call.system_id==98?add_property:remove_property;
            if(!callback)throw std::runtime_error("inventory change is not bound");
            callback(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(request.call.arguments[0])),std::get<std::int32_t>(request.call.arguments[1]),std::get<bool>(request.call.arguments[2]));return {};
        }
        if(request.call.system_id==211){
            const auto& args=request.call.arguments;
            if(!check_equipment_in_inventory || args.size()!=1)throw std::runtime_error("invalid equipment inventory query binding");
            return {check_equipment_in_inventory(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(args[0])))};
        }
        if(request.call.system_id==212){
            const auto& args=request.call.arguments;
            if(!remove_inventory_equipment || args.size()!=2)throw std::runtime_error("invalid equipment inventory removal binding");
            remove_inventory_equipment(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(args[0])),std::get<bool>(args[1]));
            return {};
        }
        if(request.call.system_id==213){
            const auto& args=request.call.arguments;
            if(!add_prescription || args.size()!=2)throw std::runtime_error("invalid prescription acquisition binding");
            add_prescription(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(args[0])),std::get<bool>(args[1]));
            return {};
        }
        if(request.call.system_id==112){
            const auto& args=request.call.arguments;
            if(!acquire_equipment || args.size()!=2)throw std::runtime_error("invalid equipment acquisition binding");
            acquire_equipment(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(args[0])),std::get<bool>(args[1]));
            return {};
        }
        if(request.call.system_id==80){if(!set_monster_pursuit_stopped || !request.call.arguments.empty())throw std::runtime_error("invalid monster pursuit stop binding");set_monster_pursuit_stopped(true);return {};}
        if(request.call.system_id==58){
            const auto& args=request.call.arguments;
            if(!adjust_camera_angles || args.size()!=4)throw std::runtime_error("invalid script camera angle binding");
            adjust_camera_angles({std::get<float>(args[0]),std::get<float>(args[1]),std::get<float>(args[2])},std::get<bool>(args[3]));
            return {};
        }
        if(request.call.system_id>=61 && request.call.system_id<=64){
            if(!read_camera_parameter || !request.call.arguments.empty())throw std::runtime_error("invalid script camera query binding");
            return {read_camera_parameter(static_cast<unsigned>(request.call.system_id)),false};
        }
        if(request.call.system_id==177){
            if(!clear_other_script_contexts || !request.call.arguments.empty())throw std::runtime_error("invalid script context cleanup binding");
            clear_other_script_contexts(request.token);
            return {};
        }
        if(request.call.system_id==81){if(!set_camera_mode || request.call.arguments.size()!=2)throw std::runtime_error("invalid camera mode binding");set_camera_mode(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(request.call.arguments[0])),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==91){if(!flush_camera_tail_yaw || !request.call.arguments.empty())throw std::runtime_error("invalid camera tail yaw binding");flush_camera_tail_yaw();return {};}
        if(request.call.system_id==216){if(!start_time_script || request.call.arguments.size()!=2)throw std::runtime_error("invalid time script binding");start_time_script(std::get<float>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]));return {};}
        if(request.call.system_id==217){if(!terminate_time_script || !request.call.arguments.empty())throw std::runtime_error("invalid time script termination binding");terminate_time_script();return {};}
        if(request.call.system_id==180){if(!hide_skill_object || !request.call.arguments.empty())throw std::runtime_error("invalid arena skill cleanup binding");hide_skill_object();return {};}
        if(request.call.system_id==181){if(!show_signpost || !request.call.arguments.empty())throw std::runtime_error("invalid arena signpost restore binding");show_signpost();return {};}
        if(request.call.system_id==102){
            if(!touch_object || request.call.arguments.size()!=1)throw std::runtime_error("invalid GOB touch binding");
            touch_object(std::get<std::string>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==104){if(!seek_camera_player || !request.call.arguments.empty())throw std::runtime_error("invalid camera seek binding");seek_camera_player();return {};}
        if(request.call.system_id==298){
            if(!object_action || request.call.arguments.size()!=4)
                throw std::runtime_error("invalid GOB animation binding");
            return object_action(request);
        }
        if(request.call.system_id==315){
            if(!npc_fly || request.call.arguments.size()!=5)throw std::runtime_error("invalid NPC flight binding");
            return npc_fly(request);
        }
        if(request.call.system_id==313){if(!player_timed_move || request.call.arguments.size()!=5)throw std::runtime_error("invalid player timed move binding");return player_timed_move(request);}
        if(request.call.system_id==308){
            if(!object_movement || request.call.arguments.size()!=6)
                throw std::runtime_error("invalid timed GOB movement binding");
            return object_movement(request);
        }
        if(request.call.system_id==176){
            if(!set_object_position || request.call.arguments.size()!=4)
                throw std::runtime_error("invalid GOB position binding");
            const auto& args=request.call.arguments;
            set_object_position(std::get<std::string>(args[0]),
                {std::get<float>(args[1]),std::get<float>(args[2]),std::get<float>(args[3])});
            return {};
        }
        if(request.call.system_id==311){
            if(!object_scale || request.call.arguments.size()!=4)
                throw std::runtime_error("invalid timed GOB scale binding");
            return object_scale(request);
        }
        if(request.call.system_id==302 || request.call.system_id==303){
            if(!object_blend || request.call.arguments.size()!=3)
                throw std::runtime_error("invalid GOB blend binding");
            return object_blend(request);
        }
        if(request.call.system_id==269 || request.call.system_id==270 || request.call.system_id==271 || request.call.system_id==285){
            if(!npc_walk || request.call.arguments.size()!=(request.call.system_id==285?1u:5u))
                throw std::runtime_error("invalid NPC movement binding");
            return npc_walk(request);
        }
        if(request.call.system_id==272 || request.call.system_id==273 || request.call.system_id==119){if(!npc_action || request.call.arguments.size()!=(request.call.system_id==272?4u:request.call.system_id==273?2u:1u))throw std::runtime_error("invalid NPC action binding");return npc_action(request);}
        if(request.call.system_id==279 || request.call.system_id==280){
            if(!npc_blend || request.call.arguments.size()!=3)throw std::runtime_error("invalid NPC blend binding");
            return npc_blend(request);
        }
        if(request.call.system_id==257 || request.call.system_id==258 || request.call.system_id==259 || request.call.system_id==260 || request.call.system_id==267){if(!player_walk || request.call.arguments.size()!=(request.call.system_id==267?1u:request.call.system_id==259?4u:5u))throw std::runtime_error("invalid player walk binding");return player_walk(request);}
        if(request.call.system_id==125){
            if(!bgm_is_in_area || request.call.arguments.size()!=1)throw std::runtime_error("BGM area owner is not bound");
            return {bgm_is_in_area(std::get<std::string>(request.call.arguments[0])),false};
        }
        if(request.call.system_id==120){if(!set_camera_distance || request.call.arguments.size()!=1)throw std::runtime_error("invalid distance optimization binding");set_camera_distance(std::get<bool>(request.call.arguments[0]));return {};}
        if(request.call.system_id==76){if(!npc_visible || request.call.arguments.size()!=2)throw std::runtime_error("invalid NPC visibility binding");npc_visible(std::get<std::string>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==77){const auto& a=request.call.arguments;if(!npc_create||a.size()!=5)throw std::runtime_error("invalid NPC creation binding");npc_create(std::get<std::string>(a[0]),std::get<std::string>(a[1]),std::get<float>(a[2]),std::get<float>(a[3]),std::get<float>(a[4]));return {};}
        if(request.call.system_id==78){const auto& a=request.call.arguments;if(!npc_delete||a.size()!=1)throw std::runtime_error("invalid NPC deletion binding");npc_delete(std::get<std::string>(a[0]));return {};}

        if(request.call.system_id==121){if(!monster_hide||request.call.arguments.size()!=2)throw std::runtime_error("invalid monster hide binding");monster_hide(std::get<std::string>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==304 || request.call.system_id==305){if(!monster_blend||request.call.arguments.size()!=3)throw std::runtime_error("invalid monster blend binding");return monster_blend(request);}
        if(request.call.system_id==122){if(!object_research || request.call.arguments.size()!=2)throw std::runtime_error("invalid GOB research binding");object_research(std::get<std::string>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==149){if(!event_visible || request.call.arguments.size()!=2)throw std::runtime_error("invalid EVF visibility binding");event_visible(std::get<std::string>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==204){
            const auto& args=request.call.arguments;
            if(!set_skill_forbidden || args.size()!=3)throw std::runtime_error("invalid player forbidden skill binding");
            set_skill_forbidden(std::get<std::int32_t>(args[0]),std::get<std::int32_t>(args[1]),std::get<bool>(args[2]));
            return {};
        }
        if(request.call.system_id==145){
            const auto& args=request.call.arguments;
            if(!add_player_stunt || args.size()!=3)throw std::runtime_error("invalid player Stunt acquisition binding");
            add_player_stunt(std::get<std::int32_t>(args[0]),
                std::bit_cast<std::uint32_t>(std::get<std::int32_t>(args[1])),std::get<bool>(args[2]));
            return {};
        }
        if(request.call.system_id==146){
            const auto& args=request.call.arguments;
            if(!set_monster_visible || args.size()!=2)throw std::runtime_error("invalid monster visibility binding");
            set_monster_visible(std::get<std::string>(args[0]),std::get<bool>(args[1]));
            return {};
        }
        if(request.call.system_id==155){
            const auto& args=request.call.arguments;
            if(!get_monster_visible || args.size()!=1)throw std::runtime_error("invalid monster visibility query binding");
            return {get_monster_visible(std::get<std::string>(args[0])),false};
        }
        if(request.call.system_id==154){if(!get_object_visible || request.call.arguments.size()!=1)throw std::runtime_error("invalid object visibility query binding");return {get_object_visible(std::get<std::string>(request.call.arguments[0])),false};}
        if(request.call.system_id==210){if(!reset_object || request.call.arguments.size()!=1)throw std::runtime_error("invalid GOB reset binding");reset_object(std::get<std::string>(request.call.arguments[0]));return {};}
        if(request.call.system_id==97){if(!object_visible || request.call.arguments.size()!=2)throw std::runtime_error("invalid object visibility binding");object_visible(std::get<std::string>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};}
        if(request.call.system_id==84 || request.call.system_id==85){
            if(!npc_behavior || request.call.arguments.size()!=1)throw std::runtime_error("NPC behavior owner is not bound");
            npc_behavior(std::get<std::string>(request.call.arguments[0]),request.call.system_id==84);return {};
        }
        if(request.call.system_id==264 || request.call.system_id==282 || request.call.system_id==312){
            if(!player_turn || request.call.arguments.size()!=(request.call.system_id==282?1u:2u))
                throw std::runtime_error("invalid player facing binding");
            return player_turn(request);
        }
        if(request.call.system_id==254 || request.call.system_id==255 || request.call.system_id==256){if(!player_turn || request.call.arguments.size()!=3)throw std::runtime_error("invalid player turn binding");return player_turn(request);}
        if(request.call.system_id==182){
            if(!player_emotion || request.call.arguments.size()!=2)throw std::runtime_error("invalid player emotion binding");
            player_emotion(std::get<std::int32_t>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==183){
            if(!reset_player_emotion || request.call.arguments.size()!=1)throw std::runtime_error("invalid player emotion reset binding");
            reset_player_emotion(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==186){
            if(!injure_lingsha_legs || request.call.arguments.size()!=1)throw std::runtime_error("invalid Lingsha leg injury binding");
            injure_lingsha_legs(std::get<std::string>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==187){
            if(!heal_lingsha_legs || !request.call.arguments.empty())throw std::runtime_error("invalid Lingsha leg healing binding");
            heal_lingsha_legs();return {};
        }
        if(request.call.system_id==188){
            if(!npc_emotion || request.call.arguments.size()!=2)throw std::runtime_error("invalid NPC emotion binding");
            npc_emotion(std::get<std::string>(request.call.arguments[0]),std::get<std::string>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==189){
            if(!reset_npc_emotion || request.call.arguments.size()!=1)throw std::runtime_error("invalid NPC emotion reset binding");
            reset_npc_emotion(std::get<std::string>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==72 || request.call.system_id==73){
            if(!player_collision || request.call.arguments.size()!=1)throw std::runtime_error("invalid player collision binding");
            player_collision(std::get<std::int32_t>(request.call.arguments[0]),request.call.system_id==72);return {};
        }
        if(request.call.system_id==276){if(!npc_turn || request.call.arguments.size()!=3)throw std::runtime_error("invalid NPC turn binding");return npc_turn(request);}
        if(request.call.system_id==277){if(!npc_turn || request.call.arguments.size()!=3)throw std::runtime_error("invalid NPC facing binding");return npc_turn(request);}
        if(request.call.system_id==278){if(!npc_turn || request.call.arguments.size()!=3)throw std::runtime_error("invalid NPC-to-player facing binding");return npc_turn(request);}
        if(request.call.system_id==281){if(!npc_turn || request.call.arguments.size()!=2)throw std::runtime_error("invalid NPC current-player facing binding");return npc_turn(request);}
        if(request.call.system_id==287){if(!prepare_camera || request.call.arguments.size()!=1)throw std::runtime_error("invalid camera prepare binding");return prepare_camera(request);}
        if(request.call.system_id==288){if(!run_camera || request.call.arguments.size()!=2)throw std::runtime_error("invalid camera sequence binding");return run_camera(request);}
        if(request.call.system_id==289){if(!run_camera_circle || request.call.arguments.size()!=1)throw std::runtime_error("invalid camera circle binding");return run_camera_circle(request);}
        if(request.call.system_id==290){if(!wait_camera || !request.call.arguments.empty())throw std::runtime_error("invalid camera wait binding");return wait_camera(request);}
        if(request.call.system_id==108) {
            if(request.call.arguments.size()!=2 || !set_player_level)throw std::runtime_error("invalid player level binding");
            set_player_level(std::get<std::int32_t>(request.call.arguments[0]),std::get<std::int32_t>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==114 || request.call.system_id==115) {
            if(!request.call.arguments.empty() || !restore_party_vital)throw std::runtime_error("invalid party recovery binding");
            restore_party_vital(request.call.system_id==114);return {};
        }
        if(request.call.system_id==235) {
            if(!request.call.arguments.empty() || !fill_party_rage)throw std::runtime_error("invalid party rage refill binding");
            fill_party_rage();return {};
        }
        if(request.call.system_id==109) {
            if(request.call.arguments.size()!=2 || !add_equipment)throw std::runtime_error("invalid player equipment binding");
            add_equipment(std::get<std::int32_t>(request.call.arguments[0]),std::bit_cast<std::uint32_t>(std::get<std::int32_t>(request.call.arguments[1])));return {};
        }
        if(request.call.system_id==117) {
            if(!request.call.arguments.empty() || !go_to_logo)
                throw std::invalid_argument("invalid return-to-title binding");
            go_to_logo(request.token);
            return {};
        }
        if(request.call.system_id==245 || request.call.system_id==118 || request.call.system_id==246 ||
           request.call.system_id==247 || request.call.system_id==248) {
            const auto id=request.call.system_id;
            const auto count=id==245?4u:id==247?3u:id==248?0u:1u;
            if(request.call.arguments.size()!=count || !player_action)throw std::runtime_error("invalid player action binding");
            return player_action(request);
        }
        if(request.call.system_id==159) {
            if(request.call.arguments.size()!=4 || !grant_smith)throw std::runtime_error("invalid smith permission binding");
            grant_smith(std::get<bool>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]),
                        std::get<bool>(request.call.arguments[2]),std::get<bool>(request.call.arguments[3]));return {};
        }
        if(request.call.system_id==160) {
            if(request.call.arguments.size()!=2 || !grant_magic)throw std::runtime_error("invalid magic permission binding");
            grant_magic(std::get<bool>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==161) {
            if(!request.call.arguments.empty() || !check_magic_mastered)throw std::runtime_error("invalid party magic query binding");
            return {check_magic_mastered(),false};
        }
        if(request.call.system_id==158) {
            if(request.call.arguments.size()!=1)throw std::runtime_error("invalid system UI open arguments");
            const auto index=std::get<std::int32_t>(request.call.arguments[0]);
            if(static_cast<std::uint32_t>(index)>6u)return {};
            if(!open_system_ui)throw std::runtime_error("system UI open owner is not bound");
            open_system_ui(index);return {};
        }
        if(request.call.system_id==157) {
            if(request.call.arguments.size()!=2 || !grant_system_ui)throw std::runtime_error("invalid system UI permission binding");
            grant_system_ui(std::get<std::int32_t>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==66 || request.call.system_id==67) {
            if(!request.call.arguments.empty() || !ready_arena)throw std::runtime_error("invalid arena ready binding");
            ready_arena(request.call.system_id==67);return {};
        }
        if(request.call.system_id==253) {
            if(request.call.arguments.size()!=1 || !set_angle)throw std::runtime_error("invalid current player rotation binding");
            set_angle(std::get<float>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==252){
            if(request.call.arguments.size()!=2||!set_player_angle)throw std::runtime_error("invalid indexed player rotation binding");
            set_player_angle(std::get<std::int32_t>(request.call.arguments[0]),std::get<float>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==286) {
            if(request.call.arguments.size()!=2 || !set_npc_angle)throw std::runtime_error("invalid NPC rotation binding");
            set_npc_angle(std::get<std::string>(request.call.arguments[0]),std::get<float>(request.call.arguments[1]));
            return {};
        }
        if(request.call.system_id==147 || request.call.system_id==148){
            const bool indexed=request.call.system_id==147;
            const auto& args=request.call.arguments;
            if(args.size()!=(indexed?3u:2u) || !random_player_position)
                throw std::runtime_error("invalid random player position binding");
            std::optional<std::int32_t> index;
            if(indexed)index=std::get<std::int32_t>(args[0]);
            random_player_position(index,std::get<float>(args[indexed?1u:0u]),std::get<float>(args[indexed?2u:1u]));
            return {};
        }
        if(request.call.system_id==250) {
            if(request.call.arguments.size()!=3 || !set_position)throw std::runtime_error("invalid player position binding");
            set_position({std::get<float>(request.call.arguments[0]),std::get<float>(request.call.arguments[1]),std::get<float>(request.call.arguments[2])});return {};
        }
        if(request.call.system_id==249) {
            if(request.call.arguments.size()!=4 || !set_player_position)throw std::runtime_error("invalid indexed player position binding");
            set_player_position(std::get<std::int32_t>(request.call.arguments[0]),{std::get<float>(request.call.arguments[1]),std::get<float>(request.call.arguments[2]),std::get<float>(request.call.arguments[3])});return {};
        }
        if(request.call.system_id==201) {
            const auto& args=request.call.arguments;
            if(args.size()!=5 || !set_player_immediate_transform)
                throw std::runtime_error("invalid immediate player transform binding");
            set_player_immediate_transform(std::get<std::int32_t>(args[0]),
                {std::get<float>(args[1]),std::get<float>(args[2]),std::get<float>(args[3])},std::get<float>(args[4]));
            return {};
        }
        if(request.call.system_id==274) {
            if(request.call.arguments.size()!=4 || !set_npc_position)throw std::runtime_error("invalid NPC position binding");
            set_npc_position(std::get<std::string>(request.call.arguments[0]),{std::get<float>(request.call.arguments[1]),std::get<float>(request.call.arguments[2]),std::get<float>(request.call.arguments[3])});return {};
        }
        if(request.call.system_id==75) {
            if(!request.call.arguments.empty() || !unlock_player)throw std::runtime_error("invalid player unlock binding");
            unlock_player();return {};
        }
        if(request.call.system_id==71){
            if(request.call.arguments.size()!=2||!player_visible)throw std::runtime_error("invalid player scene visibility binding");
            player_visible(std::get<std::int32_t>(request.call.arguments[0]),std::get<bool>(request.call.arguments[1]));return {};
        }
        if(request.call.system_id==74) {
            if(!request.call.arguments.empty() || !lock_player)throw std::runtime_error("invalid player lock binding");
            lock_player();return {};
        }
        if(request.call.system_id==70) {
            if(request.call.arguments.size()!=1 || !set_leader)throw std::runtime_error("invalid leader binding");
            set_leader(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==100 || request.call.system_id==101) {
            if(request.call.arguments.size()!=2 || !change_party_membership)throw std::runtime_error("invalid party membership binding");
            change_party_membership(std::get<std::int32_t>(request.call.arguments[0]),
                                    request.call.system_id==100,std::get<bool>(request.call.arguments[1]));
            return {};
        }
        if(request.call.system_id==105) {
            if(request.call.arguments.size()!=1 || !set_auto_seek)throw std::runtime_error("invalid camera follow binding");
            set_auto_seek(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==221) {
            if(request.call.arguments.size()!=1 || !set_minimap_level)throw std::runtime_error("invalid minimap layer binding");
            set_minimap_level(std::get<std::int32_t>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==222) {
            if(request.call.arguments.size()!=1 || !set_pet_visible)
                throw std::runtime_error("invalid pet visibility binding");
            set_pet_visible(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==103) {
            if(request.call.arguments.size()!=1 || !set_camera_collision)throw std::runtime_error("invalid camera collision binding");
            set_camera_collision(std::get<bool>(request.call.arguments[0]));return {};
        }
        if(request.call.system_id==57) {
            if(!request.call.arguments.empty() || !prepare_players)throw std::runtime_error("invalid NewGame player binding");
            prepare_players();
            return {};
        }
        throw std::runtime_error("unbound game service "+std::to_string(request.call.system_id));
    }
    // Session lifetime, not a roster or RW field. StopGame retires this owner.
    std::shared_ptr<VitalProjection> vital_projection;
};
}
