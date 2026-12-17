#pragma once
#include "ui/game/control_page_view.h"
namespace pal4::rmlui {
class Session;
// Owns generated children of a source list, including value-only quantity cells. The page owns
// native input dispatch and keeps the value snapshot alive across document close.
class ControlListViewport final {
public:
    ControlListViewport(Session&,portable::DialogAssets&,std::string layout,std::string name,
        portable::ControlListSnapshot&,std::function<void(portable::ControlPointerEvent::Kind,int)>,
        std::function<void(const portable::ControlQuantityEvent&)> = {});
    ~ControlListViewport();
    void RebuildRows(bool preserve_gesture=false);void Build();
    void SetHover(int,bool ensure);void SetScroll(float);void ScrollRow(unsigned,bool top);
    void SetSelected(int);
    void SetQuantityRepeat(bool);void Update(float elapsed);
    void PointerMove(float,float,bool eligible);void PointerDown();void PointerUp();void PointerCancel();
    void Scroll(float);int HitRow(float,float);
private:class Impl;std::unique_ptr<Impl> impl_;
};
}
