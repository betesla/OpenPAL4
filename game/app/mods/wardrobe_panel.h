#pragma once
#include "ui/game/draw_overlay_view.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <utility>

namespace pal4::mods::wardrobe {
struct PanelCandidate {
    std::string package,actor,digest,signer;
    std::vector<std::string> keys;
};
enum class PanelAction { none, try_on, save, restore, close, layer, remove_part };
struct PanelEvent {
    PanelAction action{PanelAction::none};
    // Exact immutable selection, not just an index. Host revalidates this
    // revision and identity against the already-authorized snapshot.
    std::string revision;
    PanelCandidate candidate;
};
class Panel final {
public:
    // Reads <runtime>/wardrobe/candidates.json and its bounded revision catalog.
    // On error leaves the previous candidate list intact and exposes Error().
    bool Load(const std::filesystem::path& runtime) noexcept;
    void Open() noexcept;
    void Close() noexcept;
    void CancelPointer() noexcept;
    bool Visible() const noexcept { return visible_; }
    const std::string& Error() const noexcept { return error_; }
    void SetError(std::string value) { error_=std::move(value); }
    const std::string& Revision() const noexcept { return revision_; }
    std::size_t Count() const noexcept { return candidates_.size(); }
    std::size_t Index() const noexcept { return index_; }
    const PanelCandidate* Current() const noexcept;
    // Call outside an in-progress overlay batch. Rendering and hit testing use
    // identical aspect-preserving 800x600 coordinates.
    void Draw(portable::DrawOverlayView& view) const;
    // Coordinates are physical pixels in the given viewport. Only a matching
    // pointer's release over the same button dispatches an event. While open,
    // all pointer events are consumed, including clicks outside the buttons.
    bool Pointer(std::uint64_t pointer,float x,float y,float width,float height,
                 bool down,bool up,PanelEvent& result);
private:
    std::vector<PanelCandidate> candidates_;
    std::string revision_,error_;
    std::size_t index_{};
    bool visible_{},pressed_{};
    std::uint64_t pointer_{};
    int button_{-1};
};
}
