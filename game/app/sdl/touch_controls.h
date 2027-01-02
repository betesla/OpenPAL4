#pragma once

#include "../../ui/game/touch_controls_layout.h"
#include <SDL.h>
#include <array>
#include <optional>

namespace pal4::sdl_game {

enum class TouchButton { a, b, x, y };
enum class TouchControlMode { pointer, field, combat };

#ifdef PAL4_IOS
struct TouchInsets {
    float left{}, right{}, bottom{};
    bool operator==(const TouchInsets&) const = default;
};
#endif

class TouchControls {
public:
    explicit TouchControls(bool largerButtons=false) : largerButtons_(largerButtons) {}
#ifdef PAL4_IOS
    TouchInsets Insets() const { return insets_; }
    void Configure(int width, int height, TouchControlMode mode, bool fieldJumpAvailable=false, TouchInsets insets={});
#else
    void Configure(int width, int height, TouchControlMode mode, bool fieldJumpAvailable=false);
#endif
    void SetCycleTarget(bool enabled) {
        cycleTarget_ = enabled && mode_ == TouchControlMode::combat;
        if (!cycleTarget_ && mode_ == TouchControlMode::combat) presses_[3] = false;
    }
    // Only finger events are consumed. UI contacts yield pointer events for the
    // same dispatch path as a mouse. Each other contact owns one field action.
    bool Handle(const SDL_Event& event, bool preferHudPointer=false,
                std::optional<TouchControlPoint> assistedButton={});
    bool PopPointer(SDL_Event& event);
    void Cancel();
    // Native custom overlays replace only the buttons, not gestures or the stick.
    void SetInteractionHint(portable::InteractionHint hint) { layout_.hint=hint; }
    void UseExternalButtons(bool enabled) { layout_.externalButtons=enabled; }
    // A native view can disappear without the touch mode changing (combat
    // command -> combo). Its late release belongs to the old page generation.
    void ResetExternalButtons() { externalHeld_={}; presses_={}; }
    void ExternalButton(TouchButton button,bool down);
    bool JumpVisible() const {return fieldJumpAvailable_ || Held(TouchButton::y);}

    const TouchControlsLayout& Layout() const { return layout_; }
    TouchControlMode Mode() const { return mode_; }
    TouchControlsVisual Visual() const;
    TouchControlPoint Movement() const { return movement_; }
    TouchControlPoint TakeCamera();
    int TakeDistanceSteps();
    bool Held(TouchButton button) const;
    bool TakePress(TouchButton button);

private:
    struct Finger {
        SDL_TouchID device{};
        SDL_FingerID id{};
        bool Matches(const SDL_TouchFingerEvent& event) const;
    };
    struct Gesture {
        Finger finger;
        TouchControlPoint start, last;
        bool moved{};
    };
    void Pointer(Uint32 type, TouchControlPoint point);
    void MoveStick(TouchControlPoint point);
    void SamplePinch();

    TouchControlsLayout layout_;
#ifdef PAL4_IOS
    TouchInsets insets_;
#endif
    TouchControlMode mode_{TouchControlMode::pointer};
    bool largerButtons_{}, fieldJumpAvailable_{}, cycleTarget_{};
    std::optional<Finger> pointer_;
    std::optional<TouchControlPoint> assistedButton_;
    TouchControlPoint pointerStart_{};
    std::optional<Gesture> stick_, look_;
    std::array<std::optional<Gesture>, 2> center_{};
    float pinchSpan_{};
    int distanceSteps_{};
    std::array<std::optional<Finger>, 4> buttons_{};
    std::array<bool, 4> presses_{}, externalHeld_{};
    TouchControlPoint movement_, knob_, camera_;
    // A contact event emits at most two pointer events, drained before the
    // next contact. Cancellation can append motion and release for the UI.
    std::array<SDL_Event, 4> pending_{};
    std::size_t queued_{}, next_{};
};

} // namespace pal4::sdl_game
