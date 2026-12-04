#include "core/combat/prepare_settings.h"

#include "core/scripting/native_script_combat_config.h"
#include "core/combat/configuration_binding.h"
#include "core/combat/scripts.h"

#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace pal4;
using namespace pal4::portable;

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

template<class F>
void Reject(F&& action, const char* message) {
    bool rejected{};
    try { action(); }
    catch (const std::logic_error&) { rejected = true; }
    Check(rejected, message);
}

class LiveConfiguration final : public ICombatConfigurationState {
public:
    CombatConfigSnapshot snapshot{};
    static constexpr std::uint32_t kSystem = 0x2000u;

    std::uint32_t CombatSystem() override { return kSystem; }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address < kSystem + 432u || address >= kSystem + 452u ||
            (address - kSystem - 432u) % 4u)
            throw std::invalid_argument("foreign Combat configuration word");
        return snapshot.words[(address - kSystem - 432u) / 4u];
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        if (address < kSystem + 500u || address >= kSystem + 503u)
            throw std::invalid_argument("foreign Combat configuration flag");
        return snapshot.flags[address - kSystem - 500u];
    }
    CombatConfigText ReadTextProperty(std::uint32_t address) override {
        for (std::uint32_t i = 0; i < snapshot.texts.size(); ++i) {
            if (address == kSystem + 452u + i * 16u)
                return snapshot.texts[i];
        }
        throw std::invalid_argument("foreign Combat configuration text");
    }
    void ApplyConfiguration(const CombatConfigSnapshot& value) override {
        snapshot = value;
    }
    std::uint32_t ReleaseText(CombatConfigText& text, std::uint32_t) noexcept override {
        text.value.clear();
        return 0u;
    }
    void SetText(CombatConfigTextSlot slot, std::string_view value) override {
        snapshot.texts[static_cast<std::size_t>(slot)].value.assign(value);
    }
    CombatConfigSnapshot Snapshot() const override { return snapshot; }
};

void LiveTextViewsMapToCurrentScriptConfiguration() {
    std::ostringstream trace;
    ChapterCombatScripts scripts(trace);
    auto* configuration = dynamic_cast<NativeScriptCombatConfig*>(
        &scripts.Configuration());
    Check(configuration != nullptr, "ChapterCombatScripts lost its configuration owner");
    ChapterCombatConfigurationBinding binding(*configuration);
    ChapterCombatPrepareSettings settings(scripts, binding);

    Check(!settings.Available(), "unbound script configuration advertised live settings");
    Reject([&] { (void)settings.ReadWord(476u); },
           "unbound combat prepare settings were readable");

    LiveConfiguration live;
    live.snapshot.texts[1].marker = 0u;
    live.snapshot.texts[2].marker = 0u;
    binding.Bind(live);
    Check(settings.Available(), "bound live configuration was unavailable");

    const ScriptCall camera{95, 0, {std::string("CA7")}};
    const ScriptCall ground{218, 0, {std::string("CA12")}};
    (void)scripts.Invoke({{1, 1}, camera});
    (void)scripts.Invoke({{1, 2}, ground});

    const auto camera_name = settings.ReadWord(472u);
    const auto ground_name = settings.ReadWord(488u);
    Check(camera_name != 0u && ground_name != 0u,
          "nonempty text did not publish a logical pointer token");
    Check(settings.ReadWord(476u) == 3u && settings.ReadWord(492u) == 4u,
          "prepare lengths did not match the original text views");
    Check(settings.ResolveEffectName(camera_name) == std::optional<std::string>("CA7") &&
          settings.ResolveEffectName(ground_name) == std::optional<std::string>("CA12"),
          "prepare name tokens did not resolve through current script configuration");
    Check(live.snapshot.texts[1].marker == 0u && live.snapshot.texts[2].marker == 0u,
          "script text assignment unexpectedly changed the record markers");
    Check(!settings.ResolveEffectName(0x12345678u),
          "foreign logical text token resolved as a Combat setting");
    Reject([&] { (void)settings.ReadWord(468u); },
           "text-record marker was exposed as a prepare word");

    binding.Unbind(live);
    Check(!settings.Available(), "unbound live tail remained available");
    Reject([&] { (void)settings.ReadWord(492u); },
           "retired live configuration remained readable");
}
}

int main() {
    try {
        LiveTextViewsMapToCurrentScriptConfiguration();
        std::cout << "Chapter Combat prepare settings map live text pointer/length views passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
