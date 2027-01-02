#pragma once
#ifdef PAL4_IOS
#import <UIKit/UIKit.h>
#else
#import <AppKit/AppKit.h>
#endif

namespace pal4::apple {
void LoadSettings(const char *version);
}

#ifdef PAL4_IOS
@interface PAL4SettingsView : UIView
#else
@interface PAL4SettingsView : NSView
#endif
@property(nonatomic,copy) void (^editPad)(void);
- (void)begin:(void (^)(void))close;
- (void)applyTheme:(int)theme systemLight:(BOOL)systemLight;
- (void)input:(int)down scroll:(CGFloat)delta;
@end
