#pragma once
#include "../../app/sdl/launch_options.h"
#include "../../app/combat/factory.h"
#include <SDL.h>
#ifdef PAL4_CHAPTER_MODS
#include "core/mods/battle_port.h"
#include <cstdlib>
#endif
#include <algorithm>
#include <array>
#include <cstdint>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace pal4::sdl_game {
// Values must come from the live request's applied configuration and the
// real EndSequence observation; a frame's initialized result is insufficient.
struct TestScriptedCombatEvidence {
    std::uint32_t monster_id{},turn_count{},configured_result{};
};
struct TestTutorialObservation {std::uint64_t generation{},id{};};
// Bounded diagnostic player: only SDL key events are emitted. All decisions
// use observations from the live UI/Combat owners, never game-state writes.
class TestCombatInputs {
    std::ostream& log_;SDL_Window* window_;std::uint32_t frame_{},last_injection_{};
    std::string last_state_,last_observation_,origin_world_;bool sent_{},saw_combat_{},saw_request_{},done_{},success_{};
    std::optional<TestTutorialObservation> last_tutorial_;
    bool victory_ending_{},ending_key_pending_{},ending_key_handled_{};
    bool scripted_request_{},scripted_end_{};TestCombatPolicy policy_;
    std::uint32_t interval_,ending_hold_frames_{},ending_start_frame_{};
    bool normal_choice_{},pointer_action_{},external_actions_{},continuous_route_{};
    unsigned first_command_{};
    std::uint32_t requested_actor_{},requested_stunt_{},requested_min_turn_{},combat_start_frame_{};
    bool requested_stunt_confirmed_{},requested_target_confirmed_{};
    unsigned requested_casts_{1},confirmed_casts_{},last_cast_turn_{},last_cast_actor_{};
    std::uint32_t repeat_start_frame_{};
    bool repeat_flee_{},first_command_sent_{},selector_confirm_pending_{},flee_ended_{};
    bool empty_stunt_confirmed_{},empty_stunt_cancel_pending_{};
    std::uint32_t healing_item_{};
    bool auto_item_blocked_{},closing_item_{};
    std::array<unsigned,2> m01_water_attempts_{};
public:
    TestCombatInputs(std::ostream& log,SDL_Window* window,TestCombatPolicy policy=TestCombatPolicy::random_victory,std::uint32_t interval=15,bool normalChoice=false,bool pointerAction=false,unsigned firstCommand=0,bool repeatFlee=false,std::uint32_t requestedActor=0,std::uint32_t requestedStunt=0,std::uint32_t requestedMinTurn=0,std::uint32_t endingHoldFrames=0,unsigned requestedCasts=1)
        :log_(log),window_(window),policy_(policy),interval_(interval),ending_hold_frames_(endingHoldFrames),normal_choice_(normalChoice),pointer_action_(pointerAction),first_command_(firstCommand),requested_actor_(requestedActor),requested_stunt_(requestedStunt),requested_min_turn_(requestedMinTurn),repeat_flee_(repeatFlee){
        if((requestedActor==0)!=(requestedStunt==0) || (requestedActor && (firstCommand!=4 || pointerAction || policy!=TestCombatPolicy::random_victory)))throw std::invalid_argument("Combat requested stunt parameters");
        if(!requestedCasts || requestedCasts>8 || (requestedCasts>1 && !requestedActor))
            throw std::invalid_argument("Combat requested stunt count");
        requested_casts_=requestedCasts;
        if(interval<1 || interval>60)throw std::invalid_argument("Combat diagnostic input interval outside 1..60");
    }
    bool Done()const noexcept{return done_;}
    bool Success()const noexcept{return success_;}
    bool SawCombat()const noexcept{return saw_combat_;}
    // Leave command and target input to the route driver; still observe the
    // battle and handle tutorial, mode selection, and results normally.
    void SetExternalActions(bool enabled) noexcept { external_actions_=enabled; }
    // A long route can walk or talk for much longer than a single encounter.
    // Keep the standalone probe deadline, but start a route's budget in combat.
    void SetContinuousRoute(bool enabled) noexcept { continuous_route_=enabled; }
    void ObserveEndSequence(std::uint32_t result){
        if(scripted_request_ && result==2u)scripted_end_=true;
        // An externally driven continuous route can intentionally skip an
        // encounter. Still require the real return to the field in Tick().
        if(result==2u && ((first_command_sent_ && first_command_==6u) ||
                         (continuous_route_ && external_actions_)))flee_ended_=true;
        log_<<"{\"event\":\"end_sequence\",\"result\":"<<result<<"}\n";log_.flush();
    }
    void ObserveKey(bool handled){
        if(ending_key_pending_){ending_key_pending_=false;ending_key_handled_=handled;
            log_<<"{\"event\":\"ending_enter_processed\",\"handled\":"<<(handled?"true":"false")<<"}\n";log_.flush();}
    }
    void Incomplete(){if(!done_){done_=true;log_<<"{\"observation\":\"incomplete\",\"frame\":"<<frame_<<"}\n";log_.flush();}}
    bool Tick(int state,const std::string& world,bool request_assigned,bool failed,bool choice,const CombatInputObservation& combat,
              std::optional<TestScriptedCombatEvidence> scripted=std::nullopt,
              std::optional<TestTutorialObservation> tutorial=std::nullopt, unsigned dragonGrassStock=0,
              unsigned herbStock=0, bool healNormalBattle=false, std::uint32_t normalHealingItem=3000u){
        if(done_)return false;
        ++frame_;
#ifdef PAL4_CHAPTER_MODS
        // Drive only visible replacement controls through the actual SDL
        // queue. Never synthesize a combat result or touch the simulation.
        if(state==3 && mods::battlePort && mods::battlePort->visible() && frame_%interval_==0){
            const auto* mode=std::getenv("PAL4_TEST_BATTLE_INPUT");
            if(mode && (std::string_view(mode)=="confirm" || std::string_view(mode)=="cancel")){
                const bool cancel=std::string_view(mode)=="cancel";
                for(const auto& b:mods::battlePort->labels())if(b.button && b.input==
                    (cancel?mods::BattleInput::Cancel:mods::BattleInput::Confirm)){
                    SDL_Event e{};e.type=SDL_KEYDOWN;e.key.windowID=SDL_GetWindowID(window_);
                    e.key.keysym.sym=cancel?SDLK_ESCAPE:SDLK_RETURN;e.key.state=SDL_PRESSED;
                    e.key.keysym.scancode=cancel?SDL_SCANCODE_ESCAPE:SDL_SCANCODE_RETURN;
                    if(SDL_PushEvent(&e)!=1)throw std::runtime_error("battle command keydown");
                    e.type=SDL_KEYUP;e.key.state=SDL_RELEASED;
                    if(SDL_PushEvent(&e)!=1)throw std::runtime_error("battle command keyup");
                    break;
                }
            }
        }
#endif
        // The departure driver starts observing when a live battle is assigned.
        // Its Chapter arena still supplies the field world during Combat.
        if(!saw_combat_ && !world.empty() && (state==1 || (state==3 && origin_world_.empty())))
            origin_world_=world;
        if(state==3){if(!saw_combat_)combat_start_frame_=frame_;saw_combat_=true;}
        if(request_assigned)saw_request_=true;
        if(state==3 && combat.result_step && *combat.result_step==1u && combat.system_result==1u)victory_ending_=true;
        if(policy_!=TestCombatPolicy::random_victory && scripted){
            const auto expected_id=policy_==TestCombatPolicy::m01_first_scripted?2579u:2602u;
            const auto expected_turn=policy_==TestCombatPolicy::m01_first_scripted?4u:7u;
            const bool matches=scripted->monster_id==expected_id && scripted->turn_count==expected_turn && scripted->configured_result==2u;
            if(matches && state==3 && request_assigned)scripted_request_=true;
        }
        // Follow-up tools choose real commands in continuous trace runs; a
        // long original combat should not terminate the entire game session.
        const auto combat_budget=continuous_route_ && external_actions_?300000u:60000u;
        std::string current="waiting";
        if(failed)current="runtime_failure";
        else if(saw_combat_ && state==7)current="game_over";
        else if(saw_combat_ && saw_request_ && !request_assigned && state==1 && !origin_world_.empty() && world==origin_world_)
            current=(policy_==TestCombatPolicy::random_victory?(victory_ending_ && ending_key_handled_) || flee_ended_:scripted_request_ && scripted_end_)
                ?"scene_return":"scene_return_incomplete";
        else if((continuous_route_ ? combat_start_frame_ && frame_-combat_start_frame_>combat_budget : frame_>combat_budget) ||
                (requested_actor_ && combat_start_frame_ && frame_-std::max(combat_start_frame_,repeat_start_frame_)>3600u && !requested_target_confirmed_))current="timeout";
        else if(state==3 && tutorial)current="tutorial";
        else if(state==3 && choice)current="choice";
        else if(state==3 && combat.result_step && *combat.result_step==1u)current="ending";
        else if(state==3 && combat.target_active)current=combat.target_valid?"target":"target_wait";
        else if(state==3 && combat.system_phase==4u && combat.control_started && combat.control_actor)current="action";
        if(current=="ending" && !ending_start_frame_ && ending_hold_frames_){
            ending_start_frame_=frame_;
            log_<<"{\"event\":\"ending_hold_started\",\"frame\":"<<frame_<<",\"hold_frames\":"<<ending_hold_frames_<<"}\n";log_.flush();
        }
        const bool ending_hold=current=="ending" && ending_start_frame_ && frame_-ending_start_frame_<ending_hold_frames_;
        const bool tutorial_changed=tutorial && (!last_tutorial_ || tutorial->generation!=last_tutorial_->generation || tutorial->id!=last_tutorial_->id);
        const bool changed=current!=last_state_ || tutorial_changed;
        last_tutorial_=tutorial;
        if(changed){last_state_=current;sent_=false;}
        std::ostringstream signature;
        signature<<current<<':'<<state<<':'<<world<<':'<<request_assigned<<':'<<combat.available<<':'
            <<combat.control_started<<':'<<combat.control_actor<<':'<<combat.target_active<<':'<<combat.target<<':'
            <<combat.target_valid<<':'<<combat.system_phase<<':'<<combat.system_result<<':';
        if(combat.result_step)signature<<*combat.result_step;else signature<<'-';
        if(tutorial)signature<<":tutorial:"<<tutorial->generation<<':'<<tutorial->id;
        if(scripted)signature<<':'<<scripted->monster_id<<':'<<scripted->turn_count<<':'<<scripted->configured_result;
        signature<<":selector:"<<combat.selector.visible<<':'<<combat.selector.item<<':'<<combat.selector.selected;
        for(const auto& row:combat.selector.rows){
            signature<<':'<<row.id<<':'<<row.disabled;
            if(row.display_cost)signature<<'='<<*row.display_cost;
        }
        for(const auto& actor:combat.actors){
            signature<<":actor:"<<actor.actor<<':'<<actor.record_id<<':'<<actor.player<<':'<<actor.facet_state<<':'<<actor.turn_count
                <<':'<<actor.hp<<':'<<actor.mp<<':'<<actor.rage<<':'<<actor.health_state<<':'<<actor.animation;
            for(const auto value:actor.stats)signature<<':'<<value;
            for(const auto value:actor.attack_bonus)signature<<':'<<value;
            for(const auto value:actor.equipment)signature<<':'<<value;
            for(const auto value:actor.equipment_definitions)signature<<':'<<value;
        }
        for(const auto& task:combat.tasks)signature<<":task:"<<task.task<<':'<<task.actor<<':'<<task.ready<<':'<<task.enabled;
        const bool observation_changed=signature.str()!=last_observation_;
        if(observation_changed)last_observation_=signature.str();
        bool injected=false,command_injected=false;
        const bool m01_second=policy_==TestCombatPolicy::m01_second_scripted && scripted_request_;
        const CombatActorObservation* m01_add=nullptr;
        if(m01_second)for(const auto& actor:combat.actors)
            if(!actor.player && actor.record_id==2580u && actor.hp>0 && (!m01_add || actor.hp<m01_add->hp))m01_add=&actor;
        const bool auto_field=healNormalBattle && !m01_second && !external_actions_ && !pointer_action_
            && !first_command_ && !requested_actor_ && normalHealingItem==3000u && !dragonGrassStock
            && policy_==TestCombatPolicy::random_victory;
        if(changed && current=="action" && !combat.selector.visible && !closing_item_)
            auto_item_blocked_=false;
        if(closing_item_){
            if(current!="action")throw std::runtime_error("Closing item selector changed control");
            if(!combat.selector.visible){
                closing_item_=false;sent_=false;
                log_<<"{\"event\":\"normal_item_cancelled\"}\n";
            }else if(frame_-last_injection_>std::max(60u,interval_*8u))
                throw std::runtime_error("Item selector did not close");
        }
        const CombatActorObservation* healing_target=nullptr;
        if(healing_item_ && current=="target"){
            for(const auto& actor:combat.actors){
                if(!actor.player || actor.hp<=0 || actor.stats[0]<=0 ||
                   std::find(combat.valid_targets.begin(),combat.valid_targets.end(),actor.actor)==combat.valid_targets.end())continue;
                if(!healing_target || std::int64_t(actor.hp)*healing_target->stats[0] < std::int64_t(healing_target->hp)*actor.stats[0])healing_target=&actor;
            }
            if(!healing_target)throw std::runtime_error("Combat healing target has no eligible living player");
        }
        const bool m01_cycle_target=current=="target" &&
            (healing_item_ ? healing_target && combat.target!=healing_target->actor : m01_add && combat.target!=m01_add->actor);
        const bool waiting_healing_selector=current=="action" && selector_confirm_pending_ && healing_item_ && !combat.selector.visible;
        if(waiting_healing_selector && last_injection_ && frame_-last_injection_>std::max(60u,interval_*8u)){
            if(!auto_field)throw std::runtime_error("Combat healing item selector did not open");
            log_<<"{\"event\":\"normal_item_unopened\",\"actor\":"<<combat.control_actor
                <<",\"frame\":"<<frame_<<"}\n";log_.flush();
            auto_item_blocked_=true;healing_item_=0;selector_confirm_pending_=false;sent_=false;
        }
        if(auto_item_blocked_ && combat.selector.visible && !closing_item_)
            throw std::runtime_error("Unexpected late item selector");
        const bool waiting_visible_stunt=current=="action" && selector_confirm_pending_ && first_command_==4u && !combat.selector.visible;
        if(waiting_visible_stunt && last_injection_ && frame_-last_injection_>std::max(60u,interval_*8u))
            throw std::runtime_error("Combat stunt selector did not remain open for observation");
        if(empty_stunt_cancel_pending_ && !combat.selector.visible){
            if(current!="action")throw std::runtime_error("Closing empty stunt selector consumed the turn");
            empty_stunt_cancel_pending_=false;sent_=false;
            log_<<"{\"event\":\"empty_stunt_closed\"}\n";
        }
        if(empty_stunt_cancel_pending_ && frame_-last_injection_>std::max(60u,interval_*8u))
            throw std::runtime_error("Combat stunt selector did not close on Escape");
        // All-target abilities can enqueue a task immediately instead of
        // opening target selection. Only acknowledge on this actor's turn,
        // never borrow a target confirmation from a later ordinary attack.
        if(requested_stunt_confirmed_ && !requested_target_confirmed_ && current=="waiting" &&
           std::any_of(combat.tasks.begin(),combat.tasks.end(),[&](const auto& t){
               return t.enabled && t.actor==last_cast_actor_;
           }) && std::any_of(combat.actors.begin(),combat.actors.end(),[&](const auto& a){
               return a.player && a.actor==last_cast_actor_ && a.record_id==requested_actor_ && a.turn_count==last_cast_turn_;
           })){
            requested_target_confirmed_=true;
            ++confirmed_casts_;
            log_<<"{\"event\":\"requested_stunt_auto_target\",\"actor\":"<<requested_actor_
                <<",\"stunt\":"<<requested_stunt_<<",\"turn\":"<<last_cast_turn_<<"}\n";
        }
        const bool drives_action = !external_actions_ && current=="action" && !pointer_action_;
        const bool drives_target = !external_actions_ && current=="target";
        if((!sent_ || (current=="action" && selector_confirm_pending_)) &&
           (current=="tutorial" || current=="choice" || drives_action || drives_target || current=="ending") &&
           !closing_item_ && !waiting_healing_selector && !waiting_visible_stunt && !empty_stunt_cancel_pending_ && !ending_hold &&
           (!last_injection_ || frame_-last_injection_>=interval_)){
            SDL_Event event{};event.type=SDL_KEYDOWN;event.key.windowID=SDL_GetWindowID(window_);
            if(current=="choice" && normal_choice_){
                event.key.state=SDL_PRESSED;event.key.keysym.sym=SDLK_RIGHT;event.key.keysym.scancode=SDL_SCANCODE_RIGHT;
                if(SDL_PushEvent(&event)!=1)throw std::runtime_error("Combat diagnostic normal choice keydown failed");
                event.type=SDL_KEYUP;event.key.state=SDL_RELEASED;
                if(SDL_PushEvent(&event)!=1)throw std::runtime_error("Combat diagnostic normal choice keyup failed");
                event.type=SDL_KEYDOWN;
                log_<<"{\"event\":\"normal_choice_right_then_enter\"}\n";log_.flush();
            }
            event.key.state=SDL_PRESSED;event.key.keysym.sym=SDLK_RETURN;event.key.keysym.scancode=SDL_SCANCODE_RETURN;
            if(requested_actor_ && current=="target" && requested_stunt_confirmed_ && !requested_target_confirmed_){
                if(!std::any_of(combat.actors.begin(),combat.actors.end(),[&](const auto& a){
                     return a.player && a.actor==combat.control_actor && a.actor==last_cast_actor_ &&
                            a.record_id==requested_actor_ && a.turn_count==last_cast_turn_;
                }))throw std::runtime_error("Requested stunt lost its turn before target confirmation");
                requested_target_confirmed_=true;
                ++confirmed_casts_;
                log_<<"{\"event\":\"requested_stunt_target_confirm\",\"actor\":"<<requested_actor_<<",\"stunt\":"<<requested_stunt_<<",\"target\":"<<combat.target<<"}\n";
            }else if(m01_cycle_target){
                event.key.keysym.sym=SDLK_LEFT;event.key.keysym.scancode=SDL_SCANCODE_LEFT;
                if(healing_item_)log_<<"{\"event\":\""<<(m01_second?"m01_second_cycle_heal_target":"cycle_heal_target")<<"\",\"previous\":"<<combat.target<<",\"desired\":"<<healing_target->actor<<",\"hp\":"<<healing_target->hp<<",\"max_hp\":"<<healing_target->stats[0]<<"}\n";
                else log_<<"{\"event\":\"m01_second_cycle_to_minor_enemy\",\"previous\":"<<combat.target<<",\"desired\":"<<m01_add->actor<<"}\n";
            }else if(healing_item_ && current=="target"){
                log_<<"{\"event\":\""<<(m01_second?"m01_second_confirm_heal_target":"confirm_heal_target")<<"\",\"actor\":"<<healing_target->actor<<",\"hp\":"<<healing_target->hp<<",\"max_hp\":"<<healing_target->stats[0]<<"}\n";
            }else if((m01_second || healNormalBattle) && current=="action" && !selector_confirm_pending_){
                const auto player=std::find_if(combat.actors.begin(),combat.actors.end(),[&](const auto& actor){return actor.actor==combat.control_actor;});
                const unsigned stock=dragonGrassStock?dragonGrassStock:healNormalBattle?herbStock:0u;
                const bool needsHealing=stock && !(auto_field && auto_item_blocked_) && std::any_of(combat.actors.begin(),combat.actors.end(),
                    [](const auto& actor){return actor.player && actor.hp>0 && actor.hp*5<actor.stats[0]*3;});
                healing_item_=needsHealing?(dragonGrassStock?3004u:normalHealingItem):0u;
                if(needsHealing){
                    event.key.keysym.sym=SDLK_2;event.key.keysym.scancode=SDL_SCANCODE_2;
                    selector_confirm_pending_=true;command_injected=true;
                    log_<<"{\"event\":\""<<(m01_second?"m01_second_healing_selector":"combat_healing_selector")<<"\",\"stock\":"<<stock<<"}\n";
                }else if(!m01_second){
                    if(auto_field && auto_item_blocked_)
                        log_<<"{\"event\":\"normal_attack_choice\",\"actor\":"<<combat.control_actor
                            <<",\"frame\":"<<frame_<<",\"fallback\":"<<(auto_item_blocked_?"true":"false")<<"}\n";
                    event.key.keysym.sym=SDLK_1;event.key.keysym.scancode=SDL_SCANCODE_1;
                    command_injected=true;
                }else if(m01_add && player!=combat.actors.end() && player->record_id>=1001u && player->record_id<=1002u &&
                   player->mp>=15 && m01_water_attempts_[player->record_id-1001u]<2u){
                    event.key.keysym.sym=SDLK_3;event.key.keysym.scancode=SDL_SCANCODE_3;
                    const auto attempt=++m01_water_attempts_[player->record_id-1001u];
                    selector_confirm_pending_=true;command_injected=true;
                    log_<<"{\"event\":\"m01_second_water_selector\",\"actor\":"<<combat.control_actor<<",\"attempt\":"<<attempt<<"}\n";
                }else {
                    event.key.keysym.sym=SDLK_5;event.key.keysym.scancode=SDL_SCANCODE_5;
                    command_injected=true;
                    log_<<"{\"event\":\"m01_second_defend\",\"actor\":"<<combat.control_actor<<"}\n";
                }
            }else if(current=="action" && empty_stunt_confirmed_ && !selector_confirm_pending_){
                event.key.keysym.sym=SDLK_1;event.key.keysym.scancode=SDL_SCANCODE_1;
                empty_stunt_confirmed_=false;
                command_injected=true;
            }else if(current=="action" && requested_target_confirmed_ && confirmed_casts_<requested_casts_ &&
                     !selector_confirm_pending_ && std::any_of(combat.actors.begin(),combat.actors.end(),[&](const auto& a){
                         return a.player && a.actor==combat.control_actor && a.record_id==requested_actor_ &&
                                a.turn_count>last_cast_turn_;
                     })){
                // Re-open the real selector only after another turn. Never
                // carry a target or a row index across a cast or an enemy death.
                requested_stunt_confirmed_=requested_target_confirmed_=false;
                repeat_start_frame_=frame_;
                selector_confirm_pending_=command_injected=true;
                event.key.keysym.sym=SDLK_4;event.key.keysym.scancode=SDL_SCANCODE_4;
                log_<<"{\"event\":\"repeat_combat_stunt\",\"cast\":"<<(confirmed_casts_+1)<<"}\n";
            }else if(current=="action" && requested_actor_ && !first_command_sent_ &&
                     std::none_of(combat.actors.begin(),combat.actors.end(),[&](const auto& a){
                         return a.player && a.actor==combat.control_actor && a.record_id==requested_actor_ && a.turn_count>=requested_min_turn_;
                     })){
                event.key.keysym.sym=SDLK_5;event.key.keysym.scancode=SDL_SCANCODE_5;command_injected=true;
                log_<<"{\"event\":\"requested_stunt_wait_defend\",\"actor\":"<<combat.control_actor<<"}\n";
            }else if(current=="action" && first_command_ && (!first_command_sent_ || (repeat_flee_ && first_command_==6u))){
                event.key.keysym.sym=static_cast<SDL_Keycode>(SDLK_0+first_command_);
                event.key.keysym.scancode=static_cast<SDL_Scancode>(SDL_SCANCODE_1+first_command_-1);
                log_<<"{\"event\":\""<<(first_command_sent_?"retry_combat_flee":"first_combat_command")<<"\",\"shortcut\":"<<first_command_<<"}\n";log_.flush();
                first_command_sent_=true;
                command_injected=true;
                selector_confirm_pending_=first_command_>=2u && first_command_<=4u;
            }else if(current=="action" && selector_confirm_pending_){
                if(auto_field && healing_item_ && combat.selector.item &&
                    std::none_of(combat.selector.rows.begin(),combat.selector.rows.end(),
                        [&](const auto& row){return row.id==healing_item_ && !row.disabled;})){
                    log_<<"{\"event\":\"normal_item_unavailable\",\"frame\":"<<frame_<<"}\n";
                    event.key.keysym.sym=SDLK_ESCAPE;event.key.keysym.scancode=SDL_SCANCODE_ESCAPE;
                    closing_item_=true;auto_item_blocked_=true;selector_confirm_pending_=false;healing_item_=0;
                }else if(healing_item_){
                    if(!combat.selector.item)throw std::runtime_error("Combat healing selector is not the item list");
                    const auto found=std::find_if(combat.selector.rows.begin(),combat.selector.rows.end(),
                        [&](const auto& row){return row.id==healing_item_;});
                    if(found==combat.selector.rows.end() || found->disabled)throw std::runtime_error("Combat healing item unavailable in live item selector");
                    const auto desired=static_cast<int>(found-combat.selector.rows.begin());
                    const auto selected=combat.selector.selected;
                    if(selected<0 || selected>=static_cast<int>(combat.selector.rows.size()))throw std::runtime_error("Combat item selection index invalid");
                    if(selected!=desired){event.key.keysym.sym=selected<desired?SDLK_DOWN:SDLK_UP;
                        event.key.keysym.scancode=selected<desired?SDL_SCANCODE_DOWN:SDL_SCANCODE_UP;
                        log_<<"{\"event\":\""<<(m01_second?"m01_second_select_dragon_grass":"select_healing_item")<<"\",\"selected_id\":"<<combat.selector.rows[selected].id<<",\"target_index\":"<<desired<<"}\n";
                    }else{
                        selector_confirm_pending_=false;
                        log_<<"{\"event\":\""<<(m01_second?"m01_second_confirm_dragon_grass":"confirm_healing_item")<<"\",\"selected_id\":"<<combat.selector.rows[selected].id<<"}\n";
                    }
                }else if(requested_stunt_){
                    const auto found=std::find_if(combat.selector.rows.begin(),combat.selector.rows.end(),[&](const auto& row){return row.id==requested_stunt_;});
                    if(found==combat.selector.rows.end() || found->disabled)throw std::runtime_error("Requested combat stunt missing or disabled");
                    const auto desired=static_cast<int>(found-combat.selector.rows.begin());
                    const auto selected=combat.selector.selected;
                    if(selected<0 || selected>=static_cast<int>(combat.selector.rows.size()))throw std::runtime_error("Requested combat stunt selection invalid");
                    if(selected!=desired){event.key.keysym.sym=selected<desired?SDLK_DOWN:SDLK_UP;event.key.keysym.scancode=selected<desired?SDL_SCANCODE_DOWN:SDL_SCANCODE_UP;
                        log_<<"{\"event\":\"requested_stunt_navigate\",\"selected\":"<<selected<<",\"desired\":"<<desired<<"}\n";
                    }else{selector_confirm_pending_=false;requested_stunt_confirmed_=true;
                        const auto actor=std::find_if(combat.actors.begin(),combat.actors.end(),[&](const auto& a){return a.player && a.actor==combat.control_actor && a.record_id==requested_actor_;});
                        if(actor==combat.actors.end())throw std::runtime_error("Requested combat stunt actor changed");
                        last_cast_turn_=actor->turn_count;
                        last_cast_actor_=actor->actor;
                        log_<<"{\"event\":\"requested_stunt_confirm\",\"actor\":"<<requested_actor_<<",\"stunt\":"<<requested_stunt_<<",\"rage_before\":"<<actor->rage<<"}\n";
                    }
                }else if(first_command_==4u && combat.selector.rows.empty()){
                    if(empty_stunt_confirmed_){
                        event.key.keysym.sym=SDLK_ESCAPE;event.key.keysym.scancode=SDL_SCANCODE_ESCAPE;
                        selector_confirm_pending_=false;
                        empty_stunt_cancel_pending_=true;
                        log_<<"{\"event\":\"empty_stunt_cancel\"}\n";
                    }else{
                        empty_stunt_confirmed_=true;
                        log_<<"{\"event\":\"empty_stunt_confirm\"}\n";
                    }
                }else{selector_confirm_pending_=false;log_<<"{\"event\":\"combat_selector_confirm\"}\n";}
                log_.flush();
            }
            if(SDL_PushEvent(&event)!=1)throw std::runtime_error("Combat diagnostic keydown injection failed");
            event.type=SDL_KEYUP;event.key.state=SDL_RELEASED;
            if(SDL_PushEvent(&event)!=1)throw std::runtime_error("Combat diagnostic keyup injection failed");
            sent_=!m01_cycle_target;injected=true;last_injection_=frame_;
            if(current=="ending")ending_key_pending_=true;
        }
        // Progress changes each frame; sample it once per second at 60 Hz in
        // addition to event-driven observations without flooding the log.
        const bool periodic=state==3 && combat.available && frame_%60u==0u;
        if(observation_changed || injected || periodic){
            log_<<"{\"frame\":"<<frame_<<",\"input_interval_frames\":"<<interval_<<",\"observation\":\""<<current<<"\",\"application_state_id\":"<<state
                <<",\"world\":\""<<world<<"\",\"combat_request_assigned\":"<<(request_assigned?"true":"false")<<",\"combat_available\":"<<(combat.available?"true":"false")
                <<",\"control_started\":"<<(combat.control_started?"true":"false")<<",\"control_actor\":"<<combat.control_actor
                <<",\"target_active\":"<<(combat.target_active?"true":"false")<<",\"target\":"<<combat.target
                <<",\"target_valid\":"<<(combat.target_valid?"true":"false")<<",\"system_phase\":"<<combat.system_phase
                <<",\"system_result\":"<<combat.system_result<<",\"result_step\":";
            if(combat.result_step)log_<<*combat.result_step;else log_<<"null";
            if(combat.combat_seed)log_<<",\"combat_seed\":"<<*combat.combat_seed;
            log_<<",\"actors\":[";
            bool first_actor=true;
            for(const auto& actor:combat.actors){
                if(!first_actor)log_<<',';
                first_actor=false;
                log_<<"{\"actor\":"<<actor.actor<<",\"record_id\":"<<actor.record_id<<",\"player\":"<<(actor.player?"true":"false")
                    <<",\"facet_state\":"<<actor.facet_state<<",\"turn_count\":"<<actor.turn_count
                    <<",\"hp\":"<<actor.hp<<",\"mp\":"<<actor.mp<<",\"rage\":"<<actor.rage<<",\"health_state\":"<<actor.health_state
                    <<",\"animation\":\""<<actor.animation<<'"';
                log_<<",\"action_progress\":";if(actor.action_progress)log_<<*actor.action_progress;else log_<<"null";
                const auto array=[&](const char* name,const auto& values){log_<<",\""<<name<<"\":[";
                    bool first=true;for(const auto value:values){if(!first)log_<<',';first=false;log_<<value;}log_<<']';};
                array("stats",actor.stats);array("equipment",actor.equipment);array("equipment_definitions",actor.equipment_definitions);
                array("attack_bonus",actor.attack_bonus);
                log_<<'}';
            }
            log_<<']';
            log_<<",\"tasks\":[";bool first_task=true;
            for(const auto& task:combat.tasks){if(!first_task)log_<<',';first_task=false;
                log_<<"{\"task\":"<<task.task<<",\"actor\":"<<task.actor<<",\"ready\":"<<(task.ready?"true":"false")<<",\"enabled\":"<<(task.enabled?"true":"false")<<'}';}
            log_<<']';
            if(tutorial)log_<<",\"tutorial_generation\":"<<tutorial->generation<<",\"tutorial_id\":"<<tutorial->id;
            if(scripted){log_<<",\"configured_monster_id\":"<<scripted->monster_id<<",\"configured_turn_count\":"<<scripted->turn_count
                <<",\"configured_result\":"<<scripted->configured_result;}
            log_<<",\"selector_visible\":"<<(combat.selector.visible?"true":"false")<<",\"selector_item\":"<<(combat.selector.item?"true":"false")<<",\"selector_selected\":"<<combat.selector.selected;
            if(combat.selector.selected>=0 && combat.selector.selected<static_cast<int>(combat.selector.rows.size()))log_<<",\"selector_selected_id\":"<<combat.selector.rows[combat.selector.selected].id;
            if(combat.selector.visible){
                log_<<",\"selector_rows\":[";
                for(std::size_t i=0;i<combat.selector.rows.size();++i){
                    if(i)log_<<',';
                    const auto& row=combat.selector.rows[i];
                    log_<<"{\"id\":"<<row.id<<",\"disabled\":"<<(row.disabled?"true":"false")<<'}';
                }
                log_<<']';
                if(!combat.selector.item){
                    log_<<",\"selector_costs\":[";
                    for(std::size_t i=0;i<combat.selector.rows.size();++i){
                        if(i)log_<<',';
                        const auto& row=combat.selector.rows[i];
                        if(row.display_cost)log_<<*row.display_cost;
                        else log_<<"null";
                    }
                    log_<<']';
                }
            }
            log_<<",\"injected\":"<<(injected?(m01_cycle_target?"\"SDL_LEFT_DOWN_UP\"":command_injected?"\"SDL_NUMBER_DOWN_UP\"":"\"SDL_SELECTOR_OR_RETURN_DOWN_UP\""):"null")<<"}\n";log_.flush();
        }
        if(current=="timeout" || current=="runtime_failure" || current=="game_over" || current=="scene_return" || current=="scene_return_incomplete"){
            const bool complete=!requested_actor_ || confirmed_casts_==requested_casts_;
            done_=true;success_=current=="scene_return" && complete;
            if(!complete)log_<<"{\"event\":\"requested_stunt_incomplete\",\"actor\":"<<requested_actor_<<",\"stunt\":"<<requested_stunt_<<",\"boundary\":\""<<current<<"\"}\n";
        }
        const bool held_target=current=="target" && !injected && last_injection_ &&
            frame_-last_injection_==interval_/2u;
        const bool ending_sample=ending_hold && (frame_-ending_start_frame_)%60u==0u;
        if(ending_sample){log_<<"{\"event\":\"ending_hold_capture\",\"frame\":"<<frame_<<"}\n";log_.flush();}
        return (observation_changed || held_target || ending_sample) && (state==3 || current=="scene_return");
    }
};
}
