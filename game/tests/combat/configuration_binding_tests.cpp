#include "core/combat/configuration_binding.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace pal4;
using namespace pal4::portable;

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

template<class F>
void Reject(F&& operation, const char* message) {
    bool rejected{};
    try { operation(); }
    catch (const std::logic_error&) { rejected = true; }
    Check(rejected, message);
}

class SystemTail final : public ICombatConfigurationState {
public:
    CombatConfigSnapshot snapshot{};
    unsigned applies{};

    std::uint32_t CombatSystem() override { return 0x2000u; }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address < 0x21b0u || address >= 0x21c4u || (address - 0x21b0u) % 4u)
            throw std::invalid_argument("foreign System configuration word");
        return snapshot.words[(address - 0x21b0u) / 4u];
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        if (address < 0x21f4u || address >= 0x21f7u)
            throw std::invalid_argument("foreign System configuration flag");
        return snapshot.flags[address - 0x21f4u];
    }
    CombatConfigText ReadTextProperty(std::uint32_t address) override {
        if (address < 0x21c4u || address >= 0x21f4u || (address - 0x21c4u) % 16u)
            throw std::invalid_argument("foreign System configuration text");
        return snapshot.texts[(address - 0x21c4u) / 16u];
    }
    void ApplyConfiguration(const CombatConfigSnapshot& value) override {
        snapshot = value;
        ++applies;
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

void PropertyWriteStaysLocalUntilRealOwnerBindsAndUnbindsSymmetrically() {
    NativeScriptCombatConfig configuration;
    ChapterCombatConfigurationBinding binding(configuration);
    Check(!binding.IsBound(), "configuration binding fabricated a System tail");

    binding.SetCombatProperty110(1u);
    Check(configuration.Snapshot().words[2] == 1u,
          "unbound property 110 did not stay in pending script configuration");

    SystemTail tail;
    binding.Bind(tail);
    Check(binding.IsBound() && tail.snapshot.words[2] == 1u && tail.applies == 1u,
          "binding did not seed the actual System owner from pending configuration");
    Reject([&] { binding.Bind(tail); }, "duplicate System tail binding was accepted");

    binding.SetCombatProperty110(4u);
    Check(tail.snapshot.words[2] == 4u && configuration.Snapshot().words[2] == 4u,
          "property 110 did not reach the bound System configuration owner");
    tail.snapshot.words[2] = 7u;

    SystemTail foreign;
    Reject([&] { binding.Unbind(foreign); }, "foreign System tail retired the active binding");
    Check(binding.IsBound(), "foreign unbind disturbed the active System tail");
    binding.Unbind(tail);
    Check(!binding.IsBound() && configuration.Snapshot().words[2] == 7u,
          "unbinding did not preserve the live System configuration snapshot");
}
}

int main() {
    try {
        PropertyWriteStaysLocalUntilRealOwnerBindsAndUnbindsSymmetrically();
        std::cout << "chapter Combat configuration tail binding passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
