#include "core/combat/cold_owner.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"

#include <filesystem>
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
static void Check(bool condition) { if (!condition) throw std::runtime_error("Combat cold owner check failed"); }
struct MatFx final : ICombatMatFxSessionServices {
    ChapterCombatSystemOwner& system;
    bool ready{};
    explicit MatFx(ChapterCombatSystemOwner& s) : system(s) {}
    void PrepareScripts() override {}
    void ExecuteScript(std::string_view path) override { Check(path == CombatMatFxSession::kOriginalEffectPath); ready = true; }
    void CleanupScripts() override {}
    std::uint32_t SetupCombatCamera(std::uint32_t owner) override { Check(owner == system.Token()); return 1u; }
    void WriteWord(std::uint32_t address, std::uint32_t value) override { system.Memory().WriteDword(address, value); }
    bool EffectReady() const noexcept override { return ready; }
    void ResetEffect() override { ready = false; }
};
struct TempDirectory {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("pal4-chapter-cold-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDirectory() { Check(std::filesystem::create_directory(path)); }
    ~TempDirectory() { std::error_code error; std::filesystem::remove_all(path, error); }
};
static OriginalCombatData SyntheticData() {
    OriginalCombatData data;
    OriginalCombatRecord record;
    for (const auto* name : {"ID", "TYPE", "TRIGER", "FUNCTION", "ATTACHED_SKILL", "MUTEX_ID", "STATUS_ID"})
        record.fields.emplace(name, 0u);
    record.fields.emplace("EXIST_TIME", 0xffffffffu);
    for (const auto* name : {"EF", "BIND", "EF1", "BIND1"}) record.fields.emplace(name, std::string{});
    for (unsigned i = 1u; i <= 9u; ++i) record.fields.emplace("SKILL_PARAM_" + std::to_string(i), 0.0f);
    record.fields["ID"] = 9000u;
    data.skills.emplace(9000, std::move(record));
    return data;
}
int main(int argc, char** argv) {
    try {
        if (argc != 1 && (argc != 3 || std::string_view(argv[1]) != "--original-gamedata"))
            throw std::invalid_argument("expected --original-gamedata PATH or no arguments");
        const auto original = argc == 3;
        const auto game_data = original ? std::filesystem::path(argv[2]) : std::filesystem::temp_directory_path();
        TempDirectory output;
        ChapterCombatSystemOwner system;
        const auto data = original ? ReadOriginalCombatData(ReadOriginalDatabasePackage(game_data)) : SyntheticData();
        RandomNumberGenerator random;
        CombatSkillSystemOwner skill(data, random, output.path, [] { return 0x1234u; });
        NativeScriptEventRouter router;
        MatFx matfx(system);
        std::uint32_t entry{}, payload{};
        {
            ChapterCombatColdOwner cold(system, skill, router, matfx,
                game_data,
                [&](std::uint32_t console, std::uint32_t e, std::uint32_t p) {
                    Check(console == cold.GetConsole()); entry = e; payload = p;
                });
            bool rejected{};
            try { cold.WriteByte(system.Token() + 517u, 1u); }
            catch (const std::logic_error&) { rejected = true; }
            Check(rejected && system.ReadByte(system.Token() + 517u) == 0u);
            cold.SubscribeConsoleEvents(cold.GetConsole());
            Check(cold.ConsoleSubscriptionCount() == 23u && router.SubscriptionCount() == 23u);
            (void)router.Dispatch("ae_attack_missed", 42u);
            Check(entry == 0x540020u && payload == 42u);
            (void)router.Dispatch("ae_physical_attack", 43u);
            Check(entry == 0x540020u && payload == 42u);
            cold.SubscribeConsoleEvents(cold.GetConsole());
            Check(router.SubscriptionCount() == 23u);
            system.Memory().WriteDword(system.Token() + 68u, 42u);
            if (original) {
                (void)CombatSystemSession::Initialize(system.Token(), cold);
                Check(cold.TranslatorLoaded());
            } else {
                cold.GetSkillSystem();
                const auto skill_token = skill.SkillSystemAddress();
                cold.GetSkillSystem();
                Check(skill.SkillSystemAddress() == skill_token);
                cold.InitializeMatFx(system.Token());
                cold.WriteByte(system.Token() + 517u, 1u);
            }
            Check(skill.IsConstructed() && skill.SkillCount() == data.skills.size());
            Check(cold.MatFxReady() && system.Memory().ReadDword(system.Token() + 68u) == 0u &&
                  system.Frame().cold_initialized == 1u);
        }
        Check(router.SubscriptionCount() == 0u && !matfx.ready);
        std::cout << "chapter Combat cold owner passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
