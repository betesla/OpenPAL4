#pragma once
#include <cstdint>
#include <iosfwd>

namespace pal4::mods {
// Owned by the player, not the portable resolver or command-line provider.
class ActorFxSession {
    std::ostream& trace_;
    std::uint64_t revision_;
public:
    explicit ActorFxSession(std::ostream& trace);
    ~ActorFxSession();
    ActorFxSession(const ActorFxSession&) = delete;
    ActorFxSession& operator=(const ActorFxSession&) = delete;
    void Sync();
};
}
