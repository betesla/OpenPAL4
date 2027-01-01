#pragma once
#include "app/mods/wardrobe_panel.h"
#include "core/mods/mods.h"
#include <filesystem>
#include <optional>
#include <string>

namespace pal4::mods::wardrobe {
// Single game-thread owner; the host must serialize manager and panel writes
// to this runtime root. Does not read/modify ordinary game saves.
class SelectionTransaction final {
public:
 explicit SelectionTransaction(std::filesystem::path runtime);
 // Reopens the exact approved candidate revision and package signature; builds
 // a complete old-compatible immutable active revision before switching.
 // A second preview replaces the first but keeps the same rollback anchor.
 void Preview(const PanelEvent& event);
 void SetComponents(Json policy){components_=std::move(policy);}
 // Dispatch panel try_on/restore/close; call Save from the host's explicit
 // save button. Exceptions are propagated to the host UI for display.
 void Handle(const PanelEvent& event);
 // Keep the preview's active revision; does not write main save.
 void Save();
 // Restore the revision before the first preview (or no selection).
 void Cancel();
 // Explicitly clear selections. Closing without Save automatically Cancels.
 void Restore();
 void Close();
 bool Previewing() const noexcept {return previewing_;}
 const std::string& Revision() const noexcept {return current_;}
private:
 Json components_=Json::object();
 std::filesystem::path root_;
 std::optional<std::string> anchor_;
 std::string current_,candidates_;
 bool previewing_{};
};
}
