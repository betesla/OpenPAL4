#include "core/combat/composition.h"

#include "core/combat/combat_scene_coordinator.h"
#include "core/combat/combat_scene_frame.h"
#include "core/combat/combat_scene_update.h"
#include "core/combat/combat_system_render.h"
#include "core/combat/combat_system_session.h"
#include "core/combat/combat_system_start.h"
#include "core/combat/runtime.h"
#include "core/combat/scripts.h"
#include "core/combat/combat_runtime_owner.h"

#include <tinyxml.h>

#include <filesystem>
#include <functional>
#include <exception>
#include <optional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

struct StateHost final : pal4::portable::IChapterStateHost {
    bool services_ready{true};
    mutable unsigned readiness_checks{};
    void RegisterStateLabelCleanup(std::uint32_t) override {}
    void SetDefaultCursor() override {}
    void LogStateExchange(std::string_view, std::string_view, std::uint32_t) override {}
    std::uint32_t TimeGetTime() override { return 1u; }
    void WriteGameStateWord(std::uint32_t, std::uint32_t) override {}
    void ValidateCombatServices() const override {
        ++readiness_checks;
        if (!services_ready) throw std::logic_error("production Combat providers are not ready");
    }
    void ValidateCombatCleanup() const override {}
};

struct SceneState final : pal4::portable::IChapterState {
    bool entered{};
    std::function<void()> on_update;
    std::uint32_t Id() const noexcept override { return 1u; }
    bool Enter(std::uint32_t, std::uint32_t) override { entered = true; return true; }
    void Leave(std::uint32_t) override { entered = false; }
    std::uint32_t Update(float) override {
        Check(entered, "inactive Scene update");
        if (on_update) on_update();
        return 0u;
    }
    void Render(std::uint32_t) override {}
    bool NeedsLeave() const noexcept override { return entered; }
    bool CanRetire() const noexcept override { return !entered; }
};

struct ShutdownState final : pal4::portable::IChapterState {
    std::uint32_t Id() const noexcept override { return 2u; }
    bool Enter(std::uint32_t, std::uint32_t) override { return true; }
    void Leave(std::uint32_t) override {}
    std::uint32_t Update(float) override { return 0u; }
    void Render(std::uint32_t) override {}
    bool NeedsLeave() const noexcept override { return false; }
    bool CanRetire() const noexcept override { return true; }
};

struct CompositionCleanup final {
    pal4::portable::ChapterCombatComposition& composition;
    pal4::portable::ChapterCombatScripts& scripts;
    std::uint32_t exit_state{2u};

    ~CompositionCleanup() {
        if (composition.IsShutdown()) return;
        try {
            if (scripts.HandoffBound()) composition.UnbindScripts(scripts);
            auto current = composition.States().CurrentStateId();
            if (current == 3u) {
                if (!composition.States().Transition(1u, 0u))
                    throw std::logic_error("test cleanup could not Leave Combat");
                current = composition.States().CurrentStateId();
            }
            if (current == 1u && !composition.States().Transition(exit_state, 0u))
                throw std::logic_error("test cleanup could not Leave Scene");
            composition.Shutdown();
        } catch (...) {
            std::terminate();
        }
    }
};

struct Services final : pal4::ICombatSystemColdRuntime,
                        pal4::ICombatSystemStartServices,
                        pal4::ICombatSceneServices,
                        pal4::ICombatSceneFrameRuntime,
                        pal4::ICombatSystemFrameRenderer,
                        pal4::ICombatSceneUpdateServices {
    static constexpr std::uint32_t kSystem = 0x2000u;
    std::vector<std::string> calls;
    std::uint32_t request{};

    void WriteByte(std::uint32_t, std::uint8_t) override { calls.emplace_back("cold-byte"); }
    void LogInitialization(bool) override { calls.emplace_back("cold-log"); }
    std::uint32_t LogInitialized() override { return 0u; }
    void GetSkillSystem() override { calls.emplace_back("skill"); }
    void LoadTranslator(std::uint32_t, std::string_view) override { calls.emplace_back("translator"); }
    std::uint32_t GetConsole() override { return 1u; }
    void SubscribeConsoleEvents(std::uint32_t) override {}
    void InitializeMatFx(std::uint32_t) override {}

    void InitializeRequest(std::uint32_t) override {}
    std::int32_t ConfigChildCount(std::uint32_t) override { return 0; }
    std::optional<std::string> FindAttributeString(std::uint32_t, std::string_view) override { return std::nullopt; }
    std::int32_t GetConfigInt(std::uint32_t, std::string_view, std::int32_t fallback) override { return fallback; }
    bool ColdInitialized() override { return false; }
    void InitializeCold() override { throw std::logic_error("shared cold initialization was unexpectedly requested"); }
    void ResetCollections() override {}
    void ClearRosters() override {}
    void ResetConsole() override {}
    bool Inactive() override { return false; }
    void LoadWorld(std::string_view, std::string_view) override {}
    void InitializeGameManager() override {}
    void ShowUi() override {}
    void CreateMonsters(std::uint32_t, std::int32_t) override {}
    void CreatePlayers() override {}
    bool HasPlayers() override { return false; }
    bool CommitReady(std::int32_t) override { return false; }

    void EnableUi() override { calls.emplace_back("ui"); }
    void HideConsole() override {}
    void HideScenarioDialog() override {}
    void CloseHint() override {}
    std::uint32_t GameFlag(std::uint32_t) override { return 1u; }
    void SetGameFlag(std::uint32_t, std::uint32_t) override {}
    std::uint32_t SavedFlag(std::uint32_t) override { return 1u; }
    void SetSavedFlag(std::uint32_t, std::uint32_t) override {}
    void AssignRequest(std::uint32_t value) override { request = value; }
    void SetupCamera() override {}
    bool ForceNormal() override { return false; }
    std::uint32_t ChoiceMode() override { return 2u; }
    void SetWaitingState() override {}
    void ShowChoice() override { calls.emplace_back("choice"); }
    void ActivateCamera(bool) override {}
    std::uint8_t BeginCombat(std::uint32_t) override { throw std::logic_error("choice path must not start Combat"); }
    void CloseCombatUi() override {}

    std::uint32_t ReadWord(std::uint32_t) override { return 0u; }
    std::uint32_t CombatSystem() override { return kSystem; }
    bool IsCombatSystemInactive(std::uint32_t) override { return false; }
    std::uint32_t ArenaManager() override { return 1u; }
    void ProcessArenaFrame(std::uint32_t, std::uint32_t) override {}
    void Render(std::uint32_t) override {}

    void AdvanceCombat(float) override {}
    void UpdateUI(double) override {}
    std::uint32_t State() override { return 0u; }
    bool Alternate() override { return false; }
    std::uint32_t Result() override { return 0u; }
    void CleanupScriptCache() override {}
    std::uint32_t ConstructXmlDocument() override { return 1u; }
    std::uint32_t DestroyXmlDocument(std::uint32_t) override { return 0u; }
    void WriteResult(std::uint32_t, std::uint32_t, bool) override {}
    void Transition(std::uint32_t, std::uint32_t) override {}
};
}

int main() {
    try {
        using namespace pal4::portable;
        const auto resolve = [](std::string_view name) {
            return std::string("original-floor/") + std::string(name);
        };
        const auto write_property = [](std::uint32_t) {};

        StateHost cave_host;
        cave_host.services_ready = false;
        ChapterCombatComposition cave(
            cave_host, std::make_shared<SceneState>(), resolve, write_property);
        (void)cave.States().Register(std::make_shared<ShutdownState>());
        std::ostringstream cave_trace;
        ChapterCombatScripts cave_scripts(cave_trace);
        CompositionCleanup cave_cleanup{cave, cave_scripts};
        Check(cave.States().IsRegistered(3u, cave.CombatGeneration()) &&
                  !cave.IsRuntimeBound() &&
                  !cave.CombatState().IsRegisteredCombatOwner(cave.CombatGeneration(), 3u),
              "unbound Combat state advertised readiness");
        Check(cave.States().Transition(1u, 0u) &&
                  cave.Requests().CurrentStateId() == 1,
              "unbound cave composition could not resolve the current chapter state");
        cave.BindScripts(cave_scripts);
        const ScriptCall add_monster{92, 0, {std::int32_t(2579), std::int32_t(1)}};
        (void)cave_scripts.Invoke({{1, 1}, add_monster});
        const ScriptCall start_combat{96, 0, {std::string("M01")}};
        bool rejected{};
        try { (void)cave_scripts.Invoke({{1, 2}, start_combat}); }
        catch (const std::exception&) { rejected = true; }
        Check(rejected && cave_scripts.PendingMonsters().size() == 1u &&
                  !cave.Handoff().DocumentOpen() && !cave.Requests().AssignedRequest() &&
                  cave.States().CurrentStateId() == 1u && cave_host.readiness_checks == 0u,
              "unbound battle request did not fail honestly while preserving script state");
        cave.UnbindScripts(cave_scripts);
        Check(cave.States().Transition(2u, 0u),
              "unbound cave composition could not leave Scene before retirement");
        cave.Shutdown();

        StateHost host;
        Services services;
        const auto scene = std::make_shared<SceneState>();
        ChapterCombatComposition composition(host, scene, resolve, write_property);
        (void)composition.States().Register(std::make_shared<ShutdownState>());
        std::ostringstream trace;
        ChapterCombatScripts scripts(trace);
        CompositionCleanup composition_cleanup{composition, scripts};
        Check(composition.States().Transition(1u, 0u), "initial chapter state Entry");
        Check(!composition.IsRuntimeBound() &&
                  composition.States().IsRegistered(3u, composition.CombatGeneration()) &&
                  !composition.CombatState().IsRegisteredCombatOwner(
                      composition.CombatGeneration(), 3u),
              "registered but unbound Combat state reported ready");
        composition.BindRuntime(Services::kSystem, std::filesystem::temp_directory_path(),
                                services, services, services, services, services, services);
        Check(composition.IsRuntimeBound() && composition.CombatState().IsRegisteredCombatOwner(
                  composition.Combat().OwnerGeneration(), 3u),
              "complete service binding did not publish its actual registered owner");

        composition.BindScripts(scripts);
        Check(scripts.HandoffBound(), "script-only scene did not bind the Combat handoff");
        composition.UnbindScripts(scripts);
        Check(!scripts.HandoffBound(), "retired script-only scene retained its Combat handoff");
        composition.BindScripts(scripts);
        const ScriptCall add_bound_monster{92, 0, {std::int32_t(2581), std::int32_t(1)}};
        (void)scripts.Invoke({{1, 1}, add_bound_monster});
        const ScriptCall start_bound_combat{96, 0, {std::string("Q02")}};
        scene->on_update = [&] {
            (void)scripts.Invoke({{1, 2}, start_bound_combat});
            Check(!scene->entered && composition.States().CurrentStateId() == 3u,
                  "Combat dispatch from Scene Update did not leave Scene synchronously");
        };
        (void)composition.States().Update(1.f/60.f);
        scene->on_update = {};
        const auto assigned = composition.Requests().AssignedRequest();
        Check(assigned != 0u, "bound request did not retain its state-owned XML");
        const auto& assigned_xml = composition.Requests().Resolve(assigned);
        const auto* scene_attribute = assigned_xml.Attribute("CombatScene");
        Check(scene_attribute && std::string(scene_attribute) == "CombatWorld" &&
                  composition.States().CurrentStateId() == 3u &&
                  scripts.PendingMonsters().empty() && services.calls.back() == "choice",
              "bound request did not synchronously copy and enter the real registered state");
        Check(composition.States().Transition(1u, 0u), "Combat Leave back to chapter state");
        Check(composition.States().Transition(2u, 0u), "leave the active chapter state before shutdown");
        composition.UnbindScripts(scripts);
        Check(!scripts.HandoffBound(), "script handoff remained bound after explicit unbind");
        composition.Shutdown();
        Check(composition.IsShutdown() && !composition.CombatState().IsRegisteredCombatOwner(
                  composition.Combat().OwnerGeneration(), 3u),
              "shutdown did not unregister before owner retirement");
        Check(composition.Requests().AssignedRequest() == 0u,
              "state-owned request was not cleared after retirement");

        std::cout << "chapter Combat staged composition contract passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
