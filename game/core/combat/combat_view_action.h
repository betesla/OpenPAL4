#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string_view>
#include <vector>

namespace pal4::portable {
// Values only. Source and target are actor registry tokens for this encounter,
// never queue handles, memory addresses or raw command payloads.
struct CombatViewAction {
    std::string_view kind, stage;
    std::uint32_t target{};
    explicit operator bool() const noexcept { return !kind.empty(); }
};

struct CombatFocusFrame {
    std::uint32_t encounter{}, phase{}, acting{}, command{}, selecting{}, selected{}, target{};
    std::string_view mode{"idle"}, kind{""}, stage{""};
    std::map<std::uint32_t,int> partyHp, enemyHp;
    std::map<std::uint32_t,std::uint32_t> roles;
    std::vector<std::uint32_t> partyOrder;
    std::set<std::uint32_t> wounded;
    bool valid{};

    [[nodiscard]] bool contains(std::uint32_t id) const {
        return id && (partyHp.contains(id) || enemyHp.contains(id));
    }

    // Oldest to newest. Reactions never steal acting ownership.
    void append(std::uint32_t owner, CombatViewAction action, bool injury) {
        if (!contains(owner)) return;
        if (injury) { wounded.insert(owner); return; }
        if (!action) return;
        acting=owner;
        target=contains(action.target) ? action.target : 0;
        kind=action.kind;
        stage=action.stage;
        mode="action";
    }
    void finish(std::uint32_t control, std::uint32_t source, std::uint32_t highlight) {
        command=partyHp.contains(control) ? control : 0;
        selecting=contains(source) ? source : 0;
        selected=selecting && contains(highlight) ? highlight : 0;
        if (!acting) {
            if (selecting) { acting=selecting; target=selected; mode="select"; }
            else if (!wounded.empty()) mode="reaction";
            else if (command) { acting=command; mode="command"; }
        }
        valid=true;
    }
};
} // namespace pal4::portable
