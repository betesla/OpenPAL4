#pragma once

namespace pal4::portable {
class PlayerRoster;

// The roster and its saved Scene Player owners must already be prepared.
[[nodiscard]] bool PartyHasMasteredMagic(const PlayerRoster& players);
}
