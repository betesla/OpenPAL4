#pragma once
#import <UIKit/UIKit.h>

// Android VirtualPadLayout v1 JSON: "1" exploration, "2" combat, "3" menu.
// The editor owns a private mutable draft. Runtime consumers read a snapshot.
namespace pal4::ios::pad {
using Button = NSMutableDictionary *;
using Layout = NSMutableDictionary *;
Layout Load(); // nil = no valid custom layout; keep the built-in controls
CGRect Frame(Button b, CGRect safe);
NSString *Key(NSString *action);
bool Direction(NSString *action);
NSString *Name(int mode, NSString *action, int hint = 0);
void Draw(Button b, CGRect bounds, int mode, bool pressed, int hint = 0);
}
