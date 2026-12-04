#include "core/combat/combat_runtime_owner.h"
#include "core/combat/combat_start_owner.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

struct Services final : pal4::ICombatSystemColdRuntime,
                        pal4::ICombatSystemStartServices,
                        pal4::ICombatSceneServices,
                        pal4::ICombatSceneFrameRuntime,
                        pal4::ICombatSystemFrameRenderer,
                        pal4::ICombatSceneUpdateServices,
                        pal4::portable::ICombatStateReadiness {
    static constexpr std::uint32_t owner = 0x2000u;
    static constexpr std::uint64_t generation = 0x12345678u;
    bool registered{true};
    bool cold{true};

    void WriteByte(std::uint32_t, std::uint8_t) override {}
    void LogInitialization(bool) override {}
    std::uint32_t LogInitialized() override { return 0u; }
    void GetSkillSystem() override {}
    void LoadTranslator(std::uint32_t, std::string_view) override {}
    std::uint32_t GetConsole() override { return 1u; }
    void SubscribeConsoleEvents(std::uint32_t) override {}
    void InitializeMatFx(std::uint32_t) override {}

    void InitializeRequest(std::uint32_t) override {}
    std::int32_t ConfigChildCount(std::uint32_t) override { return 1; }
    std::optional<std::string> FindAttributeString(
        std::uint32_t, std::string_view key) override {
        if (key == "CombatScene") return "combatWorld";
        if (key == "CombatArea") return "M01";
        return std::nullopt;
    }
    std::int32_t GetConfigInt(std::uint32_t, std::string_view,
                              std::int32_t fallback) override { return fallback; }
    bool ColdInitialized() override { return cold; }
    void InitializeCold() override { throw std::logic_error("unexpected cold init"); }
    void ResetCollections() override {}
    void ClearRosters() override {}
    void ResetConsole() override {}
    bool Inactive() override { return false; }
    void LoadWorld(std::string_view scene, std::string_view area) override {
        Check(scene == "combatWorld" && area == "M01", "original request reached world loader");
    }
    void InitializeGameManager() override {}
    void ShowUi() override {}
    void CreateMonsters(std::uint32_t, std::int32_t) override {}
    void CreatePlayers() override {}
    bool HasPlayers() override { return true; }
    bool CommitReady(std::int32_t) override { return true; }

    void EnableUi() override {}
    void HideConsole() override {}
    void HideScenarioDialog() override {}
    void CloseHint() override {}
    std::uint32_t GameFlag(std::uint32_t) override { return 0u; }
    void SetGameFlag(std::uint32_t, std::uint32_t) override {}
    std::uint32_t SavedFlag(std::uint32_t) override { return 0u; }
    void SetSavedFlag(std::uint32_t, std::uint32_t) override {}
    void AssignRequest(std::uint32_t) override {}
    void SetupCamera() override {}
    bool ForceNormal() override { return true; }
    std::uint32_t ChoiceMode() override { return 0u; }
    void SetWaitingState() override {}
    void ShowChoice() override {}
    void ActivateCamera(bool) override {}
    std::uint8_t BeginCombat(std::uint32_t) override { return 1u; }
    void CloseCombatUi() override {}

    std::uint32_t ReadWord(std::uint32_t) override { return 0u; }
    std::uint32_t CombatSystem() override { return owner; }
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

    void ValidateRegisteredCombatOwner(
        pal4::portable::CombatStateOwnerGeneration value,
        std::uint32_t state) const override {
        if (!registered || value != generation || state != 3u)
            throw std::logic_error("unregistered Combat owner");
    }
    bool IsRegisteredCombatOwner(
        pal4::portable::CombatStateOwnerGeneration value,
        std::uint32_t state) const override {
        return registered && value == generation && state == 3u;
    }
};

struct Session final : pal4::portable::ICombatStartSessionLifecycle {
    unsigned calls{};
    bool fail_first{true};
    bool bound{};
    void BindWorldResources(
        const pal4::portable::CombatWorldResources::Lease& lease) override {
        Check(!bound && lease.Area() == "M01", "CombatWorld lease handoff differs");
        bound = true;
    }
    void ClearWorldResources() override { bound = false; }
    void RetireAfterLeave() override {
        ++calls;
        if (fail_first) {
            fail_first = false;
            throw std::logic_error("controlled actor borrow rejection");
        }
    }
};

void LeaveRetirementPrecedesWorldLeaseRelease(const std::filesystem::path& game_data) {
    Services services;
    Session session;
    pal4::portable::CombatRuntimeOwner owner(
        Services::owner, Services::generation, game_data, services, services,
        services, services, services, services, services,
        [] { return 11u; }, &session);

    Check(owner.Enter(Services::generation, 1u, 0x5000u), "Combat Entry failed");
    auto borrowed = owner.BorrowWorld();
    bool rejected{};
    try { owner.Leave(Services::generation, 1u); }
    catch (const std::logic_error&) { rejected = true; }
    Check(rejected && session.calls == 1u && owner.WorldLoaded(),
          "failed actor retirement released the CombatWorld lease");

    rejected = false;
    try { owner.ReleaseWorldResources(); }
    catch (const std::logic_error&) { rejected = true; }
    Check(rejected && session.calls == 2u && owner.WorldLoaded(),
          "outstanding render borrow was not retained for retry");

    borrowed = {};
    owner.ReleaseWorldResources();
    Check(session.calls == 3u && !session.bound && !owner.WorldLoaded(),
          "release retry did not retire owners before clearing CombatWorld");

    services.registered = false;
    owner.Retire(Services::generation);
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("expected original gamedata directory");
        LeaveRetirementPrecedesWorldLeaseRelease(argv[1]);
        std::cout << "Combat Start lifecycle hook passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
