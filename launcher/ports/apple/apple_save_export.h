#pragma once
#import <Foundation/Foundation.h>
#include "launcher/core/import/data_import.h"

#ifdef PAL4_IOS
@class UIViewController;
#else
@class NSViewController;
#endif

namespace pal4::apple {
#ifdef PAL4_IOS
using ExportHost = UIViewController;
#else
using ExportHost = NSViewController;
#endif
// Call on the main queue. Both callbacks also run there. Keep the launcher
// busy until completion, including while the user chooses a destination.
void ExportSaves(ExportHost *host, const launcher::DataLocations &locations,
                 void (^progress)(int), void (^completion)(NSString *));
}
