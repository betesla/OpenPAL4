#pragma once

#include "survey.h"
#include "story_trial.h"
#include "gate_walk.h"
#include "field_walk.h"

namespace pal4::sdl_game {class PlayerHost;}
namespace pal4::vulkan {class RmlCombatFactory;}

namespace pal4::switch_game::bench {
// Owned by the QA host for one process. Never installed in the retail player.
class SurveyRuntime {
public:
    SurveyEntry entry;
    bool Capturing() const noexcept { return started_; }
    void ObserveViewport(bool native) noexcept { nativeFrame_=native; }
    bool AwaitRelease(std::uint64_t overrun,std::uint64_t hz) const noexcept {
        return control_.AwaitRelease(overrun,hz);
    }
    void Step(portable::ChapterHost&);
    void Steer(portable::ChapterHost&,float&,float&);
    void LoadWalk(const std::string& route) { walk_.Load(route); }
    void Camera(float& x,float& y) const noexcept {
        if (entry.Walking()) { x=walk_.Camera(); y=walk_.Tilt(entry.mode); }
    }
    void Trace(std::ostream& out) const {
        if (entry.Walking()) walk_.Trace(out);
        else gate_.Trace(out);
    }
    void Presented(portable::ChapterHost&,sdl_game::PlayerHost&,vulkan::RmlCombatFactory*);
    void Report(std::ostream&) const;
private:
    BattleTrial battle_;
    StoryTrial story_;
    GateWalk gate_;
    FieldWalk walk_;
    FieldControl control_;
    bool started_{},nativeFrame_{};
    int progress_{};
    std::uint64_t presented_{};
};
inline SurveyRuntime* activeSurvey{};
} // namespace pal4::switch_game::bench
