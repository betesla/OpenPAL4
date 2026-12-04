#include "test_story_inputs.h"

namespace pal4::sdl_game {
ChapterStorySample TestChapterDepartureInputs::Finish(const char* boundary, bool success) {
    finished_=true; success_=success; boundary_=boundary;
    return {success ? StoryPhase::checkpoint : StoryPhase::failed, StoryCombat::none, StoryKey::none,
            true, success, boundary, StoryRoute::none, movie_outcome_};
}

ChapterStorySample TestChapterDepartureInputs::Sample(const ChapterStoryObservation& o) {
    if (finished_) return {success_ ? StoryPhase::checkpoint : StoryPhase::failed, StoryCombat::none,
                           StoryKey::none, true, success_, boundary_, StoryRoute::none, movie_outcome_};
    if (o.runtime_failed) return Finish("runtime_failure", false);
    if (++frame_ > 120000u) return Finish("departure_budget_reached", false);
    if (!started_) {
        const bool valid=tail_
            ? o.application_state==1 && o.world=="Q01" && o.area=="N02" && o.global_mvar==11500
            : o.application_state==1 && o.world=="M01" && o.area=="1" && o.global_mvar==11100;
        if (!valid || o.combat_request_assigned)
            return Finish(tail_ ? "invalid_departure_tail_initial_scene" : "invalid_departure_initial_scene", false);
        // These are route-state prerequisites, not claims that this tail run
        // observed the preceding M01 or Q01 story segments.
        if(tail_) { house_=true; story_11500_=true; }
        started_=true;
    }
    if (o.combat_request_assigned) {
        if (o.configured_monster != 0 || o.configured_turn != 0 || o.configured_result != 1)
            return Finish("unexpected_combat_request", false);
        if (!random_active_ && o.application_state == 3) {
            if (last_scene_world_.empty() || last_scene_area_.empty()) return Finish("random_origin_missing", false);
            random_active_=true; ++random_generation_;
            random_world_=last_scene_world_; random_area_=last_scene_area_;
        }
    }
    if (random_active_) {
        if (o.combat_driver_kind == StoryCombat::random && o.combat_driver_generation == random_generation_ && o.random_end_sequence_zero)
            return Finish("random_combat_end_sequence_zero", false);
        if (o.combat_driver_kind == StoryCombat::random && o.combat_driver_generation == random_generation_ && o.combat_driver_done) {
            if (!o.combat_driver_success) return Finish("random_combat_failed", false);
            if (o.combat_request_assigned || o.application_state != 1 || o.world != random_world_ || o.area != random_area_)
                return Finish("random_combat_invalid_return", false);
            random_active_=false;
        } else {
            ChapterStorySample waiting{StoryPhase::departure};
            waiting.combat=StoryCombat::random; waiting.combat_generation=random_generation_;
            return waiting;
        }
    }
    if (o.combat_request_assigned) return {StoryPhase::departure};
    if (o.application_state == 1 && !o.world.empty() && !o.area.empty()) {
        last_scene_world_=o.world; last_scene_area_=o.area;
    }
    const bool scene = o.application_state == 1;
    if (scene && o.world == "M01" && o.area == "2" && o.global_mvar == 11100) tomb_ = true;
    if (tomb_ && scene && o.world == "M01" && o.global_mvar == 11400) story_11400_ = true;
    if (story_11400_ && scene && o.world == "Q01" && o.area == "N02" && o.global_mvar == 11400) house_ = true;
    if (house_ && scene && o.world == "Q01" && o.area == "N02" && o.global_mvar == 11500) story_11500_ = true;
    if (story_11500_ && scene && o.world == "Q01" && o.area == "N03" && o.global_mvar == 11500) tree_ = true;
    if (tree_ && o.departure_poetry_1) poetry_ = true;
    if (poetry_ && o.departure_poetry_1 && o.departure_poetry_1_completed) poetry_completed_ = true;
    if (poetry_ && (!tail_ || poetry_completed_) && o.pal4b_started) movie_started_ = true;
    if (movie_started_ && o.pal4b_outcome != StoryMovieOutcome::none) movie_outcome_ = o.pal4b_outcome;
    if (movie_outcome_ == StoryMovieOutcome::failed) return Finish("pal4b_failed", false);
    if (movie_started_ && movie_outcome_ != StoryMovieOutcome::none && o.global_mvar == 20200) story_20200_ = true;
    if (story_20200_ && scene && o.world == "M02" && o.area == "1" && o.global_mvar == 20200)
        return Finish(tail_ ? (movie_outcome_ == StoryMovieOutcome::completed ? "departure_tail_movie_completed" : "departure_tail_movie_skipped") :
            (movie_outcome_ == StoryMovieOutcome::completed ? "departure_movie_completed" : "departure_movie_skipped"), true);
    ChapterStorySample result{StoryPhase::departure};
    if (scene && o.controller_enabled && o.script_idle && !o.dialog_visible && !o.tutorial_visible) {
        if (!tomb_ && o.world == "M01" && o.area == "1" && o.global_mvar == 11100) result.route = StoryRoute::m01_tomb;
        else if (story_11400_ && !house_ && o.global_mvar == 11400) {
            if (o.world == "M01") result.route = StoryRoute::m01_exit;
            else if (o.world == "Q01" && o.area == "Q01") result.route = StoryRoute::q01_house;
        } else if (story_11500_ && !tree_ && o.world == "Q01" && (o.area == "N02" || o.area == "Q01") && o.global_mvar == 11500)
            result.route = StoryRoute::q01_tree;
    }
    if ((o.tutorial_visible || o.dialog_visible) && frame_ - last_key_ >= 15u) {
        result.key=StoryKey::enter; last_key_=frame_;
    }
    return result;
}

ChapterStorySample TestChapterStoryInputs::Finish(const char* boundary, bool success) {
    phase_ = success ? StoryPhase::checkpoint : StoryPhase::failed;
    boundary_ = boundary;
    return {phase_, StoryCombat::none, StoryKey::none, true, success, boundary_};
}

ChapterStorySample TestChapterStoryInputs::Sample(const ChapterStoryObservation& o) {
    if (phase_ == StoryPhase::checkpoint || phase_ == StoryPhase::failed)
        return {phase_, StoryCombat::none, StoryKey::none, true, phase_ == StoryPhase::checkpoint, boundary_};
    if (phase_ == StoryPhase::departure) return departure_.Sample(o);
    if (o.runtime_failed) return Finish("runtime_failure", false);
    if (++frame_ > 120000u) return Finish("story_budget_reached", false);

    const bool first = o.configured_monster == 2579 && o.configured_turn == 4 && o.configured_result == 2;
    const bool second = o.configured_monster == 2602 && o.configured_turn == 7 && o.configured_result == 2;
    if (o.combat_request_assigned) {
        if (phase_ == StoryPhase::first && first && o.application_state == 3) first_started_ = true;
        else if (phase_ == StoryPhase::second && second && o.application_state == 3) second_started_ = true;
        else if (!(phase_ == StoryPhase::first && first) && !(phase_ == StoryPhase::second && second))
            return Finish("unexpected_combat_request", false);
    }
    if (phase_ == StoryPhase::first && first_started_ && o.combat_driver_done && o.combat_driver_kind==StoryCombat::first) {
        if (!o.combat_driver_success || o.combat_request_assigned || o.application_state != 1 || o.world != "M01")
            return Finish("first_combat_incomplete", false);
        phase_ = StoryPhase::lesson;
    } else if (phase_ == StoryPhase::second && second_started_ && o.combat_driver_done && o.combat_driver_kind==StoryCombat::second) {
        if (!o.combat_driver_success || o.combat_request_assigned || o.application_state != 1 || o.world != "M01")
            return Finish("second_combat_incomplete", false);
        phase_ = StoryPhase::aftermath;
    }
    if (phase_ == StoryPhase::lesson) {
        if (o.magic_party_mask)
            learned_ |= (o.magic_5000_mask & o.magic_party_mask) == o.magic_party_mask;
        else
            learned_ |= o.player_has_magic_5000;
        service_true_ |= learned_ && o.service_161_observed_true;
        if (learned_ && service_true_ && !o.magic_visible && o.application_state == 1 && o.world == "M01")
            phase_ = StoryPhase::second;
    }
    if (phase_ == StoryPhase::aftermath && o.application_state == 1 && o.world == "M01" && o.area == "1" && o.global_mvar == 11100) {
        if (battles_only_) {
            if (o.controller_enabled && o.script_idle && !o.dialog_visible && !o.tutorial_visible)
                return Finish("battles_lesson_completed", true);
        } else {
            phase_ = StoryPhase::departure;
            return departure_.Sample(o);
        }
    }

    ChapterStorySample result{phase_, StoryCombat::none, StoryKey::none, false, false, nullptr};
    if (phase_ == StoryPhase::first && first_started_) result.combat = StoryCombat::first;
    if (phase_ == StoryPhase::second && second_started_) result.combat = StoryCombat::second;
    if (result.combat != StoryCombat::none || o.combat_request_assigned) return result;
    if (frame_ - last_key_ < 15u) return result;
    if (o.tutorial_visible || o.dialog_visible) result.key = StoryKey::enter;
    else if (phase_ == StoryPhase::lesson && learned_ && o.application_state == 2)
        result.key = StoryKey::escape;
    else if (phase_ == StoryPhase::lesson && o.magic_visible) {
        if (learned_) result.key = StoryKey::escape;
        else {
            const auto party=o.magic_party_mask & 0x0fu;
            if(party && !(magic_player_bit_ & party))
                magic_player_bit_=party & (0u-party); // RmlMagicPage opens on the first active slot.
            if(magic_player_bit_ && (o.magic_5000_mask & magic_player_bit_)){
                const auto following=party & ~((magic_player_bit_ << 1u)-1u);
                const auto candidates=following?following:party;
                magic_player_bit_=candidates & (0u-candidates);
                result.key=StoryKey::next_magic_player;
            }else if (!o.magic_water_selected) result.key=StoryKey::water;
            else if (o.magic_first_row_visible && o.magic_first_row_id == 5000) result.key=StoryKey::enter;
        }
    }
    if (result.key != StoryKey::none) last_key_ = frame_;
    return result;
}
}
