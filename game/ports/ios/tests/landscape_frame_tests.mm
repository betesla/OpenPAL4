// Linked only into the iPad simulator test app. Use real UIKit layout and
// hit testing with synthetic scene bounds; no game data or SDL required.
#import "../landscape_frame.h"
#include <cassert>

static void CheckLandscape(CGFloat width, CGFloat height) {
    const CGRect portrait = CGRectMake(0, 0, height, width);
    const CGRect landscape = CGRectMake(0, 0, width, height);
    UIView *window = [[UIView alloc] initWithFrame:portrait];
    UIView *content = [[UIView alloc] initWithFrame:window.bounds];
    content.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    [window addSubview:content];
    const CGPoint corner = CGPointMake(width - 1, height - 1);

    for (int entry = 0; entry < 2; ++entry) {
        // Reintroduce a stale portrait frame as on foreground restoration.
        window.frame = portrait;
        assert(![window hitTest:corner withEvent:nil]);
        pal4::ios::FitLandscapeFrame(window, landscape);
        assert(CGRectEqualToRect(window.frame, landscape));
        assert(CGRectEqualToRect(content.frame, window.bounds));
        assert([window hitTest:corner withEvent:nil] == content);
        // Transient scene notifications must not overwrite an already valid frame.
        pal4::ios::FitLandscapeFrame(window, CGRectZero);
        pal4::ios::FitLandscapeFrame(window, portrait);
        assert(CGRectEqualToRect(window.frame, landscape));
    }
}

void RunExtraChecks() {
    CheckLandscape(667, 375);
    CheckLandscape(1024, 768);
}
