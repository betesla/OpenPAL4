#pragma once
#include <string>
#include <utility>
#include <vector>

namespace pal4::rmlui {
// Game-thread-only bridge. Values must come from the actual runtime/session,
// never the planned lock alone. No file access or process launch occurs here.
struct ModSettingsEntry {
    std::string id;
    std::string status; // e.g. loaded, disabled, failed, not_hit
    std::string reason;
};
struct ModSettingsSnapshot {
    bool runtimeKnown{};
    bool managerAvailable{};
    std::string activeLock;
    std::vector<ModSettingsEntry> entries;
};
inline ModSettingsSnapshot modSettingsSnapshot;
inline bool modManagerRequested{};
inline void SetModSettingsSnapshot(ModSettingsSnapshot value) { modSettingsSnapshot=std::move(value); }
inline bool TakeModManagerRequest() noexcept { return std::exchange(modManagerRequested,false); }
}
