#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "ui/game/dialog_assets.h"

namespace pal4::portable { struct ChapterHost; class ControlPageView; }

namespace pal4::sdl_game {

struct RmlMagicObservation {
    bool visible{}, waterSelected{}, firstRowVisible{};
    std::uint32_t firstRowId{};
    std::string roleName;
};

class RmlMagicPage final {
public:
    RmlMagicPage(portable::ChapterHost&, std::shared_ptr<portable::ControlPageView>, portable::UiReader);
    ~RmlMagicPage();
    void Open();
    void Close();
    bool Key(unsigned key);
    bool CycleCategory(int direction);
    RmlMagicObservation Observe() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
