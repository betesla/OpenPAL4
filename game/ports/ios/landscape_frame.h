#pragma once
#import <UIKit/UIKit.h>

namespace pal4::ios {
// UIWindow is a UIView. Use the scene's actual coordinates, not the rotated
// dimensions of the launcher: multitasking can change both axes at once.
inline void FitLandscapeFrame(UIView *window, CGRect bounds) {
    if (CGRectIsEmpty(bounds) || bounds.size.width < bounds.size.height) return;
    if (!CGRectEqualToRect(window.frame, bounds)) window.frame = bounds;
    // SDL's controller reports the new bounds in points during layout.
    // The Metal view updates drawableSize in pixels in the same layout pass.
    [window layoutIfNeeded];
}
}
