#import <UIKit/UIKit.h>
#include "ios_window.h"
#include "mobile_virtual_pad.h"
#include "launcher/ports/ios/virtual_pad.h"
#include <SDL_syswm.h>

using pal4::sdl_game::MobileVirtualPad;
namespace pad = pal4::ios::pad;
using PadPage = MobileVirtualPad::Page;

namespace {
UIViewController *GameController(SDL_Window *window) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window,&info)) return nil;
    return info.info.uikit.window.rootViewController;
}
}

// Each circle owns just its original contact. Other fingers can still drive
// the floating stick, camera, or a second button through UIKit hit testing.
@interface PAL4PadKey : UIView
@property(nonatomic,strong) NSMutableDictionary *button;
@property(nonatomic) Uint32 generation;
@property(nonatomic) int mode;
@property(nonatomic) int hint;
- (void)lift;
@end

@implementation PAL4PadKey {
    BOOL _held;
}
- (BOOL)pointInside:(CGPoint)p withEvent:(UIEvent *)event {
    const CGFloat r = CGRectGetWidth(self.bounds)/2;
    return std::hypot(p.x-r,p.y-r) <= r;
}
- (void)drawRect:(CGRect)rect {
    pad::Draw(_button,self.bounds,_mode,_held,_hint);
}
- (void)sendDown:(BOOL)down {
    MobileVirtualPad::Post(_generation,pad::Key(_button[@"action"]).UTF8String,down);
}
- (void)repeatDirection {
    if (!_held || !self.window || self.hidden) return;
    [self sendDown:YES];
    [self performSelector:@selector(repeatDirection) withObject:nil afterDelay:.12];
}
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if (_held) return;
    _held = YES;
    [self setNeedsDisplay];
    [self sendDown:YES];
    if (pad::Direction(_button[@"action"]))
        [self performSelector:@selector(repeatDirection) withObject:nil afterDelay:.4];
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {}
- (void)lift {
    if (!_held) return;
    _held = NO;
    [NSObject cancelPreviousPerformRequestsWithTarget:self];
    [self setNeedsDisplay];
    [self sendDown:NO];
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { [self lift]; }
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { [self lift]; }
- (BOOL)accessibilityActivate {
    if (_held || self.hidden || !self.window) return NO;
    [self sendDown:YES];
    [self sendDown:NO];
    return YES;
}
@end

@interface PAL4PadLayer : UIView
- (void)clearKeys;
@end
@implementation PAL4PadLayer
- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)event {
    UIView *hit = [super hitTest:p withEvent:event];
    return hit == self ? nil : hit;
}
- (void)clearKeys {
    for (PAL4PadKey *key in self.subviews) {
        [key lift];
        [key removeFromSuperview];
    }
}
- (void)layoutSubviews {
    [super layoutSubviews];
    const CGRect safe = UIEdgeInsetsInsetRect(self.bounds,self.safeAreaInsets);
    for (PAL4PadKey *key in self.subviews) key.frame = pad::Frame(key.button,safe);
}
- (void)safeAreaInsetsDidChange {
    [super safeAreaInsetsDidChange];
    [self setNeedsLayout];
}
@end

namespace pal4::sdl_game {
namespace {
class IosPadOverlay final : public MobileVirtualPad::Overlay {
    pad::Layout layout_;
    PAL4PadLayer *layer_;
    Uint32 generation_{};
public:
    IosPadOverlay(pad::Layout layout,UIView *root):layout_(layout) {
        layer_ = [[PAL4PadLayer alloc] initWithFrame:root.bounds];
        layer_.opaque = NO;
        layer_.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        // Attached after Metal initialization but before the floating panel.
        [root addSubview:layer_];
    }
    ~IosPadOverlay() override {
        [layer_ clearKeys];
        [layer_ removeFromSuperview];
    }
    bool Present(PadPage page,Uint32 generation,bool jump,portable::InteractionHint hint) override {
        if (!layer_.superview) return false;
        const bool selector = page == PadPage::selector;
        const bool combo = page == PadPage::combo;
        const int mode = selector || combo ? int(PadPage::combat) : int(page);
        if (generation != generation_) {
            generation_ = generation;
            [layer_ clearKeys];
            if (page == PadPage::hidden) return true;
            NSArray *buttons = layout_[@(mode).stringValue];
            bool navigate = false;
            if (selector) for (NSMutableDictionary *b in buttons)
                navigate |= pad::Direction(b[@"action"]);
            for (NSMutableDictionary *b in buttons) {
                NSString *action = b[@"action"];
                if (mode == int(PadPage::combat) && combo != bool([action isEqual:@"space"])) continue;
                if (selector && (!navigate || !(pad::Direction(action) ||
                    [@[@"a",@"b",@"enter",@"esc"] containsObject:action]))) continue;
                PAL4PadKey *key = [PAL4PadKey new];
                key.button = b;
                key.generation = generation;
                key.mode = mode;
                key.opaque = NO;
                key.contentMode = UIViewContentModeRedraw;
                key.isAccessibilityElement = YES;
                key.accessibilityTraits = UIAccessibilityTraitButton;
                [layer_ addSubview:key];
            }
            [layer_ setNeedsLayout];
        }
        for (PAL4PadKey *key in layer_.subviews) {
            NSString *action = key.button[@"action"];
            key.hidden = !jump && [action isEqual:@"jump"];
            if (key.hidden) [key lift];
            key.hint = int(hint);
            key.accessibilityLabel = pad::Name(mode,action,key.hint);
            [key setNeedsDisplay];
        }
        return true;
    }
    void ShowSpeed(int speed) override {
        UILabel *tip = [[UILabel alloc] initWithFrame:CGRectMake(0,0,96,36)];
        tip.center = CGPointMake(CGRectGetMidX(layer_.bounds),CGRectGetHeight(layer_.bounds)*.72);
        tip.text = speed == 1 ? @"行走" : speed == 2 ? @"跑步" : @"快跑";
        tip.textAlignment = NSTextAlignmentCenter;
        tip.textColor = UIColor.whiteColor;
        tip.backgroundColor = [UIColor colorWithWhite:0 alpha:.7];
        tip.layer.cornerRadius = 10;
        tip.clipsToBounds = YES;
        [layer_.superview addSubview:tip];
        [UIView animateWithDuration:.25 delay:.65 options:0 animations:^{ tip.alpha=0; }
            completion:^(BOOL){ [tip removeFromSuperview]; }];
    }
};
}
std::unique_ptr<MobileVirtualPad::Overlay> CreateVirtualPadOverlay(SDL_Window *window) {
    pad::Layout layout = pad::Load();
    if (!layout) return {};
    UIView *root = GameController(window).view;
    if (!root) return {};
    return std::make_unique<IosPadOverlay>(layout,root);
}

void ShareIosScreenshot(SDL_Window *window,int width,int height,std::span<const std::uint8_t> rgba) {
    UIViewController *controller = GameController(window);
    if (!controller || controller.presentedViewController || width <= 0 || height <= 0 ||
        rgba.size() != size_t(width)*height*4) return;
    // Match the opaque swapchain; copy readback before returning to the frame loop.
    NSData *data = [NSData dataWithBytes:rgba.data() length:rgba.size()];
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGColorSpaceRef color = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(width,height,8,32,size_t(width)*4,color,CGBitmapInfo(kCGImageAlphaNoneSkipLast),
        provider,nullptr,false,kCGRenderingIntentDefault);
    CGColorSpaceRelease(color);
    CGDataProviderRelease(provider);
    if (!image) return;
    UIImage *shot = [UIImage imageWithCGImage:image];
    CGImageRelease(image);
    UIActivityViewController *share = [[UIActivityViewController alloc]
        initWithActivityItems:@[shot] applicationActivities:nil];
    share.popoverPresentationController.sourceView = controller.view;
    share.popoverPresentationController.sourceRect = CGRectMake(CGRectGetMidX(controller.view.bounds),
        CGRectGetMidY(controller.view.bounds),1,1);
    [controller presentViewController:share animated:YES completion:nil];
}
}
