#include "core/combat/cold_owner.h"

#include "core/combat/combat_console_event_subscriptions.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_skill_system_owner.h"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
ChapterCombatColdOwner::ChapterCombatColdOwner(ChapterCombatSystemOwner& system,
    CombatSkillSystemOwner& skill, NativeScriptEventRouter& router,
    ICombatMatFxSessionServices& matfx, std::filesystem::path game_data,
    ConsoleDispatch dispatch)
    : system_(system), skill_(skill), router_(router), matfx_(matfx),
      game_data_(std::move(game_data)), dispatch_(std::move(dispatch)) {
    if (game_data_.empty() || !dispatch_)
        throw std::invalid_argument("Combat cold owner requires game data and console callback");
    console_ = system_.Memory().Allocate(252u);
}
ChapterCombatColdOwner::~ChapterCombatColdOwner() {
    UnsubscribeConsoleEvents();
    (void)system_.Memory().Free(console_);
}
void ChapterCombatColdOwner::WriteByte(std::uint32_t address, std::uint8_t value) {
    if (address != system_.Token() + 517u || value != 1u ||
        !matfx_.Ready() || matfx_.Owner() != system_.Token())
        throw std::logic_error("Combat cold commit requires the System MatFX session");
    system_.WriteByte(address, value);
}
void ChapterCombatColdOwner::LogInitialization(bool beginning) {
    if (beginning) std::clog << "Combat System initialization\n";
}
std::uint32_t ChapterCombatColdOwner::LogInitialized() {
    std::clog << "Combat System initialized\n";
    return 0u;
}
void ChapterCombatColdOwner::GetSkillSystem() { (void)skill_.Construct(); }
void ChapterCombatColdOwner::LoadTranslator(std::uint32_t translator, std::string_view path) {
    if (translator != system_.Token() + 380u || path != "gamedata\\database\\combatDb.db")
        throw std::invalid_argument("Combat translator owner or path mismatch");
    translations_.emplace(CombatTranslationCatalog::ReadFromGameData(game_data_));
}
std::uint32_t ChapterCombatColdOwner::GetConsole() { return console_; }
void ChapterCombatColdOwner::SubscribeConsoleEvents(std::uint32_t console) {
    if (console != console_) throw std::invalid_argument("foreign Combat console");
    UnsubscribeConsoleEvents();
    try {
        std::uint32_t index{};
        for (const auto& binding : CombatConsoleEventSubscriptions::Bindings()) {
            const auto key = router_.Key(binding.name);
            const auto handle = router_.Subscribe(key, binding.mode,
                [this, entry = binding.callback](std::uint32_t payload) {
                    // IDA 57B8D0 is empty; see docs/functions/0x570000.md.
                    if (entry != 0x57b8d0u) dispatch_(console_, entry, payload);
                });
            system_.Memory().WriteDword(console_ + 68u + 8u * index, handle);
            system_.Memory().WriteDword(console_ + 72u + 8u * index, key);
            ++index;
        }
    } catch (...) { UnsubscribeConsoleEvents(); throw; }
}
void ChapterCombatColdOwner::UnsubscribeConsoleEvents() noexcept {
    for (std::uint32_t i = 0; i != CombatConsoleEventSubscriptions::kBindingCount; ++i) {
        const auto slot = console_ + 68u + 8u * i;
        (void)router_.Unsubscribe(system_.Memory().ReadDword(slot));
        system_.Memory().WriteDword(slot, 0u);
        system_.Memory().WriteDword(slot + 4u, 0u);
    }
}
std::uint32_t ChapterCombatColdOwner::ConsoleSubscriptionCount() const noexcept {
    std::uint32_t count{};
    for (std::uint32_t i = 0; i != CombatConsoleEventSubscriptions::kBindingCount; ++i)
        if (router_.Contains(system_.Memory().ReadDword(console_ + 68u + 8u * i))) ++count;
    return count;
}
void ChapterCombatColdOwner::InitializeMatFx(std::uint32_t object) {
    if (object != system_.Token()) throw std::invalid_argument("foreign Combat MatFX owner");
    (void)matfx_.Initialize(object);
}
} // namespace pal4::portable
