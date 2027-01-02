#pragma once
#include "core/session/modern_gamepad_mapping.h"
#include "core/effects/play_enhancement_input.h"
#include <vector>

namespace pal4::modern {
struct Sample {
    bool connected{};
    int left_x{},left_y{},right_x{},right_y{};
    std::array<bool,kXbox360ButtonCount> buttons{};
    std::array<bool,4> dpad{}; // up, down, left, right
};
enum class StatusChallenge { none, click, repeat };
struct Context {
    GamepadInputContext input{GamepadInputContext::menu};
    bool combat{},wheel{},trade{},narrative{},dialogue{},puzzle_board{};
    StatusChallenge challenge{};
    unsigned challenge_generation{};
};
struct KeyEvent {unsigned key{};bool down{};};
struct AnalogOptions {int left_deadzone{7849},right_deadzone{8689};bool invert_camera_x{},invert_camera_y{};};
struct Output {
    std::vector<KeyEvent> keys;
    std::vector<GamepadAction> actions;
    int substitution{-1};
    GamepadAnalogStick movement{},camera{};
    bool confirm_held{};
    bool challenge_confirm{};
    bool center_combat_attack{};
    float story_speed{1.f};
};
// Device independent reducer. Only its own held key is released on shutdown;
// host code merges raw key state with the physical keyboard rather than SendInput.
class Input final {
public:
    Output Update(bool enabled,bool focused,const Sample&,Context,std::uint32_t now,AnalogOptions options={});
private:
    Sample previous_{};
    Context context_{};
    bool live_{},confirm_{},puzzle_direction_held_{},click_armed_{};
    std::array<bool,kXbox360ButtonCount> suppressed_buttons_{};
    std::array<bool,4> suppressed_dpad_{};
    std::array<GamepadRepeatState,4> directions_{};
    std::array<GamepadRepeatState,kXbox360ButtonCount> buttons_{};
    GamepadCombatSubstitutionState substitution_{};
    GamepadCombatWheelSector sector_{GamepadCombatWheelSector::none};
    GamepadRepeatState story_repeat_{};
    StorySpeedRamp story_speed_;
};
} // namespace pal4::modern
