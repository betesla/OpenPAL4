#include "core/characters/party_magic_query.h"
#include "core/characters/player.h"
#include "core/scripting/script_party_magic_query.h"

#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
namespace {
// Logical handles encode the original offsets but never contain host pointers.
class RosterQuery final : public pal4::IScriptPartyMagicQueryRuntime {
    static constexpr std::uint32_t manager=0x1000u,first=0x10000u,stride=0x1000u;
    const PlayerRoster& players_;
    static std::size_t Index(std::uint32_t address,std::uint32_t offset){
        if(address<first+offset || (address-first-offset)%stride || (address-first-offset)/stride>=4u)
            throw std::invalid_argument("foreign party magic query handle");
        return (address-first-offset)/stride;
    }
public:
    explicit RosterQuery(const PlayerRoster& players):players_(players){
        if(!players.Prepared())throw std::logic_error("party magic query requires prepared players");
    }
    std::uint32_t PlayerManager() override{return manager;}
    std::uint32_t PlayerByIndex(std::uint32_t owner,std::uint32_t index) override{
        if(owner!=manager || index>=players_.Slots().size())throw std::invalid_argument("invalid party magic player index");
        return first+index*stride;
    }
    std::uint32_t ReadWord(std::uint32_t address) override{
        return players_.Slots()[Index(address,0xb08u)].inventory_enabled?1u:0u;
    }
    bool HasAnyValues(std::uint32_t collection) override{
        const auto& groups=players_.Slots()[Index(collection,0x938u)].combat_source.Collections().indexed;
        return std::any_of(groups.begin(),groups.end(),[](const auto& values){return !values.empty();});
    }
};
}
bool PartyHasMasteredMagic(const PlayerRoster& players){
    RosterQuery runtime(players);
    return pal4::ScriptPartyMagicQuery::AnyMastered(runtime);
}
}
