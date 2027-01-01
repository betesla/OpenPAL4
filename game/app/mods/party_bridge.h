#pragma once
#include <cstdint>
#include <string_view>
#include <string>
#include <functional>
#include <vector>
namespace pal4::mods {
// Game-thread generation activation. Rethrows on failure after clearing the overlay.
void RefreshParty();
bool DispatchPartyEvent(std::string_view event, std::int32_t value) noexcept;
void CommitPartyProgress();
struct PartyCharacter;
void SettleParty(const std::vector<PartyCharacter>& snapshot,const std::function<void()>& onVictory={});
std::string PartyCatalog();
std::string PartyRequest(std::string_view owner,std::string_view request);
class Party;
const Party& PartyDefaults();
struct PartyPort {
    std::function<void()> flush;
    std::function<std::string(std::string_view,std::string_view)> request;
};
inline thread_local PartyPort* partyPort{};
}
