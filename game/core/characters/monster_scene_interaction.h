#pragma once
#include "core/characters/monster_interaction.h"
#include "core/scripting/script_stack.h"
#include <functional>
#include <string>

namespace pal4::portable {
// Callbacks borrow live chapter owners. start_script must call
// StartChapterMonsterScript outside ScriptStack::Tick and return its result.
struct MonsterChapterInteractionBindings {
    ActorController& controller;
    ScriptStack& scripts;
    std::function<std::string()> script_path;
    std::function<bool(std::string_view)> start_script;
    std::function<void(std::string_view)> missing_script;
    std::function<void(std::uint32_t,std::uint32_t)> reactivate;
    std::function<void(std::uint32_t)> unregister_movement;
};

// Services consumed by MonsterInteraction; geometry and source data remain
// owned by that adapter. This object is single-threaded and non-reentrant.
class MonsterChapterInteraction final : public IMonsterInteractionRuntime {
public:
    explicit MonsterChapterInteraction(MonsterChapterInteractionBindings bindings);
    bool PlayerControlBusy() override;
    float PlayerDistanceBase() override;
    void InitializeScripts() override;
    std::string ArenaScriptPath() override;
    bool ScriptCached(const std::string&) override;
    std::uint32_t CreateInterpreter(const std::string&,const std::string&,const std::string&) override;
    bool ExecuteInterpreter(std::uint32_t) override;
    void HandleInterpreterError(std::uint32_t) override;
    void ReleaseInterpreter(std::uint32_t) override;
    void ShowMissingScriptError() override;
    void CleanupScripts() override;
    void ReactivateManager(std::uint32_t,std::uint32_t) override;
    void RestoreRenderCallback(std::uint32_t) override;
    MonsterInteractionTarget Target(std::uint32_t) override;
    double PlanarDistance(float,float) override;
    std::array<float,3> TargetForward(std::uint32_t) override;
    std::array<float,3> ManagerForward(std::uint32_t) override;
    void NormalizeDirection(std::array<float,3>&) override;
    double AngleForForwardDot(float) override;
    std::string ReadScriptName(std::uint32_t,const std::array<std::uint32_t,4>&,const char*) override;
    std::int32_t PendingStateCount(std::uint32_t) override;
private:
    MonsterChapterInteractionBindings bindings_;
    std::string path_,function_;
    bool initialized_{},prepared_{},queued_{};
};
}
