#import "apple_lan.h"
#import <QuartzCore/QuartzCore.h>
#include "launcher/core/lan/service.h"
#include <memory>
#include <algorithm>
#include "launcher/ui/home.h"

using pal4::launcher::lan::Service;
using pal4::launcher::lan::State;
namespace {
NSString *String(const std::string &value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding]
               ?: @"";
}
} // namespace

#ifdef PAL4_IOS
using LanView = UIView;
using LanContent = UIView;
using LanScroll = UIScrollView;
using LanButton = UIButton;
using LanLabel = UILabel;
using LanColor = UIColor;
#else
@interface PAL4LanFlippedView : NSView
@end
@implementation PAL4LanFlippedView
- (BOOL)isFlipped { return YES; }
@end
using LanView = NSView;
using LanContent = PAL4LanFlippedView;
using LanScroll = NSScrollView;
using LanButton = NSButton;
using LanLabel = NSTextField;
using LanColor = NSColor;
#endif

namespace {
LanColor *LanInk(unsigned rgb) {
    return [LanColor colorWithRed:(rgb >> 16)/255. green:((rgb >> 8)&255)/255. blue:(rgb&255)/255. alpha:1];
}
}

// The panel is part of the launcher view, not a modal controller: an incoming
// pairing request can still present its confirmation over it.
#ifdef PAL4_IOS
@interface PAL4LanPanel : UIView
#else
@interface PAL4LanPanel : PAL4LanFlippedView
#endif
@property(nonatomic,copy) void (^command)(NSInteger);
- (void)updateState:(const State &)state theme:(int)theme light:(BOOL)light;
- (NSString *)peerIdAt:(NSInteger)index;
@end
@implementation PAL4LanPanel {
    LanScroll *_scroll;
    LanView *_content;
    NSMutableArray<LanView *> *_rows;
    NSMutableArray<NSNumber *> *_heights;
    NSMutableArray<NSString *> *_peerIds;
    pal4::launcher::ui::Palette _palette;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
#ifndef PAL4_IOS
        self.wantsLayer = YES;
#endif
        _scroll = [LanScroll new];
        _content = [LanContent new];
#ifdef PAL4_IOS
        _scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        [_scroll addSubview:_content];
#else
        _content.wantsLayer = YES;
        _scroll.drawsBackground = NO;
        _scroll.hasVerticalScroller = YES;
        _scroll.autohidesScrollers = YES;
        _scroll.documentView = _content;
#endif
        [self addSubview:_scroll];
        _rows = [NSMutableArray array]; _heights = [NSMutableArray array]; _peerIds = [NSMutableArray array];
    }
    return self;
}
- (LanLabel *)label:(NSString *)text size:(CGFloat)size color:(unsigned)color bold:(BOOL)bold {
#ifdef PAL4_IOS
    LanLabel *label = [LanLabel new];
    label.text = text; label.textColor = LanInk(color); label.numberOfLines = 2;
    label.font = [UIFont systemFontOfSize:size weight:bold ? UIFontWeightSemibold : UIFontWeightRegular];
#else
    LanLabel *label = [NSTextField labelWithString:text];
    label.textColor = LanInk(color); label.lineBreakMode = NSLineBreakByTruncatingTail;
    label.font = [NSFont systemFontOfSize:size weight:bold ? NSFontWeightSemibold : NSFontWeightRegular];
#endif
    return label;
}
- (void)addRow:(LanView *)view height:(CGFloat)height {
    [_rows addObject:view]; [_heights addObject:@(height)]; [_content addSubview:view];
}
- (void)heading:(NSString *)text {
    LanLabel *label = [self label:text size:14 color:_palette.accent bold:YES];
    [self addRow:label height:32];
}
- (void)text:(NSString *)text detail:(NSString *)detail tag:(NSInteger)tag selected:(BOOL)selected {
    LanButton *button = [LanButton new];
#ifdef PAL4_IOS
    button.contentHorizontalAlignment = UIControlContentHorizontalAlignmentLeft;
    button.contentEdgeInsets = UIEdgeInsetsMake(0, 15, 0, tag >= 0 && tag <= 2 ? 78 : 15);
    button.titleLabel.numberOfLines = 2;
    button.titleLabel.font = [UIFont systemFontOfSize:15 weight:UIFontWeightMedium];
    [button setTitle:detail.length ? [NSString stringWithFormat:@"%@\n%@",text,detail] : text forState:UIControlStateNormal];
    [button setTitleColor:LanInk(_palette.text) forState:UIControlStateNormal];
    [button addTarget:self action:@selector(tap:) forControlEvents:UIControlEventTouchUpInside];
#else
    button.wantsLayer = YES; button.bordered = NO; button.alignment = NSTextAlignmentLeft;
    button.title = detail.length ? [NSString stringWithFormat:@"%@   ·   %@",text,detail] : text;
    button.font = [NSFont systemFontOfSize:15 weight:NSFontWeightMedium];
    button.contentTintColor = LanInk(_palette.text);
    button.target = self; button.action = @selector(tap:);
#endif
    button.tag = tag;
    button.layer.backgroundColor = LanInk(selected ? _palette.pressed : _palette.panel).CGColor;
    button.layer.cornerRadius = 10;
    button.layer.borderWidth = 1;
    button.layer.borderColor = LanInk(selected ? _palette.accent : _palette.border).CGColor;
    if (tag >= 0 && tag <= 2) {
#ifdef PAL4_IOS
        UISwitch *toggle = [UISwitch new]; toggle.on = selected; toggle.tag = tag; toggle.accessibilityLabel = text;
        toggle.onTintColor = LanInk(_palette.accent);
        [toggle addTarget:self action:@selector(toggle:) forControlEvents:UIControlEventValueChanged];
        [button addSubview:toggle];
#else
        NSButton *toggle = [NSButton checkboxWithTitle:@"" target:self action:@selector(toggle:)];
        toggle.state = selected ? NSControlStateValueOn : NSControlStateValueOff; toggle.tag = tag;
        [toggle setAccessibilityLabel:text];
        [button addSubview:toggle];
#endif
    }
    [self addRow:button height:detail.length ? 64 : 48];
}
- (void)tap:(LanButton *)sender { if (self.command) self.command(sender.tag); }
- (void)toggle:(id)sender { if (self.command) self.command([sender tag]); }
- (NSString *)peerIdAt:(NSInteger)index { return index >= 0 && index < (NSInteger)_peerIds.count ? _peerIds[index] : nil; }
- (void)updateState:(const State &)s theme:(int)theme light:(BOOL)light {
    _palette = pal4::launcher::ui::palette(theme, light);
    self.layer.backgroundColor = LanInk(_palette.background).CGColor;
    for (LanView *row in _rows) [row removeFromSuperview];
    [_rows removeAllObjects]; [_heights removeAllObjects]; [_peerIds removeAllObjects];
    [self heading:@"局域网共享  ·  设备与存档"];
    [self text:s.enabled ? @"共享已开启    ●" : @"共享已关闭    ○"
         detail:s.enabled ? (s.address.empty() ? @"正在获取本机地址" : String(s.address)) : @"开启后可发现并连接同一网络中的设备"
            tag:0 selected:s.enabled];
    [self text:@"游戏数据共享" detail:s.shareData ? @"已允许配对设备下载" : @"已关闭 · 仅在需要时开启"
            tag:1 selected:s.shareData];
    [self text:@"自动同步存档" detail:s.autoSync ? @"已开启" : @"已关闭" tag:2 selected:s.autoSync];
    [self heading:@"连接状态"];
    NSString *message = String(s.message);
    if (message.length) [self text:message detail:@"" tag:99 selected:NO];
    if (s.busy) {
        NSString *progress = s.total ? [NSString stringWithFormat:@"传输中  %llu%%", (unsigned long long)std::min<std::uint64_t>(100, 100 * s.done / s.total)] : @"正在处理传输…";
        [self text:progress detail:@"轻点取消当前传输" tag:5 selected:YES];
        if (s.total) {
#ifdef PAL4_IOS
            UIProgressView *bar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
            bar.progressTintColor = LanInk(_palette.accent); bar.progress = float(std::min(1.0, double(s.done)/double(s.total)));
#else
            NSProgressIndicator *bar = [NSProgressIndicator new]; bar.indeterminate = NO;
            bar.minValue = 0; bar.maxValue = 1; bar.doubleValue = std::min(1.0, double(s.done)/double(s.total));
#endif
            [self addRow:bar height:8];
        }
    }
    [self heading:@"附近设备"];
    [self text:@"搜索设备" detail:@"在同一局域网中查找" tag:3 selected:NO];
    [self text:@"手动输入 IPv4" detail:@"广播受限时可使用对方的局域网地址" tag:4 selected:NO];
    if (s.peers.empty()) [self text:@"暂无设备" detail:@"请确认双方已开启共享并连接同一网络" tag:99 selected:NO];
    for (std::size_t i = 0; i < s.peers.size(); ++i) {
        const auto &peer = s.peers[i];
        [_peerIds addObject:String(peer.id)];
        NSString *detail = [NSString stringWithFormat:@"%@  ·  %@", String(peer.address), peer.paired ? @"已配对" : @"轻点配对"];
        [self text:String(peer.name) detail:detail tag:100 + NSInteger(i) selected:peer.paired];
    }
    [self text:@"完成" detail:@"" tag:98 selected:YES];
    [self arrange];
}
- (void)arrange {
    CGFloat width = self.bounds.size.width, height = self.bounds.size.height;
#ifdef PAL4_IOS
    UIEdgeInsets safe = self.safeAreaInsets;
    CGFloat top = safe.top, bottom = safe.bottom;
#else
    CGFloat top = 0, bottom = 0;
#endif
    _scroll.frame = CGRectMake(0, top, width, std::max<CGFloat>(1,height-top-bottom));
    CGFloat page = std::min<CGFloat>(680, std::max<CGFloat>(1,width-32));
    CGFloat x = (width-page)/2, y = 16;
    for (NSUInteger i=0; i<_rows.count; ++i) {
        CGFloat h = _heights[i].doubleValue;
        _rows[i].frame = CGRectMake(x,y,page,h);
#ifdef PAL4_IOS
        if ([_rows[i] isKindOfClass:[UIButton class]]) {
#else
        if ([_rows[i] isKindOfClass:[NSButton class]]) {
#endif
            for (id child in _rows[i].subviews) {
#ifdef PAL4_IOS
                if ([child isKindOfClass:UISwitch.class]) [child setFrame:CGRectMake(page-67,(h-31)/2,51,31)];
#else
                if ([child isKindOfClass:NSButton.class]) [child setFrame:CGRectMake(page-42,(h-20)/2,22,20)];
#endif
            }
        }
        y += h+8;
    }
    _content.frame = CGRectMake(0,0,width,y+16);
#ifdef PAL4_IOS
    _scroll.contentSize = _content.frame.size;
#endif
}
#ifdef PAL4_IOS
- (void)layoutSubviews { [super layoutSubviews]; [self arrange]; }
#else
- (BOOL)isFlipped { return YES; }
- (void)layout { [super layout]; [self arrange]; }
#endif
@end

@implementation PAL4LanController {
    std::unique_ptr<Service> _service;
    __weak PAL4LanPresenter *_presenter;
    void (^_changed)(void);
    NSString *_pairCode;
    PAL4LanPanel *_panel;
    NSString *_panelFingerprint;
    BOOL _dialogOpen, _wasBusy, _paused, _exclusive, _background;
    NSTimeInterval _lastPoll;
#ifdef PAL4_IOS
    id _backgroundObserver, _foregroundObserver;
#endif
}
- (instancetype)initWithLocations:(const pal4::launcher::DataLocations &)locations
                        presenter:(PAL4LanPresenter *)presenter
                          changed:(void (^)(void))changed {
    if ((self = [super init])) {
        _presenter = presenter;
        _changed = [changed copy];
        NSURL *privateRoot = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                                  inDomains:NSUserDomainMask]
                                 .firstObject;
        NSString *name = NSProcessInfo.processInfo.hostName ?: @"Apple";
        try {
            _service = std::make_unique<Service>(
                locations, std::filesystem::path(privateRoot.fileSystemRepresentation) / "OpenPAL4" / "lan",
                name.UTF8String ?: "Apple");
        } catch (const std::exception &e) {
            NSLog(@"LAN startup failed: %s", e.what());
        }
#ifdef PAL4_IOS
        __weak PAL4LanController *weak = self;
        _backgroundObserver =
            [NSNotificationCenter.defaultCenter addObserverForName:UIApplicationDidEnterBackgroundNotification
                                                            object:nil
                                                             queue:NSOperationQueue.mainQueue
                                                        usingBlock:^(NSNotification *) {
                                                          PAL4LanController *s = weak;
                                                          if (s) {
                                                              s->_background = YES;
                                                              [s reconcile];
                                                          }
                                                        }];
        _foregroundObserver = [NSNotificationCenter.defaultCenter
            addObserverForName:UIApplicationWillEnterForegroundNotification
                        object:nil
                         queue:NSOperationQueue.mainQueue
                    usingBlock:^(NSNotification *) {
                      PAL4LanController *s = weak;
                      if (s) {
                          s->_background = NO;
                          [s reconcile];
                      }
                    }];
#endif
    }
    return self;
}
- (void)dealloc {
#ifdef PAL4_IOS
    if (_backgroundObserver)
        [NSNotificationCenter.defaultCenter removeObserver:_backgroundObserver];
    if (_foregroundObserver)
        [NSNotificationCenter.defaultCenter removeObserver:_foregroundObserver];
#endif
    _service.reset();
}
- (void)reconcile {
    if (!_service)
        return;
    const BOOL shouldPause = _exclusive || _background;
    if (shouldPause == _paused)
        return;
    try {
        if (shouldPause)
            _service->pause();
        else
            _service->resume();
        _paused = shouldPause;
    } catch (const std::exception &e) {
        NSLog(@"LAN lifecycle: %s", e.what());
    }
}
- (BOOL)pause {
    _exclusive = YES;
    [self reconcile];
    return !_service || _paused;
}
- (void)resume {
    _exclusive = NO;
    [self reconcile];
}
- (BOOL)busy {
    return _service && _service->state().busy;
}
- (BOOL)presenting {
    return _dialogOpen || _panel != nil;
}
- (void)error:(const std::exception &)error {
    [self choose:@"局域网操作失败"
         message:String(error.what())
         options:@[]
          action:^(NSInteger){
          }];
}
- (NSString *)status {
    if (!_service)
        return @"局域网服务不可用";
    const auto s = _service->state();
    if (!s.busy)
        return String(s.message);
    return s.total ? [NSString stringWithFormat:@"局域网传输  ·  %llu%%",
                                                (unsigned long long)(100 * s.done / s.total)]
                   : @"正在处理局域网传输…";
}
- (void)choose:(NSString *)title
       message:(NSString *)message
       options:(NSArray<NSString *> *)options
        action:(void (^)(NSInteger))action {
    PAL4LanPresenter *owner = _presenter;
    if (!owner || _dialogOpen)
        return;
    _dialogOpen = YES;
#ifdef PAL4_IOS
    if (owner.presentedViewController) {
        _dialogOpen = NO;
        return;
    }
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:title
                                                                   message:message
                                                            preferredStyle:UIAlertControllerStyleAlert];
    for (NSInteger i = 0; i < (NSInteger)options.count; ++i)
        [alert addAction:[UIAlertAction actionWithTitle:options[i]
                                                  style:UIAlertActionStyleDefault
                                                handler:^(UIAlertAction *) {
                                                  self->_dialogOpen = NO;
                                                  action(i);
                                                }]];
    [alert addAction:[UIAlertAction actionWithTitle:@"关闭"
                                              style:UIAlertActionStyleCancel
                                            handler:^(UIAlertAction *) {
                                              self->_dialogOpen = NO;
                                              action(-1);
                                            }]];
    [owner presentViewController:alert animated:YES completion:nil];
#else
    NSAlert *alert = [NSAlert new];
    alert.messageText = title;
    alert.informativeText = message ?: @"";
    for (NSString *option in options)
        [alert addButtonWithTitle:option];
    [alert addButtonWithTitle:@"关闭"];
    NSInteger index = [alert runModal] - NSAlertFirstButtonReturn;
    _dialogOpen = NO;
    action(index >= 0 && index < (NSInteger)options.count ? index : -1);
#endif
}
- (void)manual {
    PAL4LanPresenter *owner = _presenter;
    if (!owner || _dialogOpen)
        return;
    _dialogOpen = YES;
#ifdef PAL4_IOS
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"手动发现设备"
                                                                   message:@"输入对方的局域网 IPv4 地址"
                                                            preferredStyle:UIAlertControllerStyleAlert];
    [alert addTextFieldWithConfigurationHandler:^(UITextField *field) {
      field.placeholder = @"192.168.1.8";
      field.keyboardType = UIKeyboardTypeNumbersAndPunctuation;
    }];
    [alert addAction:[UIAlertAction actionWithTitle:@"取消"
                                              style:UIAlertActionStyleCancel
                                            handler:^(UIAlertAction *) {
                                              self->_dialogOpen = NO;
                                            }]];
    [alert addAction:[UIAlertAction actionWithTitle:@"搜索"
                                              style:UIAlertActionStyleDefault
                                            handler:^(UIAlertAction *) {
                                              self->_dialogOpen = NO;
                                              try {
                                                  self->_service->discover(
                                                      alert.textFields.firstObject.text.UTF8String ?: "");
                                              } catch (const std::exception &e) {
                                                  [self error:e];
                                              }
                                            }]];
    [owner presentViewController:alert animated:YES completion:nil];
#else
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"手动发现设备";
    alert.informativeText = @"输入对方的局域网 IPv4 地址";
    NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 240, 24)];
    field.placeholderString = @"192.168.1.8";
    alert.accessoryView = field;
    [alert addButtonWithTitle:@"搜索"];
    [alert addButtonWithTitle:@"取消"];
    const auto answer = [alert runModal];
    _dialogOpen = NO;
    if (answer == NSAlertFirstButtonReturn)
        try {
            _service->discover(field.stringValue.UTF8String ?: "");
        } catch (const std::exception &e) {
            [self error:e];
        }
#endif
}
- (void)refreshPanel:(const State &)s {
    if (!_panel) return;
#ifdef PAL4_IOS
    BOOL light = _presenter.view.traitCollection.userInterfaceStyle != UIUserInterfaceStyleDark;
#else
    BOOL light = [[_presenter.view.effectiveAppearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqual:NSAppearanceNameAqua];
#endif
    int theme = int([NSUserDefaults.standardUserDefaults integerForKey:@"LauncherTheme"]);
    NSMutableString *fingerprint = [NSMutableString stringWithFormat:@"%d%d%d%d-%llu-%llu-%@-%@-%d-%d", s.enabled,s.shareData,s.autoSync,s.busy,(unsigned long long)s.done,(unsigned long long)s.total,String(s.address),String(s.message),theme,light];
    for (const auto &peer : s.peers) [fingerprint appendFormat:@"|%@|%@|%@|%d",String(peer.id),String(peer.name),String(peer.address),peer.paired];
    if ([_panelFingerprint isEqualToString:fingerprint]) return;
    _panelFingerprint = fingerprint;
    [_panel updateState:s theme:theme light:light];
}
- (void)panelAction:(NSInteger)i {
    if (!_service) return;
    if (i == 98) { [_panel removeFromSuperview]; _panel = nil; _panelFingerprint = nil; return; }
    if (i == 99) return;
    try {
        const auto s = _service->state();
        if (i == 0) {
            BOOL first = !s.enabled && ![NSUserDefaults.standardUserDefaults boolForKey:@"PAL4LanConfigured"];
            _service->configure(!s.enabled, first ? false : s.shareData, first ? true : s.autoSync);
            if (first) [NSUserDefaults.standardUserDefaults setBool:YES forKey:@"PAL4LanConfigured"];
        } else if (i == 1) _service->configure(s.enabled,!s.shareData,s.autoSync);
        else if (i == 2) _service->configure(s.enabled,s.shareData,!s.autoSync);
        else if (i == 3) _service->discover();
        else if (i == 4) { [self manual]; return; }
        else if (i == 5) _service->cancel();
        else if (i >= 100) {
            NSString *peerId = [_panel peerIdAt:i-100];
            if (!peerId) return;
            auto found = std::find_if(s.peers.begin(), s.peers.end(), [&](const auto &p) { return p.id == (peerId.UTF8String ?: ""); });
            if (found == s.peers.end()) { _panelFingerprint = nil; [self refreshPanel:s]; return; }
            const auto peer = *found;
            if (!peer.paired) _service->pair(peer.id);
            else [self choose:String(peer.name) message:String(peer.address)
                       options:@[@"下载游戏数据",@"立即同步存档",@"解除配对"] action:^(NSInteger choice) {
                try {
                    if (choice == 0) self->_service->fetchData(peer.id);
                    else if (choice == 1) self->_service->sync(peer.id);
                    else if (choice == 2) self->_service->forget(peer.id);
                } catch (const std::exception &e) { [self error:e]; }
            }];
        }
        [self refreshPanel:_service->state()];
    } catch (const std::exception &e) { [self error:e]; }
}
- (void)show {
    if (!_service) { [self choose:@"局域网共享" message:@"局域网服务无法启动。" options:@[] action:^(NSInteger){}]; return; }
    if (_panel || !_presenter) return;
    _panel = [[PAL4LanPanel alloc] initWithFrame:_presenter.view.bounds];
#ifdef PAL4_IOS
    _panel.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
#else
    _panel.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
#endif
    __weak PAL4LanController *weak = self;
    _panel.command = ^(NSInteger i) { [weak panelAction:i]; };
    [_presenter.view addSubview:_panel];
    [self refreshPanel:_service->state()];
}
- (void)poll {
    if (!_service || _paused || NSProcessInfo.processInfo.systemUptime - _lastPoll < .5)
        return;
    _lastPoll = NSProcessInfo.processInfo.systemUptime;
    try {
        const auto s = _service->state();
        [self refreshPanel:s];
        if (_wasBusy && !s.busy && _changed)
            _changed();
        _wasBusy = s.busy;
        NSString *code = String(s.pairingCode);
        if (!code.length) {
            _pairCode = nil;
            return;
        }
        if (_dialogOpen || [_pairCode isEqualToString:code])
            return;
        _pairCode = code;
#ifdef PAL4_IOS
        if (_presenter.presentedViewController) {
            _pairCode = nil;
            return;
        }
#endif
        [self choose:@"确认配对"
             message:[NSString stringWithFormat:@"设备：%@\n配对码：%@\n请确认两台设备显示相同的六位数字。",
                                                String(s.pairingName), code]
             options:@[ @"确认配对", @"拒绝" ]
              action:^(NSInteger i) {
                try {
                    self->_service->confirm(i == 0, code.UTF8String);
                } catch (const std::exception &e) {
                    NSLog(@"LAN confirmation: %s", e.what());
                }
              }];
    } catch (const std::exception &e) {
        NSLog(@"LAN state: %s", e.what());
    }
}
@end
