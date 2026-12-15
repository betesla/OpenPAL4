#pragma once

#include "ui/game/role_selector_view.h"

#include <array>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace pal4::portable { struct ChapterHost; }

namespace pal4::sdl_game {

// Original RoleSelectorWindow presentation for inventory item targets.
// The callback receives the canonical PlayerRoster slot, not a display index.
class RmlPropertyTargets final {
public:
    using Selection = std::function<void(unsigned)>;

    RmlPropertyTargets(portable::ChapterHost& host,
                       std::shared_ptr<portable::RoleSelectorView> view);
    ~RmlPropertyTargets();
    RmlPropertyTargets(const RmlPropertyTargets&) = delete;
    RmlPropertyTargets& operator=(const RmlPropertyTargets&) = delete;

    void Open(Selection selection);
    void Close();
    bool Presented() const noexcept;
    void Refresh();
    bool Key(unsigned scan);
    void PointerMove(float x, float y);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
    void Update(float elapsed);

private:
    void OnPointer(const portable::RoleSelectorPointerEvent& event);
    void OnKey(unsigned scan);
    void Highlight();
    void Choose(unsigned card);

    portable::ChapterHost& host_;
    std::shared_ptr<portable::RoleSelectorView> view_;
    portable::DialogAssets assets_;
    Selection selection_;
    std::vector<unsigned> players_;
    std::array<std::array<float, 2>, 4> panel_positions_{};
    std::array<std::array<float, 2>, 4> button_positions_{};
    std::array<std::array<float, 3>, 4> full_widths_{};
    unsigned selected_{};
};

} // namespace pal4::sdl_game
