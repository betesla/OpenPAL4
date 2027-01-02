#include "apple_settings.h"
#include "apple_settings_model.h"
#include "launcher/ui/home.h"
#include <algorithm>
#include <cmath>
#include <type_traits>

namespace ui = pal4::launcher::ui;
namespace spec = pal4::launcher::settings;
namespace model = pal4::apple::settings;
using pal4::apple::appleSettings;

namespace {
NSUserDefaults *Defaults() { return NSUserDefaults.standardUserDefaults; }
int SampleMask() {
    return [Defaults() objectForKey:@"MSAAMask"] ? int([Defaults() integerForKey:@"MSAAMask"]) & 6 : -1;
}
void SaveRows(bool renderOnly) {
    model::VisitRows(appleSettings, [&](spec::Id id, const char *key, auto value) {
        if (renderOnly && id != spec::FPS_LIMIT && id != spec::ANISOTROPY && id != spec::DISTANCE && id != spec::RENDER_SCALE) return;
        if constexpr (std::is_same_v<decltype(value), bool>) [Defaults() setBool:value forKey:@(key)];
        else [Defaults() setInteger:value forKey:@(key)];
    });
}
}

namespace pal4::apple {
AppleGameSettings appleSettings;
void LoadSettings(const char *version) {
    auto prefs = Defaults();
    auto& s = appleSettings;
#ifdef PAL4_IOS
    [prefs registerDefaults:@{@"MobileUI": @YES, @"CombatTilt": @YES}];
#else
    [prefs registerDefaults:@{@"MobileUI": @NO, @"CombatTilt": @YES}];
#endif
    // The player seeds render preferences from its legacy config before entry.
    model::VisitRows(s, [&](spec::Id, const char *key, auto& value) {
        if (![prefs objectForKey:@(key)]) return;
        if constexpr (std::is_same_v<decltype(value), bool&>) value = [prefs boolForKey:@(key)];
        else value = int([prefs integerForKey:@(key)]);
    });
    model::Draft validated;
    validated.load(s, SampleMask());
    validated.apply(s);
    s.active = true;
    s.version = version;
    s.advance = [prefs boolForKey:@"AutoAdvance"];
    s.speed = [prefs boolForKey:@"AutoSpeed"];
    s.position = [prefs floatForKey:@"TabPosition"];
    if ([prefs objectForKey:@"TabHeight"]) s.height = [prefs floatForKey:@"TabHeight"];
}
void SaveSceneSampleMask(unsigned mask) {
    if (appleSettings.active) [Defaults() setInteger:mask & 6 forKey:@"MSAAMask"];
}
void SaveRenderSettings() { SaveRows(true); }
void SavePanelSettings() {
    auto prefs = Defaults();
    [prefs setBool:appleSettings.advance forKey:@"AutoAdvance"];
    [prefs setBool:appleSettings.speed forKey:@"AutoSpeed"];
    [prefs setFloat:appleSettings.position forKey:@"TabPosition"];
    [prefs setBool:appleSettings.fps forKey:@"ShowFPS"];
    [prefs setBool:appleSettings.graph forKey:@"ShowFPSGraph"];
    [prefs setFloat:appleSettings.height forKey:@"TabHeight"];
}
}

#ifdef PAL4_IOS
using Content = UIView;
using Scroll = UIScrollView;
using Font = UIFont;
using Color = UIColor;
#else
@interface PAL4SettingsContent : NSView
@end
@implementation PAL4SettingsContent
- (BOOL)isFlipped { return YES; }
@end
using Content = PAL4SettingsContent;
using Scroll = NSScrollView;
using Font = NSFont;
using Color = NSColor;
#endif

namespace {
constexpr int SectionCount = int(std::size(spec::sections));
constexpr int Tabs = spec::COUNT, Cancel = Tabs + SectionCount, Save = Cancel + 1, Options = Save + 1;
Color *Ink(unsigned rgb) {
    return [Color colorWithRed:(rgb >> 16)/255. green:((rgb >> 8) & 255)/255. blue:(rgb & 255)/255. alpha:1];
}
NSAttributedString *Text(NSString *text, CGFloat size, unsigned color, bool bold = false) {
    return [[NSAttributedString alloc] initWithString:text attributes:@{
        NSForegroundColorAttributeName:Ink(color),
        NSFontAttributeName:[Font systemFontOfSize:size weight:bold ? 0.3 : 0.0]}];
}
CGFloat Height(NSAttributedString *text, CGFloat width) {
    if (!text.length) return 0;
    return std::ceil([text boundingRectWithSize:CGSizeMake(width, 1000)
        options:NSStringDrawingUsesLineFragmentOrigin context:nil].size.height);
}
}

#ifdef PAL4_IOS
@interface PAL4SettingButton : UIButton
#else
@interface PAL4SettingButton : NSButton
#endif
@property(nonatomic,copy) NSAttributedString *caption;
@property(nonatomic,copy) NSAttributedString *hint;
@property(nonatomic,copy) NSAttributedString *value;
- (CGFloat)heightAt:(CGFloat)width;
@end

@implementation PAL4SettingButton
#ifndef PAL4_IOS
- (BOOL)isFlipped { return YES; }
#endif
- (CGFloat)heightAt:(CGFloat)width {
    CGFloat copy = width - 40 - self.value.size.width;
    return std::max<CGFloat>(56, Height(self.caption, copy) + Height(self.hint, copy) + (self.hint.length ? 26 : 20));
}
- (void)drawRect:(CGRect)rect {
    CGFloat w = self.bounds.size.width, h = self.bounds.size.height;
    if (!self.value) {
        CGSize size = self.caption.size;
        [self.caption drawAtPoint:CGPointMake((w-size.width)/2, (h-size.height)/2)];
        return;
    }
    CGSize value = self.value.size;
    CGFloat width = w - 40 - value.width;
    CGFloat title = Height(self.caption, width), hint = Height(self.hint, width);
    CGFloat top = (h-title-hint-(hint ? 6 : 0))/2;
    [self.caption drawInRect:CGRectMake(14,top,width,title)];
    if (hint) [self.hint drawInRect:CGRectMake(14,top+title+6,width,hint)];
    [self.value drawAtPoint:CGPointMake(w-14-value.width,(h-value.height)/2)];
}
@end

using Button = PAL4SettingButton;

@implementation PAL4SettingsView {
    void (^_close)(void);
    model::Draft _draft;
    ui::Palette _palette;
    Scroll *_scroll;
    Content *_content;
    Button *_heading, *_note;
    NSMutableArray<Button *> *_controls;
    NSMutableArray<Button *> *_options;
    CGFloat _offsets[SectionCount];
    int _section, _focus, _expanded;
}
- (Button *)button:(int)tag {
    Button *button = [Button new];
    button.tag = tag;
#ifdef PAL4_IOS
    button.contentMode = UIViewContentModeRedraw;
    [button addTarget:self action:@selector(tap:) forControlEvents:UIControlEventTouchUpInside];
#else
    button.wantsLayer = YES;
    button.bordered = NO;
    button.title = @"";
    button.focusRingType = NSFocusRingTypeNone;
    button.target = self;
    button.action = @selector(tap:);
#endif
    return button;
}
- (void)begin:(void (^)(void))close {
    _close = [close copy];
    _draft.load(appleSettings, SampleMask());
    _focus = Tabs;
    _expanded = -1;
    _palette = ui::darkPalette;
    _controls = [NSMutableArray array];
    _options = [NSMutableArray array];
    _content = [Content new];
    _scroll = [Scroll new];
#ifdef PAL4_IOS
    _scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    [_scroll addSubview:_content];
    self.accessibilityViewIsModal = YES;
#else
    self.wantsLayer = YES;
    _scroll.hasVerticalScroller = YES;
    _scroll.autohidesScrollers = YES;
    _scroll.drawsBackground = NO;
    _scroll.documentView = _content;
#endif
    [self addSubview:_scroll];
    for (int i = 0; i <= Save; ++i) {
        Button *b = [self button:i];
        [_controls addObject:b];
        if (i < Tabs) [_content addSubview:b]; else [self addSubview:b];
    }
    _heading = [self button:-1];
    _note = [self button:-1];
    _heading.enabled = _note.enabled = NO;
    [self addSubview:_heading];
    [self addSubview:_note];
    [self refresh];
}
- (void)applyTheme:(int)theme systemLight:(BOOL)systemLight {
    _palette = ui::palette(theme, systemLight);
    [self refresh];
}
- (void)style:(Button *)b title:(NSString *)title hint:(NSString *)hint
        value:(NSString *)value active:(BOOL)active {
    auto& p = _palette;
    bool focused = b.tag == _focus;
    unsigned color = active ? p.onPrimary : p.text;
    b.layer.backgroundColor = Ink(active ? p.primary : p.panel).CGColor;
    b.layer.cornerRadius = 9;
    b.layer.borderColor = Ink(focused ? (active ? p.text : p.accent) : p.border).CGColor;
    b.layer.borderWidth = focused ? 2 : 1;
    b.caption = Text(title, value ? 16 : 15, color, active);
    b.hint = hint.length ? Text(hint, 13, p.muted) : nil;
    b.value = value ? Text(value, 14, p.accent, true) : nil;
    NSString *label = value ? [NSString stringWithFormat:@"%@，%@",title,value] : title;
#ifdef PAL4_IOS
    b.accessibilityLabel = label;
    b.accessibilityHint = hint;
    b.alpha = b.enabled ? 1 : .6;
    [b setNeedsDisplay];
#else
    [b setAccessibilityLabel:label];
    [b setAccessibilityHelp:hint];
    b.alphaValue = b.enabled ? 1 : .6;
    b.needsDisplay = YES;
#endif
}
- (void)refresh {
    self.layer.backgroundColor = Ink(_palette.background).CGColor;
    _heading.caption = Text(@(spec::TITLE), 21, _palette.text, true);
    _note.caption = Text(@(spec::NOTE), 13, _palette.muted);
    for (int i = 0; i < SectionCount; ++i)
        [self style:_controls[Tabs+i] title:@(spec::sections[i]) hint:nil value:nil active:i == _section];
    [self style:_controls[Cancel] title:@(spec::CANCEL) hint:nil value:nil active:NO];
    [self style:_controls[Save] title:@(spec::SAVE) hint:nil value:nil active:YES];
    for (const auto& row : spec::rows) {
        Button *b = _controls[row.id];
        bool visible = row.section == _section;
#ifndef PAL4_IOS
        if (row.id == spec::FORCE_PAD || row.id == spec::EDIT_PAD) visible = false;
#endif
        if (row.id == spec::EDIT_PAD && !self.editPad) visible = false;
        b.hidden = !visible;
        if (!visible) continue;
        b.enabled = _draft.enabled(row.id);
        const char *hint = row.hint;
        if (row.id == spec::MSAA && !_draft.mask) hint = spec::NO_MSAA;
        if (row.id == spec::MSAA && _draft.mask < 0) hint = spec::UNKNOWN_MSAA;
        NSString *value = @(spec::EDIT);
        if (!row.options.empty()) {
            value = @(row.options[row.index(_draft.values[row.id])].label);
            if (row.options.size() > 2) value = [value stringByAppendingString:_expanded == row.id ? @"  ▴" : @"  ▾"];
        }
        NSString *detail = @(hint);
#ifndef PAL4_IOS
        if (row.id == spec::TILT) detail = [@(spec::CONTROLLER_TILT) stringByAppendingString:detail];
#endif
        [self style:b title:@(row.title) hint:detail value:value active:NO];
    }
    for (Button *b in _options) [b removeFromSuperview];
    [_options removeAllObjects];
    if (_expanded >= 0) {
        const auto& row = spec::rows[_expanded];
        for (const auto& option : row.options) {
            Button *b = [self button:Options + int(_options.count)];
            b.enabled = row.id != spec::MSAA || model::Supported(_draft.mask, option.value);
            [self style:b title:@(option.label) hint:nil value:nil active:_draft.values[_expanded] == option.value];
            [_options addObject:b];
            [_content addSubview:b];
        }
    }
#ifdef PAL4_IOS
    [_heading setNeedsDisplay];
    [_note setNeedsDisplay];
#else
    _heading.needsDisplay = _note.needsDisplay = YES;
#endif
    [self arrange];
}
#ifdef PAL4_IOS
- (void)layoutSubviews { [super layoutSubviews]; [self arrange]; }
- (CGFloat)offset { return _scroll.contentOffset.y; }
#else
- (BOOL)isFlipped { return YES; }
- (void)layout { [super layout]; [self arrange]; }
- (CGFloat)offset { return _scroll.contentView.bounds.origin.y; }
#endif
- (void)setOffset:(CGFloat)offset {
    CGFloat end = std::max<CGFloat>(0, _content.frame.size.height - _scroll.bounds.size.height);
    CGPoint point = CGPointMake(0, std::clamp<CGFloat>(offset, 0, end));
#ifdef PAL4_IOS
    _scroll.contentOffset = point;
#else
    [_scroll.contentView scrollToPoint:point];
    [_scroll reflectScrolledClipView:_scroll.contentView];
#endif
}
- (void)arrange {
    if (!_controls || CGRectIsEmpty(self.bounds)) return;
    CGRect area = self.bounds;
#ifdef PAL4_IOS
    area = UIEdgeInsetsInsetRect(area, self.safeAreaInsets);
#endif
    CGFloat w = std::min<CGFloat>(spec::PAGE_WIDTH, area.size.width - 28), h = area.size.height;
    CGFloat x = CGRectGetMidX(area) - w/2, y = CGRectGetMinY(area) + 10;
    bool wide = area.size.width >= spec::WIDE_AT && area.size.width > h;
    _heading.frame = CGRectMake(x,y,92,44);
    _controls[Cancel].frame = CGRectMake(x+w-152,y,68,44);
    _controls[Save].frame = CGRectMake(x+w-76,y,76,44);
    _note.hidden = h < spec::NOTE_AT;
    _note.frame = CGRectMake(x,CGRectGetMaxY(area)-32,w,24);
    y += 54;
    CGFloat tab = wide ? spec::RAIL_WIDTH-12 : (w-6*(SectionCount-1))/SectionCount;
    for (int i = 0; i < SectionCount; ++i)
        _controls[Tabs+i].frame = CGRectMake(x+(wide ? 0 : i*(tab+6)), y+(wide ? i*(spec::TAB_HEIGHT+6) : 0), tab,spec::TAB_HEIGHT);
    if (wide) { x += spec::RAIL_WIDTH; w -= spec::RAIL_WIDTH; } else y += spec::TAB_HEIGHT+10;
    CGFloat bottom = CGRectGetMaxY(area) - (_note.hidden ? 6 : 36);
    _scroll.frame = CGRectMake(x,y,w,std::max<CGFloat>(1,bottom-y));
#ifndef PAL4_IOS
    w = _scroll.contentSize.width;
#endif
    CGFloat top = 0;
    for (const auto& row : spec::rows) {
        Button *b = _controls[row.id];
        if (b.hidden) continue;
        CGFloat height = [b heightAt:w];
        b.frame = CGRectMake(0,top,w,height);
        top += height+8;
        if (_expanded == row.id) {
            int n = int(_options.count);
            int cols = std::min(n,std::max(1,int(w/96)));
            CGFloat cell = (w-6*(cols-1))/cols;
            for (int i = 0; i < n; ++i)
                _options[i].frame = CGRectMake((i%cols)*(cell+6),top+(i/cols)*50,cell,44);
            top += ((n+cols-1)/cols)*50 + 2;
        }
    }
    _content.frame = CGRectMake(0,0,w,top);
#ifdef PAL4_IOS
    _scroll.contentSize = _content.frame.size;
#endif
}
- (void)reveal {
    if (_focus >= Tabs) return;
    CGRect frame = _controls[_focus].frame;
    CGFloat view = _scroll.bounds.size.height;
    CGFloat bottom = CGRectGetMaxY(frame);
    if (_expanded == _focus) bottom = std::min(CGRectGetMaxY(_options.lastObject.frame), CGRectGetMinY(frame)+view);
    if (CGRectGetMinY(frame) < self.offset) [self setOffset:CGRectGetMinY(frame)];
    else if (bottom > self.offset+view) [self setOffset:bottom-view];
}
- (void)finish:(BOOL)save {
    if (save) {
        _draft.apply(appleSettings);
        SaveRows(false);
    }
    void (^close)(void) = _close;
    _close = nil;
    if (close) close();
}
- (void)tap:(Button *)button {
    if (!button.enabled || button.hidden || button.tag < 0) return;
    int tag = int(button.tag);
    if (tag == Cancel || tag == Save) { [self finish:tag == Save]; return; }
    if (tag >= Options) {
        if (_expanded < 0 || tag-Options >= int(_options.count) || _options[tag-Options] != button) return;
        const auto& row = spec::rows[_expanded];
        _draft.values[_expanded] = row.options[tag-Options].value;
        _focus = _expanded;
        _expanded = -1;
    } else if (tag >= Tabs) {
        _offsets[_section] = self.offset;
        _focus = tag;
        _section = tag - Tabs;
        _expanded = -1;
        [self refresh];
        [self setOffset:_offsets[_section]];
        return;
    } else {
        _focus = tag;
        if (tag == spec::EDIT_PAD) {
            _expanded = -1;
            [self refresh];
            if (self.editPad) self.editPad();
            return;
        }
        if (spec::rows[tag].options.size() > 2) _expanded = _expanded == tag ? -1 : tag;
        else {
            _expanded = -1;
            _draft.step(spec::Id(tag), 1);
        }
    }
    [self refresh];
    [self reveal];
}
- (void)input:(int)down scroll:(CGFloat)delta {
    if (std::abs(delta) > 3) [self setOffset:self.offset+delta];
    if (!down) return;
    if (down & 8) {
        if (_expanded < 0) { [self finish:NO]; return; }
        _expanded = -1;
    } else if (down & 4) {
        if (_focus < Tabs && spec::rows[_focus].options.size() > 2) {
            _draft.step(spec::Id(_focus), 1);
            _expanded = -1;
        } else { [self tap:_controls[_focus]]; return; }
    } else if (down & 48) {
        int deltaX = (down & 16) ? -1 : 1;
        if (_focus < Tabs) {
            if (_focus == spec::EDIT_PAD) return;
            _draft.step(spec::Id(_focus), deltaX);
        } else if (_focus < Cancel) {
            [self tap:_controls[Tabs + (_section + SectionCount + deltaX) % SectionCount]];
            return;
        } else _focus = _focus == Cancel ? Save : Cancel;
    } else if (down & 3) {
        // Logical order: selected tab, visible rows, cancel, save.
        _expanded = -1;
        int direction = (down & 1) ? -1 : 1;
        do {
            if (_focus >= Tabs && _focus < Cancel) _focus = direction > 0 ? 0 : Save;
            else if (_focus == Cancel) _focus = direction > 0 ? Save : Tabs-1;
            else if (_focus == Save) _focus = direction > 0 ? Tabs+_section : Cancel;
            else {
                _focus += direction;
                if (_focus < 0) _focus = Tabs+_section;
                else if (_focus == Tabs) _focus = Cancel;
            }
        } while (_controls[_focus].hidden || !_controls[_focus].enabled);
    }
    [self refresh];
    [self reveal];
}
@end
