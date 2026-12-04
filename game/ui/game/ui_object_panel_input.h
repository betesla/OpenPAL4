#pragma once
#include <cstdint>

namespace pal4 {
class IUiObjectPanelInput {
public:
    virtual ~IUiObjectPanelInput() = default;
    virtual void HidePanel() = 0;
    virtual float ScrollPosition() = 0;
    virtual void SetScrollPosition(float) = 0;
};
// CastWindow's original tail activity, IDA445D60. The view owns scroll bounds;
// this controller preserves consumed keys, operation order and source delta.
class UiObjectPanelInput final {
public:
    static bool Handle(std::uint32_t source_scan_code, IUiObjectPanelInput&);
};
}
