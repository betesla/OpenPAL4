#pragma once
#include <cstdint>

namespace pal4::portable {
// Borrowed from the active gameplay UI. Open is called by the original
// controller status event consumer, after it has selected the mode.
class IChapterStatusWindows {
public:
    virtual ~IChapterStatusWindows()=default;
    virtual void Open(std::uint32_t mode)=0;
    virtual bool Visible(std::uint32_t mode) const=0;
    virtual bool RepeatPositionInRange()=0;
    virtual void Advance(float elapsed)=0;
    virtual void KeyDown(std::uint32_t original_key)=0;
    virtual void KeyUp(std::uint32_t original_key)=0;
    virtual void MouseClick(std::uint32_t original_button)=0;
    virtual void PointerMove(float,float) {}
    virtual void PointerDown() {}
    virtual void PointerUp() {}
    virtual void PointerCancel() {}
    virtual void Reset() {}
};
}
