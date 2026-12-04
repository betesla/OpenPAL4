#include "core/combat/system_owner.h"
#include "core/combat/configuration_binding.h"

#include <bit>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
static void Check(bool value) { if (!value) throw std::runtime_error("Combat System owner check failed"); }

int main() {
    try {
        ChapterCombatSystemOwner system;
        auto& memory = system.Memory();
        const auto id = system.Token();
        Check(id && system.Frame().result == 3u && system.Frame().phase == 7u);
        Check(memory.ReadDword(id + 504u) == 3u && memory.ReadDword(id + 508u) == 7u);
        system.Frame().phase = 4u;
        Check(memory.ReadDword(id + 508u) == 4u);
        memory.WriteDword(id + 512u, std::bit_cast<std::uint32_t>(2.5f));
        Check(system.Frame().elapsed == 2.5f);
        memory.WriteDword(id + 68u, 0x1234u);
        Check(system.ReadWord(id + 68u) == 0x1234u);

        NativeScriptCombatConfig config;
        ChapterCombatConfigurationBinding binding(config);
        binding.Bind(system);
        (void)ScriptCombatConfig::Configure(1u, 9u, 12u, 2u, config);
        Check(memory.ReadDword(id + 432u) == 9u && memory.ReadByte(id + 501u) == 1u);
        system.InitializeRequest(3u);
        Check(system.Frame().inactive == 3u && system.Frame().phase == 7u && system.Frame().result == 1u);
        Check(memory.ReadByte(id + 519u) == 1u && memory.ReadByte(id + 501u) == 1u);
        memory.WriteByte(id + 502u, 0u);
        system.InitializeRequest(0u);
        Check(memory.ReadByte(id + 519u) == 1u && memory.ReadByte(id + 501u) == 0u);
        system.SetText(CombatConfigTextSlot::bgm,"first");
        system.SetText(CombatConfigTextSlot::camera,"second");
        system.SetText(CombatConfigTextSlot::ground_camera,"third");
        system.ResetConfigurationTail();
        const auto reset=system.Snapshot();
        Check(reset.words==std::array<std::uint32_t,5>{0,0,0,0,1} &&
              reset.flags==std::array<std::uint8_t,3>{1,0,0} &&
              reset.texts[0].value.empty() && reset.texts[1].value.empty() && reset.texts[2].value.empty());
        binding.Unbind(system);
        Check(config.Snapshot().flags[1] == 0u);
        std::cout << "chapter Combat System owner passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
