#include "core/session/game_data_state.h"
#include "core/session/game_clock.h"
#include "core/saves/settings.h"
#include "core/session/system_ui.h"
#include "core/scripting/tutorial.h"
#include <bit>
#include <stdexcept>
namespace pal4::portable {
GameDataSaveState CaptureGameDataState(GameDataStateOwners owners,std::uint32_t portrait_timer_duration) {
    for(unsigned i=0;i<47;++i)owners.entries.Set(i<5?i+21:i+22,std::bit_cast<std::uint32_t>(owners.globals[i+1]));
    owners.entries.Set(69,owners.pet_show);owners.entries.Set(70,portrait_timer_duration);
    GameDataSaveState state;state.elapsed_time=owners.clock.Elapsed()+owners.clock.Offset();
    state.mvar=std::bit_cast<std::uint32_t>(owners.globals[0]);state.movie_flags=owners.settings.movie_flags;
    for(unsigned i=0;i<71;++i) {
        const auto value=owners.entries.Get(i);
        if(!value)throw std::logic_error("GameData save entry is not initialized: "+std::to_string(i));
        state.entries[i]=*value;
    }
    state.tutorial_words=owners.tutorial.SeenWords();return state;
}
void RestoreGameDataState(const GameDataSaveState& state,GameDataStateOwners owners) {
    // Check lifetime before mutating the other owners. This never silently
    // discards a live bytecode wait or invokes a script continuation.
    owners.tutorial.RestoreSeenWords(state.tutorial_words);
    owners.entries.InitializeCoreDefaults();
    for(unsigned i=0;i<71;++i)owners.entries.Set(i,state.entries[i]);
    owners.clock.Restore(state.elapsed_time);
    owners.globals[0]=std::bit_cast<std::int32_t>(state.mvar);
    for(unsigned i=0;i<47;++i)owners.globals[i+1]=std::bit_cast<std::int32_t>(state.entries[i<5?i+21:i+22]);
    owners.settings.movie_flags|=state.movie_flags;
    owners.pet_show=state.entries[69];
}
} // namespace pal4::portable
