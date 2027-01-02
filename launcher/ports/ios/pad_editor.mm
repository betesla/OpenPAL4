#include "pad_editor.h"
#include "virtual_pad.h"
#include "pad_catalog.h"
#include "launcher/ui/home.h"
#include <algorithm>
#include <cmath>

namespace pal4::ios::pad {
namespace {
NSString *const preference = @"VirtualPadLayout";
NSString *Page(int mode) { return @(mode).stringValue; }

UIImage *Symbol(NSString *icon) {
    return [UIImage systemImageNamed:Icons()[icon][1]] ?: [UIImage systemImageNamed:@"circle"];
}

NSString *DefaultIcon(int mode, NSString *action) {
    return Binding(mode,action)[1];
}

bool Number(id n, double lo, double hi) {
    return [n isKindOfClass:NSNumber.class] && CFGetTypeID((__bridge CFTypeRef)n) != CFBooleanGetTypeID() &&
           [n doubleValue] >= lo && [n doubleValue] <= hi;
}

bool Valid(Layout layout) {
    if (![layout isKindOfClass:NSDictionary.class] || !Number(layout[@"version"], 1, 1)) return false;
    for (int mode = 1; mode <= 3; ++mode) {
        NSArray *buttons = layout[Page(mode)];
        if (![buttons isKindOfClass:NSArray.class] || buttons.count > 64) return false;
        NSMutableSet *seen = [NSMutableSet set];
        for (Button b in buttons) {
            if (![b isKindOfClass:NSDictionary.class]) return false;
            NSString *action = b[@"action"], *icon = b[@"icon"];
            if (![action isKindOfClass:NSString.class] || ![Actions(mode) containsObject:action] ||
                [seen containsObject:action] || ![icon isKindOfClass:NSString.class] || !Icons()[icon] ||
                !b[@"label"] || CFGetTypeID((__bridge CFTypeRef)b[@"label"]) != CFBooleanGetTypeID() ||
                !Number(b[@"x"], 0, 1) || !Number(b[@"y"], 0, 1) ||
                !Number(b[@"size"], .07, .20f)) return false;
            [seen addObject:action];
        }
    }
    return true;
}

Button Create(int mode, NSString *action, double x, double y, double size = .11) {
    return [@{@"action":action, @"icon":DefaultIcon(mode,action), @"label":@(!Direction(action)),
              @"x":@(x), @"y":@(y), @"size":@(size)} mutableCopy];
}

NSMutableArray *Defaults(int mode) {
    if (mode == 1)
        return [@[Create(1,@"space",.91,.8,.104), Create(1,@"jump",.83125,.8,.104)] mutableCopy];
    if (mode == 2)
        return [@[Create(2,@"a",.8622,.855,.09), Create(2,@"b",.92125,.75,.09),
                  Create(2,@"x",.8031,.75,.09)] mutableCopy];
    return [NSMutableArray array];
}

bool Save(Layout draft) {
    if (!Valid(draft)) return false;
    NSData *data = [NSJSONSerialization dataWithJSONObject:draft options:0 error:nil];
    if (!data || data.length > 65536) return false;
    NSString *json = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    [NSUserDefaults.standardUserDefaults setObject:json forKey:preference];
    return true;
}
}

Layout Load() {
    NSString *json = [NSUserDefaults.standardUserDefaults stringForKey:preference];
    if (!json.length || json.length > 65536) return nil;
    NSData *data = [json dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return nil;
    Layout layout = [NSJSONSerialization JSONObjectWithData:data options:NSJSONReadingMutableContainers error:nil];
    return Valid(layout) ? layout : nil;
}

NSString *Key(NSString *action) {
    if ([action hasPrefix:@"battle"]) return [action substringFromIndex:6];
    if ([action hasPrefix:@"swap"]) return [@"f" stringByAppendingString:[action substringFromIndex:4]];
    return action;
}

bool Direction(NSString *action) {
    static NSArray *directions = @[@"up", @"down", @"left", @"right"];
    return [directions containsObject:action];
}

NSString *Name(int mode, NSString *action, int hint) {
    return Binding(mode,action,hint)[0] ?: action;
}

CGRect Frame(Button b, CGRect safe) {
    const CGFloat w = safe.size.width, h = safe.size.height;
    if (w <= 0 || h <= 0) return CGRectZero;
    const CGFloat d = [b[@"size"] doubleValue] * std::min(w,h);
    return CGRectMake(safe.origin.x + std::clamp([b[@"x"] doubleValue] * w - d/2, 0., w-d),
                      safe.origin.y + std::clamp([b[@"y"] doubleValue] * h - d/2, 0., h-d), d, d);
}

void Draw(Button b, CGRect bounds, int mode, bool pressed, int hint) {
    const CGFloat d = bounds.size.width;
    if (d <= 0) return;
    NSString *icon = b[@"icon"];
    if (mode == 1 && [b[@"action"] isEqual:@"space"] && hint >= 1 && hint <= 5)
        icon = Binding(mode,b[@"action"],hint)[1];
    NSString *label = [b[@"label"] boolValue] ? Name(mode,b[@"action"],hint) : nil;
    UIColor *gold = [UIColor colorWithRed:1 green:.88 blue:.66 alpha:.92];
    UIBezierPath *rim = [UIBezierPath bezierPathWithOvalInRect:CGRectInset(bounds,d*.014,d*.014)];
    [(pressed ? [UIColor colorWithRed:.55 green:.39 blue:.2 alpha:.91] :
                [UIColor colorWithWhite:.12 alpha:.72]) setFill];
    [rim fill];
    [gold setStroke];
    rim.lineWidth = d * (pressed ? .028 : .019);
    [rim stroke];
    UIImage *image = [Symbol(icon) imageWithTintColor:gold renderingMode:UIImageRenderingModeAlwaysOriginal];
    const CGFloat scale = d * (label ? .42 : .59) / std::max(image.size.width,image.size.height);
    const CGFloat w = image.size.width * scale, h = image.size.height * scale;
    [image drawInRect:CGRectMake(CGRectGetMidX(bounds)-w/2, CGRectGetMidY(bounds)-h/2-(label ? .11*d : 0), w,h)];
    if (label) {
        UIFont *font = [UIFont systemFontOfSize:d*std::min(.19,.64/label.length) weight:UIFontWeightMedium];
        NSDictionary *attrs = @{NSFontAttributeName:font, NSForegroundColorAttributeName:UIColor.whiteColor};
        CGSize size = [label sizeWithAttributes:attrs];
        [label drawAtPoint:CGPointMake(CGRectGetMidX(bounds)-size.width/2, CGRectGetMidY(bounds)+d*.22-size.height/2)
            withAttributes:attrs];
    }
}
}

using namespace pal4::ios::pad;
namespace {
UIColor *PadColor(unsigned rgb) {
    return [UIColor colorWithRed:(rgb >> 16)/255. green:((rgb >> 8)&255)/255. blue:(rgb&255)/255. alpha:1];
}

Button Add(NSMutableArray *buttons, int mode, NSString *action, CGSize canvas) {
    for (Button b in buttons)
        if ([b[@"action"] isEqual:action]) return b;
    if (canvas.width <= 0 || canvas.height <= 0) return nil;
    const double w = canvas.width / canvas.height, edge = std::min(w,1.), r = .055*edge;
    auto place = [&](double x, double y) -> Button {
        for (Button b in buttons) {
            CGRect box = Frame(b, CGRectMake(0,0,w,1));
            if (std::hypot(x-CGRectGetMidX(box),y-CGRectGetMidY(box)) < r+box.size.width/2) return nil;
        }
        Button added = Create(mode,action,x/w,y);
        [buttons addObject:added];
        return added;
    };
    if (Direction(action)) {
        const double step = mode == 2 ? .105 : .13;
        const double x = edge*((mode == 2 ? .174 : .25) + ([action isEqual:@"left"] ? -step :
                                                          [action isEqual:@"right"] ? step : 0));
        const double y = (mode == 2 ? .814 : .66) + edge*([action isEqual:@"up"] ? -step :
                                                          [action isEqual:@"down"] ? step : 0);
        if (Button b = place(x,y)) return b;
    }
    const double m = r+.035*edge;
    for (int pass = 0; pass < 2; ++pass)
        for (int row = 40; row >= 0; --row)
            for (int col = 40; col >= 0; --col) {
                const double x = m + (w-2*m)*col/40, y = m + (1-2*m)*row/40;
                if (!pass && (x < .55*w || y < .5)) continue;
                if (Button b = place(x,y)) return b;
            }
    return nil;
}
}

@interface PAL4PadCanvas : UIControl
@property(nonatomic) int mode;
@property(nonatomic,strong) NSMutableArray *buttons;
@property(nonatomic,strong) Button picked;
@property(nonatomic) BOOL preview;
@property(nonatomic,strong) UIColor *accent;
@end

@implementation PAL4PadCanvas {
    CGPoint _offset;
    BOOL _moving;
}
- (void)drawRect:(CGRect)rect {
    CGRect area = self.bounds;
    if (!_preview) {
        [[_accent colorWithAlphaComponent:.32] setFill];
        CGFloat step = std::max(12., area.size.height/16);
        for (CGFloat y = step; y < area.size.height; y += step)
            for (CGFloat x = step; x < area.size.width; x += step)
                UIRectFill(CGRectMake(x,y,1.5,1.5));
        NSString *hint = _buttons.count ? @"拖动按键调整位置" : @"点击「添加按键」开始布局";
        NSDictionary *attrs = @{NSFontAttributeName:[UIFont systemFontOfSize:14],
                                NSForegroundColorAttributeName:[_accent colorWithAlphaComponent:.72]};
        CGSize size = [hint sizeWithAttributes:attrs];
        [hint drawAtPoint:CGPointMake(CGRectGetMidX(area)-size.width/2,CGRectGetMidY(area)-size.height/2)
            withAttributes:attrs];
    }
    for (Button b in _buttons) Draw(b, Frame(b,area), _mode, _moving && b == _picked);
    if (_picked && !_preview) {
        CGRect box = Frame(_picked,area);
        UIBezierPath *ring = [UIBezierPath bezierPathWithOvalInRect:CGRectInset(box,-3,-3)];
        [_accent setStroke];
        ring.lineWidth = 2;
        [ring stroke];
    }
}
- (BOOL)beginTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    if (_preview) return YES;
    CGPoint p = [touch locationInView:self];
    CGFloat best = CGFLOAT_MAX;
    Button picked = nil;
    for (Button b in _buttons) {
        CGRect box = Frame(b,self.bounds);
        CGFloat dx = CGRectGetMidX(box)-p.x, dy = CGRectGetMidY(box)-p.y, distance = std::hypot(dx,dy);
        if (distance <= std::max(21.,box.size.width/2) && (distance < best || (distance == best && b == _picked))) {
            best = distance;
            picked = b;
            _offset = CGPointMake(dx,dy);
        }
    }
    if (!picked) return NO;
    _picked = picked;
    _moving = YES;
    [self sendActionsForControlEvents:UIControlEventValueChanged];
    [self setNeedsDisplay];
    return YES;
}
- (BOOL)continueTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    if (!_moving) return YES;
    CGPoint p = [touch locationInView:self];
    CGSize area = self.bounds.size;
    const double r = Frame(_picked,self.bounds).size.width/2;
    if (area.width > 0 && area.height > 0) {
        _picked[@"x"] = @(std::clamp(p.x+_offset.x,r,area.width-r)/area.width);
        _picked[@"y"] = @(std::clamp(p.y+_offset.y,r,area.height-r)/area.height);
    }
    [self setNeedsDisplay];
    return YES;
}
- (void)cancelTrackingWithEvent:(UIEvent *)event {
    _moving = NO;
    [self setNeedsDisplay];
}
- (void)endTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    [self cancelTrackingWithEvent:event];
    if (_preview) [self sendActionsForControlEvents:UIControlEventPrimaryActionTriggered];
}
@end

@interface PAL4PadEditor : UIViewController
@end

@implementation PAL4PadEditor {
    Layout _draft;
    PAL4PadCanvas *_canvas;
    UISegmentedControl *_pages;
    UIView *_top, *_bottom;
    UIButton *_add, *_icon, *_toggle, *_remove, *_preview, *_reset, *_cancel, *_save;
    UISlider *_size;
    UILabel *_caption, *_previewHint;
    pal4::launcher::ui::Palette _colors;
}
- (BOOL)prefersStatusBarHidden { return YES; }
- (UIButton *)button:(NSString *)text in:(UIView *)bar action:(SEL)action {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    button.layer.cornerRadius = 8;
    button.titleLabel.font = [UIFont systemFontOfSize:14 weight:UIFontWeightMedium];
    button.titleLabel.adjustsFontSizeToFitWidth = YES;
    button.titleLabel.minimumScaleFactor = .72;
    [button setTitle:text forState:UIControlStateNormal];
    if (action) [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    else button.showsMenuAsPrimaryAction = YES;
    [bar addSubview:button];
    return button;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    _draft = Load() ?: [@{@"version":@1, @"1":Defaults(1), @"2":Defaults(2), @"3":Defaults(3)} mutableCopy];
    _canvas = [PAL4PadCanvas new];
    _canvas.contentMode = UIViewContentModeRedraw;
    [_canvas addTarget:self action:@selector(inspect) forControlEvents:UIControlEventValueChanged];
    [_canvas addTarget:self action:@selector(endPreview) forControlEvents:UIControlEventPrimaryActionTriggered];
    [self.view addSubview:_canvas];
    _top = [UIView new];
    _bottom = [UIView new];
    [self.view addSubview:_top];
    [self.view addSubview:_bottom];
    _pages = [[UISegmentedControl alloc] initWithItems:@[@"探索",@"战斗",@"菜单"]];
    _pages.selectedSegmentIndex = 0;
    [_pages addTarget:self action:@selector(changePage) forControlEvents:UIControlEventValueChanged];
    [_top addSubview:_pages];
    _cancel = [self button:@"取消" in:_top action:@selector(cancel)];
    _save = [self button:@"保存" in:_top action:@selector(save)];
    _preview = [self button:@"全屏预览" in:_top action:@selector(preview)];
    _reset = [self button:@"恢复默认" in:_top action:nullptr];
    _add = [self button:@"＋ 添加按键" in:_top action:nullptr];
    _icon = [self button:@"换图标" in:_bottom action:nullptr];
    _toggle = [self button:@"显示名称" in:_bottom action:@selector(toggle)];
    _remove = [self button:@"移除按键" in:_bottom action:@selector(remove)];
    _caption = [UILabel new];
    _caption.adjustsFontSizeToFitWidth = YES;
    _caption.font = [UIFont systemFontOfSize:14 weight:UIFontWeightMedium];
    [_bottom addSubview:_caption];
    _size = [UISlider new];
    _size.minimumValue = .07f;
    _size.maximumValue = .20f;
    _size.accessibilityLabel = @"按键大小";
    [_size addTarget:self action:@selector(resize) forControlEvents:UIControlEventValueChanged];
    [_bottom addSubview:_size];
    __weak PAL4PadEditor *owner = self;
    _reset.menu = [UIMenu menuWithChildren:@[
        [UIAction actionWithTitle:@"重置当前页（保存后生效）" image:nil identifier:nil handler:^(UIAction *) {
            [owner resetPage];
        }],
        [UIAction actionWithTitle:@"全部恢复为内置布局…" image:nil identifier:nil handler:^(UIAction *) {
            [owner confirmReset];
        }]
    ]];
    [self applyColors];
    [self changePage];
}
- (void)applyColors {
    _colors = pal4::launcher::ui::palette(0,self.traitCollection.userInterfaceStyle != UIUserInterfaceStyleDark);
    self.view.backgroundColor = PadColor(_colors.background);
    self.view.tintColor = PadColor(_colors.accent);
    _canvas.accent = self.view.tintColor;
    _canvas.backgroundColor = PadColor(_colors.panel);
    _canvas.layer.borderColor = PadColor(_colors.border).CGColor;
    _pages.selectedSegmentTintColor = PadColor(_colors.primary);
    [_pages setTitleTextAttributes:@{NSForegroundColorAttributeName:PadColor(_colors.onPrimary)}
                         forState:UIControlStateSelected];
    _save.backgroundColor = PadColor(_colors.primary);
    [_save setTitleColor:PadColor(_colors.onPrimary) forState:UIControlStateNormal];
    _remove.backgroundColor = PadColor(_colors.warningPanel);
    [_remove setTitleColor:PadColor(_colors.warning) forState:UIControlStateNormal];
    _caption.textColor = PadColor(_colors.text);
    for (UIButton *button in @[_cancel,_preview,_reset,_add,_icon,_toggle])
        button.backgroundColor = PadColor(_colors.panel);
    _previewHint.textColor = PadColor(_colors.text);
    [_canvas setNeedsDisplay];
}
- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (_remove && [self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous])
        [self applyColors];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe = self.view.safeAreaLayoutGuide.layoutFrame;
    CGFloat width = safe.size.width, height = safe.size.height;
    if (width <= 0 || height <= 0) return;
    const bool compact = width < 540;
    const CGFloat row = std::min(48.,height*.124), top = compact ? row*2 : row;
    _top.frame = CGRectMake(safe.origin.x,safe.origin.y,width,top);
    _bottom.frame = CGRectMake(safe.origin.x,CGRectGetMaxY(safe)-top,width,top);
    CGFloat unit = width/(compact ? 300 : 580);
    auto place = [&](UIView *view, CGFloat x, CGFloat y, CGFloat w) {
        view.frame = CGRectMake(x*unit+3,y+2,w*unit-6,row-4);
    };
    place(_cancel,0,0,55);
    place(_pages,55,0,190);
    place(_save,compact ? 245 : 520,0,compact ? 55 : 60);
    CGFloat x = compact ? 0 : 245, y = compact ? row : 0;
    place(_add,x,y,105);
    place(_preview,x+105,y,85);
    place(_reset,x+190,y,compact ? 110 : 85);
    place(_caption,0,0,115);
    place(_size,115,0,compact ? 185 : 195);
    x = compact ? 0 : 310;
    place(_icon,x,y,90);
    place(_toggle,x+90,y,100);
    place(_remove,x+190,y,compact ? 110 : 80);
    const CGFloat aspect = std::max(width,height)/std::min(width,height);
    const CGFloat h = std::min(width/aspect, height-(_canvas.preview ? 0 : 2*top+12));
    _canvas.bounds = CGRectMake(0,0,h*aspect,h);
    _canvas.center = CGPointMake(CGRectGetMidX(safe),CGRectGetMidY(safe));
    _canvas.layer.borderWidth = _canvas.preview ? 0 : 1;
}
- (void)changePage {
    _canvas.mode = static_cast<int>(_pages.selectedSegmentIndex)+1;
    _canvas.buttons = _draft[Page(_canvas.mode)];
    _canvas.picked = _canvas.buttons.firstObject;
    [self inspect];
}
- (void)inspect {
    [_canvas setNeedsDisplay];
    Button selected = _canvas.picked;
    _icon.enabled = _toggle.enabled = _size.enabled = _remove.enabled = selected != nil;
    _size.value = selected ? [selected[@"size"] floatValue] : .11f;
    [self caption];
    [_toggle setTitle:[selected[@"label"] boolValue] ? @"隐藏名称" : @"显示名称" forState:UIControlStateNormal];
    __weak PAL4PadEditor *owner = self;
    NSMutableArray *choices = [NSMutableArray array];
    if (_canvas.mode != 1)
        [choices addObject:[UIAction actionWithTitle:@"＋ 四向键" image:[UIImage systemImageNamed:@"dpad"]
            identifier:nil handler:^(UIAction *) { [owner addActions:@[@"up",@"down",@"left",@"right"]]; }]];
    for (NSString *action in Actions(_canvas.mode)) {
        NSString *title = [NSString stringWithFormat:@"%@  ·  %@",Name(_canvas.mode,action),Key(action).uppercaseString];
        UIAction *item = [UIAction actionWithTitle:title image:Symbol(DefaultIcon(_canvas.mode,action))
            identifier:nil handler:^(UIAction *) { [owner addActions:@[action]]; }];
        for (Button b in _canvas.buttons)
            if ([b[@"action"] isEqual:action]) item.state = UIMenuElementStateOn;
        [choices addObject:item];
    }
    _add.menu = [UIMenu menuWithTitle:@"添加按键 · 已添加的按键可点击定位" children:choices];
    if (!selected) {
        _icon.menu = nil;
        return;
    }
    NSMutableArray *icons = [NSMutableArray array];
    for (NSString *icon in [Icons().allKeys sortedArrayUsingSelector:@selector(compare:)]) {
        UIAction *item = [UIAction actionWithTitle:Icons()[icon][0] image:Symbol(icon) identifier:nil
            handler:^(UIAction *) {
                selected[@"icon"] = icon;
                [owner inspect];
            }];
        if ([icon isEqual:selected[@"icon"]]) item.state = UIMenuElementStateOn;
        [icons addObject:item];
    }
    _icon.menu = [UIMenu menuWithTitle:@"选择图标" children:icons];
}
- (void)caption {
    Button b = _canvas.picked;
    _caption.text = b ? [NSString stringWithFormat:@"%@  ·  %.1f%%",Name(_canvas.mode,b[@"action"]),100*_size.value]
                      : @"未添加按键";
}
- (void)resize {
    _canvas.picked[@"size"] = @(_size.value);
    [self caption];
    [_canvas setNeedsDisplay];
}
- (void)toggle {
    _canvas.picked[@"label"] = @(![_canvas.picked[@"label"] boolValue]);
    [self inspect];
}
- (void)remove {
    [_canvas.buttons removeObjectIdenticalTo:_canvas.picked];
    _canvas.picked = _canvas.buttons.firstObject;
    [self inspect];
}
- (void)addActions:(NSArray *)actions {
    for (NSString *action in actions) {
        Button b = Add(_canvas.buttons,_canvas.mode,action,_canvas.bounds.size);
        if (!b) {
            [self notice:@"空位不足，请先缩小或移动其他按键。"];
            break;
        }
        _canvas.picked = b;
    }
    [self inspect];
}
- (void)endPreview { if (_canvas.preview) [self preview]; }
- (void)preview {
    _canvas.preview = !_canvas.preview;
    _top.hidden = _bottom.hidden = _canvas.preview;
    [self.view setNeedsLayout];
    [_canvas setNeedsDisplay];
    [_previewHint removeFromSuperview];
    if (_canvas.preview) {
        UILabel *tip = _previewHint = [UILabel new];
        tip.text = @"轻触画布返回编辑";
        tip.font = [UIFont systemFontOfSize:15 weight:UIFontWeightMedium];
        tip.textColor = PadColor(_colors.text);
        [tip sizeToFit];
        tip.center = CGPointMake(CGRectGetMidX(self.view.bounds),CGRectGetMidY(self.view.bounds));
        [self.view addSubview:tip];
        [UIView animateWithDuration:.25 delay:1 options:UIViewAnimationOptionAllowUserInteraction
            animations:^{ tip.alpha = 0; } completion:^(BOOL) { [tip removeFromSuperview]; }];
    }
}
- (void)notice:(NSString *)message {
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:message message:nil
        preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"确定" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)resetPage {
    _draft[Page(_canvas.mode)] = Defaults(_canvas.mode);
    [self changePage];
}
- (void)confirmReset {
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"恢复全部内置布局？"
        message:@"将清除三套自定义布局及本次编辑，立即生效并退出编辑器。"
        preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:@"确认恢复并退出" style:UIAlertActionStyleDestructive
        handler:^(UIAlertAction *) {
            [NSUserDefaults.standardUserDefaults removeObjectForKey:preference];
            [self cancel];
        }]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)save {
    if (Save(_draft)) [self cancel];
    else [self notice:@"未能保存按键布局，请重试。"];
}
- (void)cancel {
    [self dismissViewControllerAnimated:YES completion:nil];
}
@end

namespace pal4::ios {
void PresentPadEditor(UIViewController *host, int theme) {
    PAL4PadEditor *editor = [PAL4PadEditor new];
    editor.modalPresentationStyle = UIModalPresentationFullScreen;
    editor.overrideUserInterfaceStyle = theme == 1 ? UIUserInterfaceStyleLight :
        theme == 2 ? UIUserInterfaceStyleDark : UIUserInterfaceStyleUnspecified;
    [host presentViewController:editor animated:YES completion:nil];
}
}
