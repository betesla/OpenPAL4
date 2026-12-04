#include "core/combat/combat_matfx_session.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

struct Backend final : pal4::portable::ICombatMatFxSessionServices {
    std::vector<std::string> calls;
    bool effect{};
    bool fail_execute{};

    void PrepareScripts() override { calls.emplace_back("prepare"); }
    void ExecuteScript(std::string_view path) override {
        Check(path == pal4::portable::CombatMatFxSession::kOriginalEffectPath,
              "the original MatFX script path is required");
        calls.emplace_back("execute");
        if (fail_execute) throw std::runtime_error("effect compilation failed");
        effect = true;
    }
    void CleanupScripts() override { calls.emplace_back("cleanup"); }
    std::uint32_t SetupCombatCamera(std::uint32_t owner) override {
        Check(owner == 0x1000u, "the real combat owner configures its camera");
        calls.emplace_back("camera");
        return 1u;
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        Check(address == 0x1044u && value == 0u,
              "the original owner+68 tail is cleared after camera setup");
        calls.emplace_back("owner+68");
    }
    bool EffectReady() const noexcept override { return effect; }
    void ResetEffect() override { calls.emplace_back("reset"); effect = false; }
};

struct Cold final : pal4::ICombatSystemColdRuntime {
    std::vector<std::string> calls;
    bool committed{};
    void WriteByte(std::uint32_t address, std::uint8_t value) override {
        Check(address == 0x1000u + 517u && value == 1u,
              "the shared cold initializer commits the expected flag");
        calls.emplace_back("commit"); committed = true;
    }
    void LogInitialization(bool beginning) override {
        calls.emplace_back(beginning ? "log-begin" : "log-end");
    }
    std::uint32_t LogInitialized() override { calls.emplace_back("log-done"); return 0u; }
    void GetSkillSystem() override { calls.emplace_back("skills"); }
    void LoadTranslator(std::uint32_t address, std::string_view path) override {
        Check(address == 0x1000u + 380u &&
              path == "gamedata\\database\\combatDb.db",
              "the shared cold initializer loads the original combat DB");
        calls.emplace_back("translator");
    }
    std::uint32_t GetConsole() override { calls.emplace_back("console"); return 0x7000u; }
    void SubscribeConsoleEvents(std::uint32_t console) override {
        Check(console == 0x7000u, "the actual console is subscribed");
        calls.emplace_back("subscribe");
    }
    void InitializeMatFx(std::uint32_t) override {
        throw std::logic_error("MatFX must pass through the session owner");
    }
};

void UsesTheOriginalColdContract() {
    Backend backend;
    Cold platform;
    pal4::portable::CombatMatFxSession matfx(backend);
    pal4::portable::CombatMatFxColdRuntimeAdapter cold(0x1000u, platform, matfx);

    Check(pal4::CombatSystemSession::Initialize(0x1000u, cold) == 0u,
          "shared cold initializer result is forwarded");
    Check(matfx.Ready() && matfx.Owner() == 0x1000u && platform.committed,
          "cold state only commits with the loaded MatFX session");
    Check(backend.calls == std::vector<std::string>({
              "prepare", "execute", "cleanup", "camera", "owner+68"}),
          "original MatFX script/camera/tail sequence is preserved");
    Check(platform.calls == std::vector<std::string>({
              "log-begin", "skills", "translator", "console", "subscribe",
              "skills", "log-done", "commit"}),
          "combat cold initialization retains its surrounding call order");

    matfx.Reset();
    Check(!matfx.Ready() && !backend.effect && backend.calls.back() == "reset",
          "reset releases the backend-owned effect");
}

void FailedLoadNeverCommitsColdState() {
    Backend backend;
    backend.fail_execute = true;
    Cold platform;
    pal4::portable::CombatMatFxSession matfx(backend);
    pal4::portable::CombatMatFxColdRuntimeAdapter cold(0x1000u, platform, matfx);

    bool rejected{};
    try { (void)pal4::CombatSystemSession::Initialize(0x1000u, cold); }
    catch (const std::runtime_error&) { rejected = true; }
    Check(rejected && !matfx.Ready() && !platform.committed && !backend.effect,
          "a failed original effect load cannot fake cold readiness");
    Check(backend.calls == std::vector<std::string>({
              "prepare", "execute", "cleanup", "reset"}),
          "failed loads close the script scope and retire the partial effect session");
}

void RejectsForeignOwnerAndDuplicateSession() {
    Backend backend;
    Cold platform;
    pal4::portable::CombatMatFxSession matfx(backend);
    pal4::portable::CombatMatFxColdRuntimeAdapter cold(0x1000u, platform, matfx);
    bool invalid_owner{};
    try { (void)matfx.Initialize(0u); }
    catch (const std::invalid_argument&) { invalid_owner = true; }
    Check(invalid_owner, "zero is not a combat owner");

    bool premature_commit{};
    try { cold.WriteByte(0x1000u + 517u, 1u); }
    catch (const std::logic_error&) { premature_commit = true; }
    Check(premature_commit && !platform.committed,
          "the cold flag cannot commit before the MatFX session is live");

    bool foreign_matfx_owner{};
    try { cold.InitializeMatFx(0x2000u); }
    catch (const std::invalid_argument&) { foreign_matfx_owner = true; }
    Check(foreign_matfx_owner, "a cold owner cannot boot another system's MatFX");

    (void)matfx.Initialize(0x1000u);
    bool duplicate{};
    try { (void)matfx.Initialize(0x1000u); }
    catch (const std::logic_error&) { duplicate = true; }
    Check(duplicate, "one session cannot load the effect twice");
    matfx.Reset();
}
} // namespace

int main() {
    try {
        UsesTheOriginalColdContract();
        FailedLoadNeverCommitsColdState();
        RejectsForeignOwnerAndDuplicateSession();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
