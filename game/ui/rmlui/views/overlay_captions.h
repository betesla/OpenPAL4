#pragma once
#include "ui/game/draw_overlay_view.h"
#include <memory>
#include <string>
namespace pal4::rmlui::detail {
// A private, inert context renders only authored caption templates. It cannot
// redraw or take input from the game's page documents.
class OverlayCaptions final {
public:
    explicit OverlayCaptions(std::string root);
    ~OverlayCaptions();
    bool Render(UiOverlayCaption,const portable::OverlayRectangle&,
                const portable::OverlayRectangle&,float,int width,int height);
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
