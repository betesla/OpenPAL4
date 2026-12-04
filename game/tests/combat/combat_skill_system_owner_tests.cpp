#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_system_cold_runtime.h"

#include "core/combat/combat_translation_catalog.h"
#include "core/resources/original_database.h"
#include "core/base/random_number_generator.h"
#include "core/combat/skill_system_event_registry.h"

#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace pal4;
using namespace pal4::portable;

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F>
void Reject(F&& operation, const char* message) {
    bool rejected{};
    try { operation(); }
    catch (const std::logic_error&) { rejected = true; }
    Check(rejected, message);
}

class TempDirectory final {
public:
    explicit TempDirectory(std::filesystem::path path) : path_(std::move(path)) {
        Check(std::filesystem::create_directory(path_), "temporary output directory creation");
    }
    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return path_; }
private:
    std::filesystem::path path_;
};

class ColdPlatform final : public ICombatSystemColdRuntime {
public:
    unsigned skill_system_calls{};
    void WriteByte(std::uint32_t, std::uint8_t) override {}
    void LogInitialization(bool) override {}
    std::uint32_t LogInitialized() override { return 0u; }
    void GetSkillSystem() override { ++skill_system_calls; }
    void LoadTranslator(std::uint32_t, std::string_view) override {}
    std::uint32_t GetConsole() override { return 0u; }
    void SubscribeConsoleEvents(std::uint32_t) override {}
    void InitializeMatFx(std::uint32_t) override {}
};

OriginalCombatData SyntheticCombatData() {
    OriginalCombatData data;
    OriginalCombatRecord record;
    for (const auto* name : {"ID", "TYPE", "TRIGER", "FUNCTION",
                             "ATTACHED_SKILL", "MUTEX_ID", "STATUS_ID"})
        record.fields.emplace(name, 0u);
    record.fields.emplace("EXIST_TIME", 0xffffffffu);
    for (const auto* name : {"EF", "BIND", "EF1", "BIND1"})
        record.fields.emplace(name, std::string{});
    for (unsigned i = 1u; i <= 9u; ++i)
        record.fields.emplace("SKILL_PARAM_" + std::to_string(i), 0.0f);
    record.fields["ID"] = 9000u;
    data.skills.emplace(9000, std::move(record));
    return data;
}

void ConstructSharedSkillSystemAndOriginalCatalog(const OriginalCombatData& data,
                                                   std::size_t expected_skill_count,
                                                   std::optional<std::int32_t> required_skill = {}) {
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto output = std::filesystem::temp_directory_path() /
        ("pal4-combat-skill-system-" + std::to_string(suffix));
    TempDirectory directory(output);

    RandomNumberGenerator random;
    constexpr std::uint32_t kSeed = 0x12345678u;
    CombatSkillSystemOwner owner(data, random, directory.Path(), [] { return kSeed; });
    Reject([&] { (void)owner.SkillSystemAddress(); },
           "unconstructed SkillSystem exposed an address");
    ColdPlatform cold_platform;
    CombatSystemColdRuntimeAdapter cold(0x1000u, directory.Path(), cold_platform, &owner);
    cold.GetSkillSystem();
    const auto system = owner.SkillSystemAddress();
    cold.GetSkillSystem();
    Check(system && system == owner.SkillSystemAddress() && owner.IsConstructed(),
          "shared SkillSystem lifecycle did not produce an initialized owner");
    Check(cold_platform.skill_system_calls == 0u && owner.Construct() == system,
          "cold GetSkillSystem did not resolve the registered singleton instance");
    Check(owner.Seed() == kSeed && owner.SkillCount() == expected_skill_count,
          "original RNG seed or Skill record catalog count");
    Check(owner.FindSkill(data.skills.begin()->first) != 0u &&
              owner.FindSkill(std::numeric_limits<std::int32_t>::max()) == 0u,
          "shared SkillDataLookup did not resolve the original sorted Skill catalog");
    if (required_skill)
        Check(owner.FindSkill(*required_skill) != 0u,
              "portable Skill catalog did not resolve the required original record");
    Check(owner.FindCallback(9000) == 0x57fd80u &&
              owner.FindCallback(9136) == 0x581430u,
          "shared SkillSystem callback vector did not preserve original callback IDs");
    const auto callback_vector = owner.CallbackVector();
    const auto& callback_source = SkillSystemEventRegistry::Entries();
    Check(callback_vector.size() == callback_source.size(),
          "SkillSystem callback vector size changed");
    for (std::size_t i = 0u; i < callback_source.size(); ++i)
        Check(callback_vector[i] == std::pair{
                  std::bit_cast<std::int32_t>(callback_source[i].id),
                  callback_source[i].callback},
              "SkillSystem callback vector sort order or callback token changed");
    Check(owner.PropertyEventCount() == 77u && owner.PropertyEvent(1u) != 0u &&
              owner.PropertyEvent(78u) == 0xffffffffu,
          "Combat property events did not retain their original table and sentinel");

    RandomNumberGenerator expected;
    expected.Seed(kSeed);
    for (unsigned i = 0u; i < 16u; ++i)
        Check(random.Next() == expected.Next(),
              "SkillSystem did not preserve the shared original RNG sequence");
    {
        std::ifstream log(output / "CombatNSkill.log", std::ios::binary);
        const std::string log_bytes((std::istreambuf_iterator<char>(log)), {});
        Check(log.is_open() && log_bytes.find("Pal4 CombatSystem - Event log") != std::string::npos,
              "original SkillSystem logger did not flush its startup banner");
    }

    owner.Destroy();
    Check(!owner.IsConstructed() && owner.PropertyEventCount() == 0u,
          "destroyed SkillSystem remained available");
    Reject([&] { (void)owner.SkillSystemAddress(); },
           "destroyed SkillSystem exposed a stale address");

    const auto reconstructed = owner.Construct();
    Check(reconstructed != 0u && reconstructed != system && owner.PropertyEventCount() == 77u,
          "SkillSystem reconstruction did not reuse its stable owner and guarded event table");
    owner.Destroy();
}

void OriginalDatabasePathLoadsCombatDbAndSkillRows(const std::filesystem::path& game_data) {
    const auto translations = CombatTranslationCatalog::ReadFromGameData(game_data);
    Check(translations.Size() == 229u,
          "original combatDb.db CombatTranslation catalog count");
    const auto database = ReadOriginalDatabasePackage(game_data);
    const auto combat = ReadOriginalCombatData(database);
    Check(combat.skills.contains(7679), "original Skill record 7679 is absent");
    ConstructSharedSkillSystemAndOriginalCatalog(combat, combat.skills.size(), 7679);

    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    TempDirectory directory(std::filesystem::temp_directory_path() /
        ("pal4-combat-skill-singleton-cold-" + std::to_string(suffix)));
    RandomNumberGenerator random;
    CombatSkillSystemOwner owner(combat, random, directory.Path(), [] { return 0x1234u; });
    ColdPlatform platform;
    CombatSystemColdRuntimeAdapter cold(0x1000u, game_data, platform, &owner);
    (void)CombatSystemSession::Initialize(0x1000u, cold);
    Check(owner.IsConstructed() && owner.SkillSystemAddress() != 0u &&
              platform.skill_system_calls == 0u,
          "shared cold initializer did not resolve the owned SkillSystem singleton twice");
    owner.Destroy();
    Check(!owner.IsConstructed(),
          "shared singleton cleanup callback did not retire the cold SkillSystem owner");
}
}

int main(int argc, char** argv) {
    try {
        Check(argc == 1 || argc == 2, "expected no arguments or original gamedata path");
        const auto synthetic = SyntheticCombatData();
        ConstructSharedSkillSystemAndOriginalCatalog(synthetic, 1u);
        if (argc == 2) OriginalDatabasePathLoadsCombatDbAndSkillRows(argv[1]);
        std::cout << "portable Combat SkillSystem owner passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
