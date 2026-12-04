#pragma once

#include <cstdint>
#include <string>

namespace pal4::sdl_game {
enum class StoryCombat { none, first, second, random };
enum class StoryKey : unsigned { none = 0, escape = 1, water = 3, enter = 28, next_magic_player = 205 };
enum class StoryPhase { first, lesson, second, aftermath, departure, checkpoint, failed };
enum class StoryRoute { none, m01_tomb, m01_exit, q01_house, q01_tree };
enum class StoryMovieOutcome { none, completed, skipped, failed };

// All fields are snapshots or events from their owning runtime objects.
struct ChapterStoryObservation {
    int application_state{};
    std::string world;
    bool runtime_failed{}, dialog_visible{}, tutorial_visible{};
    bool combat_request_assigned{};
    std::uint32_t configured_monster{}, configured_turn{}, configured_result{};
    // True only for the completion of the corresponding TestCombatInputs
    // instance, whose success includes EndSequence(2) and real Scene return.
    bool combat_driver_done{}, combat_driver_success{};
    StoryCombat combat_driver_kind{StoryCombat::none};
    std::uint32_t combat_driver_generation{};
    bool random_end_sequence_zero{};
    bool magic_visible{}, magic_water_selected{}, magic_first_row_visible{};
    std::uint32_t magic_first_row_id{};
    bool player_has_magic_5000{}, service_161_observed_true{};
    // Optional per-slot evidence from the live party and learned collections.
    std::uint32_t magic_party_mask{}, magic_5000_mask{};
    std::uint32_t global_mvar{};
    std::string area;
    bool controller_enabled{}, script_idle{};
    // Events from the actual poetry and movie owners, not inferred from story.
    bool departure_poetry_1{}, departure_poetry_1_completed{}, pal4b_started{};
    StoryMovieOutcome pal4b_outcome{StoryMovieOutcome::none};
};

struct ChapterStorySample {
    StoryPhase phase{};
    StoryCombat combat{};
    StoryKey key{}; // Caller delivers a normal press and release.
    bool finished{}, success{};
    const char* boundary{};
    StoryRoute route{};
    StoryMovieOutcome movie_outcome{};
    std::uint32_t combat_generation{};
};

class TestChapterDepartureInputs {
    std::uint32_t frame_{}, last_key_{};
    bool started_{}, finished_{}, success_{};
    bool random_active_{};
    std::uint32_t random_generation_{};
    std::string last_scene_world_, last_scene_area_, random_world_, random_area_;
    bool tomb_{}, story_11400_{}, house_{}, story_11500_{}, tree_{};
    bool poetry_{}, poetry_completed_{}, movie_started_{}, story_20200_{};
    bool tail_{};
    StoryMovieOutcome movie_outcome_{StoryMovieOutcome::none};
    const char* boundary_{};
    ChapterStorySample Finish(const char* boundary, bool success);
public:
    explicit TestChapterDepartureInputs(bool tail=false):tail_(tail) {}
    ChapterStorySample Sample(const ChapterStoryObservation& observation);
};

class TestChapterStoryInputs {
    StoryPhase phase_{StoryPhase::first};
    std::uint32_t frame_{}, last_key_{};
    bool first_started_{}, second_started_{}, learned_{}, service_true_{};
    std::uint32_t magic_player_bit_{};
    bool battles_only_{};
    const char* boundary_{};
    TestChapterDepartureInputs departure_;
    ChapterStorySample Finish(const char* boundary, bool success);
public:
    explicit TestChapterStoryInputs(bool battles_only=false):battles_only_(battles_only) {}
    ChapterStorySample Sample(const ChapterStoryObservation& observation);
};
}
