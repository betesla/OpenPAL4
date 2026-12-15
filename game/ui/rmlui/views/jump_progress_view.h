#pragma once
#include "ui/game/control_page_view.h"

namespace pal4::rmlui {
// Presentation of the original JumpHintWindow. The gameplay owner supplies
// visibility and charge, and is the only owner that advances the clock.
class JumpProgressView final {
public:
    explicit JumpProgressView(std::shared_ptr<portable::ControlPageView>);
    void SetCharge(bool visible,float progress);
    bool Presented() const;
    void Draw(float elapsed);
private:
    std::shared_ptr<portable::ControlPageView> view_;
    std::array<float,2> position_,size_;
};
}
