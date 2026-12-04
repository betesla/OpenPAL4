#pragma once
#include "core/effects/effect_task_clock.h"
#include <string>
#include <string_view>
namespace pal4::portable {
// Main-thread diagnostic inputs. No keys, script state, RNG or frame delta are
// changed here. The reader owns its state independently of a platform Session.
class DebugFrameControl {
public:
    explicit DebugFrameControl(std::function<std::uint32_t()> platform_clock={});
    EffectTaskClock Reader() const;
    void ConfigureSeedEpoch(unsigned epoch);
    std::function<std::uint32_t()> SeedReader()const;
    void LatchCompletedFrames(std::uint64_t completed);
    bool SeedEpochEnabled()const;
    std::string SetEffectTick(std::string_view request,std::uint64_t boundary,bool valid_held_context);
    std::string ArmDialogueHold(std::string_view request,bool can_arm);
    bool Controlled()const;
    bool TickArmed()const;
    // Called once before callbacks/game work; all reader calls see one latch.
    bool BeginFrame();
    std::string StepIssue(std::string_view command,unsigned pending)const;
    bool ObserveRenderedDialogue(bool arena_ready,bool visible_text);
    void CompleteDialogueCapture(bool valid,std::uint64_t boundary);
    std::string Status()const;
    std::string DialogueStatus()const;
private:
    struct State;std::shared_ptr<State> state_;
};
}
