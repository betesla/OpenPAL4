#pragma once
#import <Foundation/Foundation.h>
#include "launcher/core/import/data_import.h"
#ifdef PAL4_IOS
#import <UIKit/UIKit.h>
using PAL4LanPresenter = UIViewController;
#else
#import <AppKit/AppKit.h>
using PAL4LanPresenter = NSViewController;
#endif

@interface PAL4LanController : NSObject
- (instancetype)initWithLocations:(const pal4::launcher::DataLocations &)locations
                        presenter:(PAL4LanPresenter *)presenter
                          changed:(void (^)(void))changed;
- (void)show;
- (void)poll;
- (BOOL)pause;
- (void)resume;
- (NSString *)status;
- (BOOL)busy;
- (BOOL)presenting;
@end
